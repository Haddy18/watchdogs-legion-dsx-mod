/*
 * DSX UDP client.

 * Packets leave through dsxhelper.exe, a separate program started next to this
 * DLL: packets sent from inside the game process are read by DSX but produce no
 * trigger effect, while the same packets from another program do.  The DLL
 * writes every packet into shared memory and the helper sends it.
 *
 * If the shared memory cannot be set up, packets go out directly instead.
 *
 * Every packet carries the mod name (ModId) and asks for Diagnostics, so DSX
 * groups the changes under this mod and reports why it dropped one.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <shellapi.h>

#include "dsx.h"
#include "dsx_queue.h"
#include "log.h"

#define DSX_MOD_ID "wdlegion-dsx"

static SOCKET g_socket = INVALID_SOCKET;
static struct sockaddr_in g_address;
static int g_connected = 0;
static DWORD g_last_haptic = 0;
static DWORD g_last_rumble = 0;

static HANDLE g_mapping = NULL;
static DsxQueue *g_queue = NULL;
static char g_helper_path[MAX_PATH];

/* DSX writes the UDP port it listens on to this file.  Do not guess: the user
 * can change the port, and the old 6969 is only the last resort. */
unsigned short dsx_port_read(void)
{
    char path[MAX_PATH];
    const char *base = getenv("LOCALAPPDATA");
    snprintf(path, sizeof(path), "%s\\DSX\\DSX_UDP_PortNumber.txt", base ? base : ".");
    FILE *f = fopen(path, "r");
    if (!f)
        return 0;
    int port = 0;
    int ok = fscanf(f, "%d", &port);
    fclose(f);
    if (ok != 1 || port <= 0 || port > 65535)
        return 0;
    return (unsigned short)port;
}

unsigned short dsx_port(void)
{
    unsigned short port = dsx_port_read();
    if (!port) {
        log_line("DSX port file not readable, using %d", DSX_FALLBACK_PORT);
        return DSX_FALLBACK_PORT;
    }
    log_line("DSX port %u (from DSX_UDP_PortNumber.txt)", port);
    return port;
}

static int open_queue(void)
{
    g_mapping = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0,
                                   sizeof(DsxQueue), DSX_QUEUE_NAME);
    if (!g_mapping)
        return 0;
    g_queue = (DsxQueue *)MapViewOfFile(g_mapping, FILE_MAP_ALL_ACCESS, 0, 0,
                                        sizeof(DsxQueue));
    if (!g_queue) {
        CloseHandle(g_mapping);
        g_mapping = NULL;
        return 0;
    }
    g_queue->head = 0;
    g_queue->tail = 0;
    g_queue->connected = 0;
    g_queue->haptics = -1;
    g_queue->pid = (LONG)GetCurrentProcessId();
    g_queue->heartbeat = (LONG)GetTickCount();
    return 1;
}

static void find_helper(void)
{
    HMODULE self = NULL;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCSTR)&open_queue, &self))
        return;
    if (!GetModuleFileNameA(self, g_helper_path, MAX_PATH))
        return;
    char *slash = strrchr(g_helper_path, '\\');
    if (!slash)
        return;
    slash[1] = 0;
    strncat(g_helper_path, "dsxhelper.exe", MAX_PATH - strlen(g_helper_path) - 1);
}

