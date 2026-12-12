/* Hold a hard wall on the right trigger for 10 s.

 * Usage: sendtest.exe raw          plain socket, hand written packet
 *        sendtest.exe timeout      plain socket, SO_RCVTIMEO on, same packet
 *        sendtest.exe ping         socket from dsx_init, hand written packet
 *        sendtest.exe built        socket from dsx_init, dsx_trigger packet
 * Build: gcc sendtest.c dsx.c log.c -o sendtest.exe -lws2_32 -static
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <winsock2.h>

#include "dsx.h"
#include "log.h"

static SOCKET g_socket = INVALID_SOCKET;
static struct sockaddr_in g_address;

static const char *PACKET = "{\"instructions\":[{\"type\":1,\"parameters\":[0,2,21,1,8]}]}";

static int raw(const char *json)
{
    int result = sendto(g_socket, json, (int)strlen(json), 0,
                        (struct sockaddr *)&g_address, sizeof(g_address));
    if (result == SOCKET_ERROR)
        printf("raw failed %d\n", WSAGetLastError());
    return result;
}

int main(int argc, char **argv)
{
    const char *mode = argc > 1 ? argv[1] : "built";
    WSADATA data;
    WSAStartup(MAKEWORD(2, 2), &data);

    int built = strcmp(mode, "built") == 0;
    int via_ping = strcmp(mode, "ping") == 0;

    if (built || via_ping) {
        if (!dsx_init(6969)) {
            printf("init failed\n");
            return 1;
        }
        if (via_ping)
            printf("ping: %d\n", dsx_ping());
    }

    if (!built) {
        g_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        memset(&g_address, 0, sizeof(g_address));
        g_address.sin_family = AF_INET;
        g_address.sin_port = htons(6969);
        g_address.sin_addr.s_addr = inet_addr("127.0.0.1");
        if (strcmp(mode, "timeout") == 0) {
            int timeout = 5;
            setsockopt(g_socket, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof(timeout));
        }
    }

    if (strcmp(mode, "abtest") == 0) {
        int hard[2] = {1, 8};
        if (!dsx_init(6969)) {
            printf("init failed\n");
            return 1;
        }
        printf(">>> PHASE 1 raw 8 s\n");
        for (int i = 0; i < 40; i++) {
            int result = sendto(g_socket, PACKET, (int)strlen(PACKET), 0,
                                (struct sockaddr *)&g_address, sizeof(g_address));
            (void)result;
            Sleep(200);
        }
        printf(">>> gap\n");
        Sleep(4000);
        printf(">>> PHASE 2 built 8 s\n");
        for (int i = 0; i < 40; i++) {
            dsx_trigger(DSX_SIDE_RIGHT, DSX_TRIGGER_FEEDBACK, hard, 2);
            Sleep(200);
        }
        printf(">>> gap\n");
        Sleep(4000);
        printf(">>> PHASE 3 raw 8 s\n");
        for (int i = 0; i < 40; i++) {
            sendto(g_socket, PACKET, (int)strlen(PACKET), 0,
                   (struct sockaddr *)&g_address, sizeof(g_address));
            Sleep(200);
        }
        raw("{\"instructions\":[{\"type\":7,\"parameters\":[0]}]}");
        dsx_reset();
        printf("done\n");
        return 0;
    }

    printf("%s wall 10 s\n", mode);
    if (built) {
        int hard[2] = {1, 8};
        for (int i = 0; i < 50; i++) {
            dsx_trigger(DSX_SIDE_RIGHT, DSX_TRIGGER_FEEDBACK, hard, 2);
            Sleep(200);
        }
        dsx_reset();
        dsx_shutdown();
    } else {
        for (int i = 0; i < 50; i++) {
            raw(PACKET);
            if (strcmp(mode, "timeout") == 0 && i == 0) {
                char reply[256];
                int got = recvfrom(g_socket, reply, sizeof(reply) - 1, 0, NULL, NULL);
                printf("reply after first: %d\n", got);
            }
            Sleep(200);
        }
        raw("{\"instructions\":[{\"type\":7,\"parameters\":[0]}]}");
    }
    printf("done\n");
    return 0;
}
