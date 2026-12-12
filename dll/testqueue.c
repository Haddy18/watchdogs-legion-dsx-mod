/* Check the queue and the helper without the game.

 * Creates the shared queue, starts dsxhelper.exe and writes a hard wall on the
 * right trigger for 15 s.  Hold the right trigger.
 *
 * Build: gcc testqueue.c -o testqueue.exe -static -lws2_32
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "dsx_queue.h"

static void push(DsxQueue *queue, const char *json)
{
    LONG head = queue->head;
    while (head - queue->tail >= DSXQ_SLOTS)
        Sleep(1);
    strncpy(queue->entries[head % DSXQ_SLOTS], json, DSXQ_ENTRY - 1);
    queue->head = head + 1;
}

int main(void)
{
    HANDLE mapping = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0,
                                        sizeof(DsxQueue), DSX_QUEUE_NAME);
    if (!mapping) {
        printf("mapping failed %lu\n", GetLastError());
        return 1;
    }
    DsxQueue *queue = (DsxQueue *)MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0,
                                                sizeof(DsxQueue));
    if (!queue) {
        printf("view failed %lu\n", GetLastError());
        return 1;
    }
    queue->head = 0;
    queue->tail = 0;
    queue->connected = 0;
    queue->heartbeat = (LONG)GetTickCount();

    STARTUPINFOA info;
    PROCESS_INFORMATION process;
    memset(&info, 0, sizeof(info));
    info.cb = sizeof(info);
    memset(&process, 0, sizeof(process));
    if (!CreateProcessA("dsxhelper.exe", NULL, NULL, NULL, FALSE, CREATE_NO_WINDOW,
                        NULL, NULL, &info, &process)) {
        printf("helper failed %lu\n", GetLastError());
        return 1;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);

    printf("wall 15 s, hold the right trigger\n");
    for (int i = 0; i < 75; i++) {
        push(queue, "{\"instructions\":[{\"type\":1,\"parameters\":[0,2,21,1,8]}]}");
        queue->heartbeat = (LONG)GetTickCount();
        Sleep(200);
    }
    Sleep(3000);
    printf("done\n");
    return 0;
}