static void start_helper(void)
{
    if (!g_helper_path[0])
        return;
    if (GetFileAttributesA(g_helper_path) == INVALID_FILE_ATTRIBUTES) {
        log_line("helper missing: %s", g_helper_path);
        return;
    }
    /* Start it through the shell, so the game is not its parent: a helper
     * started by the game produces no trigger effect. */
    HINSTANCE result = ShellExecuteA(NULL, "open", g_helper_path, NULL, NULL, SW_HIDE);
    if ((INT_PTR)result > 32) {
        log_line("helper started through the shell");
        return;
    }
    log_line("shell start failed: %ld, trying CreateProcess", (long)(INT_PTR)result);

    STARTUPINFOA info;
    PROCESS_INFORMATION process;
    memset(&info, 0, sizeof(info));
    info.cb = sizeof(info);
    memset(&process, 0, sizeof(process));
    if (CreateProcessA(g_helper_path, NULL, NULL, NULL, FALSE, CREATE_NO_WINDOW,
                       NULL, NULL, &info, &process)) {
        log_line("helper started, pid %lu", process.dwProcessId);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    } else {
        log_line("helper start failed: %lu", GetLastError());
    }
}

/* port 0 = read it from the DSX file. */
int dsx_init(unsigned short port)
{
    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
        return 0;
    g_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (g_socket == INVALID_SOCKET)
        return 0;
    if (!port)
        port = dsx_port();
    memset(&g_address, 0, sizeof(g_address));
    g_address.sin_family = AF_INET;
    g_address.sin_port = htons(port);
    g_address.sin_addr.s_addr = inet_addr("127.0.0.1");
    int timeout = 5;
    setsockopt(g_socket, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof(timeout));

    if (open_queue()) {
        find_helper();
        start_helper();
        log_line("queue ready, helper %s", g_helper_path[0] ? g_helper_path : "(none)");
    } else {
        log_line("queue failed, sending directly");
    }
    g_connected = 1;
    return 1;
}

void dsx_shutdown(void)
{
    if (g_queue) {
        UnmapViewOfFile((LPCVOID)g_queue);
        g_queue = NULL;
    }
    if (g_mapping) {
        CloseHandle(g_mapping);
        g_mapping = NULL;
    }
    if (g_socket != INVALID_SOCKET) {
        closesocket(g_socket);
        g_socket = INVALID_SOCKET;
    }
    WSACleanup();
    g_connected = 0;
}

int dsx_connected(void)
{
    return g_connected;
}

void dsx_touch(void)
{
    if (g_queue)
        g_queue->heartbeat = (LONG)GetTickCount();
}

/* Put one packet in the queue for the helper. */
static void queue_push(const char *json)
{
    int length = (int)strlen(json);
    if (length >= DSXQ_ENTRY)
        return;
    int spins = 0;
    for (;;) {
        LONG head = g_queue->head;
        if (head - g_queue->tail < DSXQ_SLOTS) {
            memcpy(g_queue->entries[head % DSXQ_SLOTS], json, length + 1);
            g_queue->head = head + 1;
            return;
        }
        if (++spins > 200)
            return;
        Sleep(1);
    }
}

static void send_packet(const char *json)
{
    if (g_socket == INVALID_SOCKET)
        return;
    dsx_touch();
    if (g_queue) {
        queue_push(json);
    } else {
        sendto(g_socket, json, (int)strlen(json), 0,
               (struct sockaddr *)&g_address, sizeof(g_address));
    }

    /* Log a change, not every repeat. */
    static char last[224];
    static DWORD last_time = 0;
    DWORD now = GetTickCount();
    if (strcmp(last, json) != 0) {
        strncpy(last, json, sizeof(last) - 1);
        last[sizeof(last) - 1] = 0;
        last_time = now;
        log_line("sent %s", json);
    } else if (now - last_time > 5000) {
        last_time = now;
        log_line("sent (repeat) %s", json);
    }
}

/* The helper holds the ping result; a ping also keeps the helper awake. */
int dsx_ping(void)
{
    if (g_socket == INVALID_SOCKET)
        return 0;
    const char *request =
        "{\"ModId\":\"" DSX_MOD_ID "\",\"Diagnostics\":true,"
        "\"Instructions\":[{\"Type\":0,\"Parameters\":[0]}]}";
    if (g_queue) {
        queue_push(request);
        return g_queue->connected;
    }
    if (sendto(g_socket, request, (int)strlen(request), 0,
               (struct sockaddr *)&g_address, sizeof(g_address)) == SOCKET_ERROR)
        return -1;
    int timeout = 500;
    setsockopt(g_socket, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof(timeout));
    char reply[512];
    int got = recvfrom(g_socket, reply, sizeof(reply) - 1, 0, NULL, NULL);
    timeout = 5;
    setsockopt(g_socket, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof(timeout));
    if (got <= 0)
        return 0;
    reply[got] = 0;
    log_line("DSX replied: %.120s", reply);
    return 1;
}

