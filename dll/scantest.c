/* Checks the scanner outside the game: makes a fake "flag" that turns on and
 * off, then shows whether the scanner finds it.  Build:
 *   gcc -O2 -o scantest.exe scantest.c scan.c log.c -lpsapi */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

#include "scan.h"

int main(void)
{
    unsigned char *block = (unsigned char *)VirtualAlloc(NULL, 8 * 1024 * 1024,
                                                         MEM_COMMIT | MEM_RESERVE,
                                                         PAGE_READWRITE);
    if (!block) {
        printf("alloc failed\n");
        return 1;
    }
    volatile unsigned int *flag = (volatile unsigned int *)(block + 0x400000);
    volatile unsigned int *noise = (volatile unsigned int *)(block + 0x400100);
    *flag = 0;

    printf("flag at 0x%llX\n", (unsigned long long)(uintptr_t)flag);

    printf("round 1: %d candidates\n", scan_round());
    *noise += 7;                 /* value that changes every round: must be dropped */
    *flag = 1;
    printf("round 2: %d candidates\n", scan_round());
    *flag = 0;
    printf("round 3: %d candidates\n", scan_round());
    *flag = 1;
    printf("round 4: %d candidates\n", scan_round());
    scan_dump();
    return 0;
}
