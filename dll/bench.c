/* Measures how fast we can read and hash memory, to size the scanner.
 *   gcc -O2 -static -o bench.exe bench.c -lpsapi */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint32_t fnv(const unsigned char *data, size_t size)
{
    uint64_t h = 1469598103934665603ull;
    size_t i = 0;
    for (; i + 8 <= size; i += 8) {
        uint64_t w;
        memcpy(&w, data + i, 8);
        h = (h ^ w) * 1099511628211ull;
    }
    for (; i < size; i++) {
        h ^= data[i];
        h *= 1099511628211ull;
    }
    return (uint32_t)(h ^ (h >> 32));
}

int main(void)
{
    size_t total = (size_t)2 * 1024 * 1024 * 1024;
    unsigned char *mem = (unsigned char *)VirtualAlloc(NULL, total, MEM_COMMIT | MEM_RESERVE,
                                                       PAGE_READWRITE);
    if (!mem) {
        printf("alloc failed\n");
        return 1;
    }
    for (size_t i = 0; i < total; i += 4096)
        mem[i] = (unsigned char)i;

    size_t chunk = 4 * 1024 * 1024;
    unsigned char *buf = (unsigned char *)malloc(chunk);
    size_t pages = 0;
    DWORD t0 = GetTickCount();
    volatile uint32_t sink = 0;
    for (size_t off = 0; off + chunk <= total; off += chunk) {
        SIZE_T got = 0;
        if (!ReadProcessMemory(GetCurrentProcess(), mem + off, buf, chunk, &got) || got != chunk)
            break;
        for (size_t p = 0; p + 4096 <= chunk; p += 4096) {
            sink ^= fnv(buf + p, 4096);
            pages++;
        }
    }
    DWORD ms = GetTickCount() - t0;
    double gb = (double)pages * 4096.0 / (1024.0 * 1024.0 * 1024.0);
    printf("%zu pages, %.1f GB in %lu ms = %.2f GB/s (sink %u)\n", pages, gb, ms,
           ms ? gb / (ms / 1000.0) : 0.0, sink);
    return 0;
}