void dsx_trigger(int side, int mode, const int *values, int count)
{
    /* One packet, one snprintf chain: the braces are easy to get wrong when the
     * body is built apart from the root object.  DSX rejects bad JSON. */
    char packet[256];
    int used = snprintf(packet, sizeof(packet),
                        "{\"ModId\":\"" DSX_MOD_ID "\",\"Diagnostics\":true,"
                        "\"Instructions\":[{\"Type\":1,\"Parameters\":[0,%d,%d",
                        side, mode);
    for (int i = 0; i < count && used > 0 && used < (int)sizeof(packet) - 8; i++)
        used += snprintf(packet + used, sizeof(packet) - used, ",%d", values[i]);
    if (used > 0 && used < (int)sizeof(packet))
        snprintf(packet + used, sizeof(packet) - used, "]}]}");
    send_packet(packet);
}

void dsx_haptics(int waveform, int frequency, int intensity, int duration)
{
    DWORD now = GetTickCount();
    if (now - g_last_haptic < 20)
        return;
    g_last_haptic = now;

    /* A DualShock 4 has no haptics, so type 10 does nothing on it.  The reply
     * says which outputs the pad has; DSX ignores a type it cannot use. */
    int haptics = g_queue ? g_queue->haptics : -1;
    char packet[224];
    if (haptics == 0) {
        if (duration < 1)
            duration = 1;
        if (duration > 5000)
            duration = 5000;
        if (intensity > 255)
            intensity = 255;
        if (intensity < 0)
            intensity = 0;
        snprintf(packet, sizeof(packet),
                 "{\"ModId\":\"" DSX_MOD_ID "\",\"Diagnostics\":true,"
                 "\"Instructions\":[{\"Type\":9,\"Parameters\":[0,%d,%d,%d]}]}",
                 intensity, intensity / 2, duration);
    } else {
        snprintf(packet, sizeof(packet),
                 "{\"ModId\":\"" DSX_MOD_ID "\",\"Diagnostics\":true,"
                 "\"Instructions\":[{\"Type\":10,\"Parameters\":[0,1,%d,%d,%d,%d]}]}",
                 waveform, frequency, intensity, duration);
    }
    send_packet(packet);
}

void dsx_rumble(int large, int small, int duration)
{
    DWORD now = GetTickCount();
    if (now - g_last_rumble < 20)
        return;
    g_last_rumble = now;
    char packet[224];
    snprintf(packet, sizeof(packet),
             "{\"ModId\":\"" DSX_MOD_ID "\",\"Diagnostics\":true,"
             "\"Instructions\":[{\"Type\":9,\"Parameters\":[0,%d,%d,%d]}]}",
             large, small, duration);
    send_packet(packet);
}

void dsx_light(int red, int green, int blue, int brightness)
{
    char packet[224];
    snprintf(packet, sizeof(packet),
             "{\"ModId\":\"" DSX_MOD_ID "\",\"Diagnostics\":true,"
             "\"Instructions\":[{\"Type\":2,\"Parameters\":[0,%d,%d,%d,%d]}]}",
             red, green, blue, brightness);
    send_packet(packet);
}

void dsx_reset(void)
{
    send_packet("{\"ModId\":\"" DSX_MOD_ID "\",\"Diagnostics\":true,"
                "\"Instructions\":[{\"Type\":7,\"Parameters\":[0]}]}");
}
