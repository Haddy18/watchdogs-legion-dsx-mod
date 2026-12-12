/*
 * Read the physical DualSense / DualShock 4 from the Windows HID stack.
 * Same idea as pad.py, in C, so the mod runs inside the game.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "log.h"
#include "pad.h"

#define MAX_PADS 8
#define PATH_LEN 512

static CRITICAL_SECTION g_lock;
static PadState g_state;
static volatile LONG g_stop = 0;
static char g_paths[MAX_PADS][PATH_LEN];
static int g_path_count = 0;

static const GUID k_hid_guid = {
    0x4D1E55B2L, 0xF16F, 0x11CF,
    {0x88, 0xCB, 0x00, 0x11, 0x11, 0x00, 0x00, 0x30}
};

static int is_pad(unsigned short vendor, unsigned short product)
{
    if (vendor != 0x054C)
        return 0;
    switch (product) {
    case 0x0CE6:   /* DualSense */
    case 0x0DF2:   /* DualSense Edge */
    case 0x05C4:   /* DualShock 4 v1 */
    case 0x09CC:   /* DualShock 4 v2 */
        return 1;
    default:
        return 0;
    }
}

static int is_dualsense(unsigned short product)
{
    return product == 0x0CE6 || product == 0x0DF2;
}

static unsigned int parse_buttons(unsigned char b0, unsigned char b1, unsigned char b2, int ds5)
{
    unsigned int buttons = 0;
    if (b0 & 0x10) buttons |= PAD_SQUARE;
    if (b0 & 0x20) buttons |= PAD_CROSS;
    if (b0 & 0x40) buttons |= PAD_CIRCLE;
    if (b0 & 0x80) buttons |= PAD_TRIANGLE;
    if (b1 & 0x01) buttons |= PAD_L1;
    if (b1 & 0x02) buttons |= PAD_R1;
    if (b1 & 0x04) buttons |= PAD_L2;
    if (b1 & 0x08) buttons |= PAD_R2;
    if (b1 & 0x10) buttons |= PAD_SHARE;
    if (b1 & 0x20) buttons |= PAD_OPTIONS;
    if (b1 & 0x40) buttons |= PAD_L3;
    if (b1 & 0x80) buttons |= PAD_R3;
    if (b2 & 0x01) buttons |= PAD_PS;
    if (b2 & 0x02) buttons |= PAD_TOUCHPAD;
    (void)ds5;
    return buttons;
}

static void publish(const unsigned char *buf, int size, int ds5)
{
    int base;
    if (size < 12 || !buf)
        return;
    if (ds5) {
        if (buf[0] == 0x01)
            base = 1;
        else if (buf[0] == 0x31)
            base = 2;
        else
            return;
        if (size < base + 10)
            return;
        EnterCriticalSection(&g_lock);
        g_state.lx = buf[base];
        g_state.ly = buf[base + 1];
        g_state.rx = buf[base + 2];
        g_state.ry = buf[base + 3];
        g_state.l2 = buf[base + 4];
        g_state.r2 = buf[base + 5];
        g_state.buttons = parse_buttons(buf[base + 7], buf[base + 8], buf[base + 9], 1);
        g_state.stamp = GetTickCount();
        g_state.connected = 1;
        LeaveCriticalSection(&g_lock);
    } else {
        if (buf[0] == 0x01)
            base = 1;
        else if (buf[0] == 0x11)
            base = 2;
        else
            return;
        if (size < base + 9)
            return;
        EnterCriticalSection(&g_lock);
        g_state.lx = buf[base];
        g_state.ly = buf[base + 1];
        g_state.rx = buf[base + 2];
        g_state.ry = buf[base + 3];
        g_state.buttons = parse_buttons(buf[base + 4], buf[base + 5], buf[base + 6], 0);
        g_state.l2 = buf[base + 7];
        g_state.r2 = buf[base + 8];
        g_state.stamp = GetTickCount();
        g_state.connected = 1;
        LeaveCriticalSection(&g_lock);
    }
}

static DWORD WINAPI read_thread(LPVOID argument)
{
    char *path = (char *)argument;
    char local[PATH_LEN];
    unsigned short product;
    memcpy(local, path, PATH_LEN);
    product = (unsigned short)strtoul(strstr(local, "pid_") ? strstr(local, "pid_") + 4 : "0",
                                      NULL, 16);
    HANDLE device = CreateFileA(local, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                NULL, OPEN_EXISTING, 0, NULL);
    if (device == INVALID_HANDLE_VALUE) {
        log_line("pad open failed: %lu (%s)", GetLastError(), local);
        return 0;
    }
    unsigned char buffer[128];
    DWORD read = 0;
    while (!g_stop && ReadFile(device, buffer, sizeof(buffer), &read, NULL) && read > 0)
        publish(buffer, (int)read, is_dualsense(product));
    CloseHandle(device);
    return 0;
}

void pad_scan(void)
{
    HDEVINFO info = SetupDiGetClassDevs(&k_hid_guid, NULL, NULL,
                                        DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (info == INVALID_HANDLE_VALUE)
        return;
    for (DWORD index = 0;; index++) {
        SP_DEVICE_INTERFACE_DATA did;
        did.cbSize = sizeof(did);
        if (!SetupDiEnumDeviceInterfaces(info, NULL, &k_hid_guid, index, &did))
            break;
        DWORD needed = 0;
        SetupDiGetDeviceInterfaceDetailA(info, &did, NULL, 0, &needed, NULL);
        if (!needed)
            continue;
        PSP_DEVICE_INTERFACE_DETAIL_DATA_A detail = (PSP_DEVICE_INTERFACE_DETAIL_DATA_A)malloc(needed);
        if (!detail)
            continue;
        detail->cbSize = sizeof(*detail);
        if (!SetupDiGetDeviceInterfaceDetailA(info, &did, detail, needed, NULL, NULL)) {
            free(detail);
            continue;
        }
        HANDLE handle = CreateFileA(detail->DevicePath, 0,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        if (handle != INVALID_HANDLE_VALUE) {
            HIDD_ATTRIBUTES attributes;
            attributes.Size = sizeof(attributes);
            unsigned short vendor = 0, product = 0;
            if (HidD_GetAttributes(handle, &attributes)) {
                vendor = attributes.VendorID;
                product = attributes.ProductID;
            }
            CloseHandle(handle);
            int known = 0;
            for (int i = 0; i < g_path_count; i++)
                if (strcmp(g_paths[i], detail->DevicePath) == 0)
                    known = 1;
            if (!known && is_pad(vendor, product) && g_path_count < MAX_PADS) {
                strncpy(g_paths[g_path_count], detail->DevicePath, PATH_LEN - 1);
                char *argument = g_paths[g_path_count];
                g_path_count++;
                log_line("pad found: VID=%04X PID=%04X", vendor, product);
                HANDLE thread = CreateThread(NULL, 0, read_thread, argument, 0, NULL);
                if (thread)
                    CloseHandle(thread);
            }
        }
        free(detail);
    }
    SetupDiDestroyDeviceInfoList(info);
}

int pad_start(void)
{
    InitializeCriticalSection(&g_lock);
    memset(&g_state, 0, sizeof(g_state));
    g_state.connected = 0;
    pad_scan();
    if (!g_path_count)
        log_line("no pad found at start");
    return g_path_count > 0;
}

void pad_stop(void)
{
    InterlockedExchange(&g_stop, 1);
}

void pad_snapshot(PadState *out)
{
    EnterCriticalSection(&g_lock);
    *out = g_state;
    LeaveCriticalSection(&g_lock);
}
