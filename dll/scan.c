/*
 * Watch Dogs: Legion - game state scanner.
 *
 * The mod needs to know what the player is doing (aiming, driving, firing),
 * and the game does not tell anyone.  This file finds those variables:
 *
 *   1. F5 takes a snapshot of the writable memory of the game.
 *   2. You change one thing in the game (get in a car, aim...) and press F5.
 *      Every word that changed on a changed page is a candidate.
 *   3. Undo the change and press F5 again.  A candidate is kept only while it
 *      keeps going back to values it already had: a flag has two states.
 *      A counter takes new values all the time and gets dropped.
 *   4. F6 writes the list to %LOCALAPPDATA%\wdlegion-scan.txt.
 *
 * All reads use ReadProcessMemory on our own process, so a page that goes
 * away in the middle of the scan fails cleanly instead of crashing.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "log.h"
#include "scan.h"

#define PAGE_SZ 4096
#define MAX_REGIONS 40000
#define MAX_PAGES 4000000     /* 16 GB, far more than the game uses */
#define MAX_CANDS 4000000    /* 64 MB: a car or a menu can change a lot */
#define MAX_CHANGED_PAGES 60000
#define CHUNK (4 * 1024 * 1024)

typedef struct {
    uintptr_t base;
    size_t size;
} Region;

typedef struct {
    uintptr_t addr;
    uint32_t sum;
} PageSum;

enum { KIND_INT = 0, KIND_FLOAT = 1, KIND_BYTE = 2 };

typedef struct {
    uintptr_t addr;
    uint32_t value;    /* value seen in this round */
    uint32_t value2;   /* the other value it had, 0xFFFFFFFF if none yet */
    unsigned char kind;
} Cand;

static Region  g_regions[MAX_REGIONS];
static int     g_region_count;

static PageSum *g_pages = NULL;
static size_t   g_page_count;
static PageSum *g_prev = NULL;
static size_t   g_prev_count;

static Cand   *g_cands = NULL;
static size_t  g_cand_count;
static int     g_round = 0;


/* --- helpers ------------------------------------------------------------ */

/* 8 bytes per step: 12 GB of memory is too slow at one byte per step. */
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

static int read_mem(uintptr_t addr, void *out, size_t size)
{
    SIZE_T got = 0;
    if (!ReadProcessMemory(GetCurrentProcess(), (LPCVOID)addr, out, size, &got))
        return 0;
    return got == size;
}

static int is_own_module(uintptr_t addr)
{
    static uintptr_t lo = 0, hi = 0;
    if (!lo) {
        HMODULE self = GetModuleHandleA("dinput8.dll");
        if (!self)
            return 0;
        IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)self;
        IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)((char *)self + dos->e_lfanew);
        lo = (uintptr_t)self;
        hi = lo + nt->OptionalHeader.SizeOfImage;
    }
    return addr >= lo && addr < hi;
}

/* Module name + offset for an address, for a readable dump. */
static void describe(uintptr_t addr, char *out, size_t size)
{
    HMODULE mods[512];
    DWORD needed = 0;
    if (EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &needed)) {
        int count = (int)(needed / sizeof(HMODULE));
        for (int i = 0; i < count; i++) {
            IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)mods[i];
            if (dos->e_magic != IMAGE_DOS_SIGNATURE)
                continue;
            IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)((char *)mods[i] + dos->e_lfanew);
            uintptr_t base = (uintptr_t)mods[i];
            uintptr_t end = base + nt->OptionalHeader.SizeOfImage;
            if (addr < base || addr >= end)
                continue;
            char path[MAX_PATH];
            const char *name = "?";
            if (GetModuleFileNameA(mods[i], path, sizeof(path))) {
                const char *slash = strrchr(path, '\\');
                name = slash ? slash + 1 : path;
            }
            snprintf(out, size, "%s+%llX", name, (unsigned long long)(addr - base));
            return;
        }
    }
    snprintf(out, size, "0x%llX", (unsigned long long)addr);
}

/* --- memory map --------------------------------------------------------- */

static void build_regions(void)
{
    g_region_count = 0;
    uintptr_t addr = 0x10000;
    while (addr < 0x7FFFFFFF0000ull) {
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery((LPCVOID)addr, &mbi, sizeof(mbi)))
            break;
        uintptr_t base = (uintptr_t)mbi.BaseAddress;
        size_t size = mbi.RegionSize;
        if (!size)
            break;

        /* Private memory holds the game state.  Image memory is code and
         * read-only data: it almost never changes, so we skip it. */
        int ok = mbi.State == MEM_COMMIT && mbi.Type == MEM_PRIVATE;
        if (ok) {
            DWORD p = mbi.Protect & 0xFF;
            ok = (p == PAGE_READWRITE || p == PAGE_WRITECOPY ||
                  p == PAGE_EXECUTE_READWRITE || p == PAGE_EXECUTE_WRITECOPY);
            if (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS | PAGE_NOCACHE))
                ok = 0;
            if (ok && is_own_module(base))
                ok = 0;
        }
        if (ok && g_region_count < MAX_REGIONS) {
            g_regions[g_region_count].base = base;
            g_regions[g_region_count].size = size;
            g_region_count++;
        }
        addr = base + size;
        if (addr <= base)
            break;
    }
}

#define MAX_THREADS 8

typedef struct {
    int first_region, last_region;  /* region range for this thread */
    PageSum *out;                   /* where to write */
    size_t index;                   /* first slot to write */
    size_t limit;                   /* slots available */
    size_t written;
} Slice;

/* Sums the pages of one slice.  Each thread writes its own part of the shared
 * array, so there is nothing to lock. */
static DWORD WINAPI slice_thread(LPVOID arg)
{
    Slice *s = (Slice *)arg;
    unsigned char *buf = (unsigned char *)malloc(CHUNK);
    if (!buf)
        return 0;

    size_t n = s->index;
    size_t end = s->index + s->limit;
    for (int i = s->first_region; i <= s->last_region && n < end; i++) {
        uintptr_t start = g_regions[i].base;
        size_t left = g_regions[i].size;
        while (left && n < end) {
            size_t want = left > CHUNK ? CHUNK : left;
            if (!read_mem(start, buf, want))
                break;
            for (size_t off = 0; off + PAGE_SZ <= want && n < end; off += PAGE_SZ) {
                s->out[n].addr = start + off;
                s->out[n].sum = fnv(buf + off, PAGE_SZ);
                n++;
            }
            start += want;
            left -= want;
        }
    }
    s->written = n - s->index;
    free(buf);
    return 0;
}

/* Checksum of every page in the game memory.  The regions are in address
 * order, so the output stays sorted and needs no qsort afterwards. */
static size_t build_pages(void)
{
    size_t total = 0;
    for (int i = 0; i < g_region_count; i++)
        total += g_regions[i].size / PAGE_SZ;
    if (total > MAX_PAGES)
        total = MAX_PAGES;
    if (!total)
        return 0;

    PageSum *pages = (PageSum *)malloc(total * sizeof(PageSum));
    if (!pages)
        return 0;

    SYSTEM_INFO si;
    GetSystemInfo(&si);
    int threads = (int)si.dwNumberOfProcessors;
    if (threads > MAX_THREADS)
        threads = MAX_THREADS;
    if (threads < 1)
        threads = 1;

    Slice slices[MAX_THREADS];
    size_t per = total / (size_t)threads + 1;
    int t = 0;
    size_t index = 0;
    slices[0].first_region = 0;
    for (int i = 0; i < g_region_count; i++) {
        index += g_regions[i].size / PAGE_SZ;
        if (index >= (size_t)(t + 1) * per && t + 1 < threads) {
            slices[t].last_region = i;
            slices[t].written = 0;
            t++;
            slices[t].first_region = i + 1;
        }
    }
    slices[t].last_region = g_region_count - 1;
    slices[t].written = 0;
    t++;

    /* Fill the slot ranges now that every slice knows its regions. */
    index = 0;
    for (int i = 0; i < t; i++) {
        size_t n = 0;
        for (int r = slices[i].first_region; r <= slices[i].last_region; r++)
            n += g_regions[r].size / PAGE_SZ;
        slices[i].out = pages;
        slices[i].index = index;
        slices[i].limit = n;
        index += n;
    }

    HANDLE handles[MAX_THREADS];
    int started = 0;
    for (int i = 0; i < t; i++) {
        HANDLE h = CreateThread(NULL, 0, slice_thread, &slices[i], 0, NULL);
        if (h)
            handles[started++] = h;
        else
            slice_thread(&slices[i]);   /* fall back to this thread */
    }
    if (started)
        WaitForMultipleObjects(started, handles, TRUE, INFINITE);
    for (int i = 0; i < started; i++)
        CloseHandle(handles[i]);

    /* Threads write in order, so the list is already sorted by address. */
    size_t n = 0;
    for (int i = 0; i < t; i++)
        n = slices[i].index + slices[i].written;

    free(g_prev);
    g_prev = g_pages;
    g_prev_count = g_page_count;
    g_pages = pages;
    g_page_count = n;
    log_line("scan: %zu pages summed with %d threads", n, t);
    return n;
}

/* --- candidate handling ------------------------------------------------- */

static int flag_like(uint32_t v, unsigned char *kind)
{
    float f;
    if (v == 0 || v == 1) { *kind = KIND_INT; return 1; }
    if (v < 256)          { *kind = KIND_BYTE; return 1; }
    memcpy(&f, &v, 4);
    if (f > -0.001f && f < 1.001f) { *kind = KIND_FLOAT; return 1; }
    if (v < 100000)       { *kind = KIND_INT; return 1; }
    return 0;
}

static void add_cand(uintptr_t addr, uint32_t value, unsigned char kind)
{
    if (g_cand_count >= MAX_CANDS) {
        static int warned = 0;
        if (!warned) {
            warned = 1;
            log_line("scan: candidate list full, later ones dropped");
        }
        return;
    }
    g_cands[g_cand_count].addr = addr;
    g_cands[g_cand_count].value = value;
    g_cands[g_cand_count].value2 = 0xFFFFFFFFu;
    g_cands[g_cand_count].kind = kind;
    g_cand_count++;
}

/* Walk the pages that changed since the last round and keep the words that
 * look like a flag. */
static void collect_changed(void)
{
    size_t changed = 0;
    unsigned char *page = (unsigned char *)malloc(PAGE_SZ);
    if (!page)
        return;

    size_t j = 0;
    for (size_t i = 0; i < g_page_count && changed < MAX_CHANGED_PAGES; i++) {
        while (j < g_prev_count && g_prev[j].addr < g_pages[i].addr)
            j++;
        int differs = 1;
        if (j < g_prev_count && g_prev[j].addr == g_pages[i].addr && g_prev[j].sum == g_pages[i].sum)
            differs = 0;
        if (!differs)
            continue;
        changed++;
        if (!read_mem(g_pages[i].addr, page, PAGE_SZ))
            continue;
        for (size_t off = 0; off + 4 <= PAGE_SZ; off += 4) {
            uint32_t v;
            memcpy(&v, page + off, 4);
            unsigned char kind;
            if (flag_like(v, &kind))
                add_cand(g_pages[i].addr + off, v, kind);
        }
    }
    free(page);
    log_line("scan: %zu pages changed, %zu candidates kept", changed, g_cand_count);
}

/* Keep only the candidates that only ever take two values.  A gameplay flag
 * has two states; a timer or a counter keeps taking new values and is dropped
 * here, so the list shrinks fast.  Every round the player must go back to the
 * previous state (on foot, in car, on foot, in car...). */
static void filter_two_states(void)
{
    size_t kept = 0;
    size_t two = 0;
    for (size_t i = 0; i < g_cand_count; i++) {
        Cand c = g_cands[i];
        uint32_t v = 0;
        if (!read_mem(c.addr, &v, 4))
            continue;

        if (v == c.value) {
            continue;   /* it did not move: not tied to the change */
        } else if (c.value2 == 0xFFFFFFFFu) {
            /* First time it moves: remember both states. */
            c.value2 = c.value;
            c.value = v;
        } else if (v == c.value2) {
            /* Back to the other state: good sign. */
            uint32_t t = c.value;
            c.value = v;
            c.value2 = t;
        } else {
            continue;   /* a third value: not a flag */
        }

        if (c.value2 != 0xFFFFFFFFu)
            two++;
        g_cands[kept++] = c;
    }
    log_line("scan: %zu candidates left, %zu of them with two states", kept, two);
    g_cand_count = kept;
}

void scan_reset(void)
{
    free(g_pages);
    free(g_prev);
    g_pages = g_prev = NULL;
    g_page_count = g_prev_count = 0;
    g_cand_count = 0;
    g_round = 0;
    log_line("scan: reset");
}

static volatile LONG g_busy = 0;

int scan_busy(void)
{
    return g_busy != 0;
}

static int scan_round_work(void)
{
    DWORD t0 = GetTickCount();
    g_round++;

    /* Free the list before the first diff: nothing to compare against yet. */
    if (g_round == 1) {
        g_cand_count = 0;
        free(g_cands);
        g_cands = NULL;
    }
    if (!g_cands) {
        g_cands = (Cand *)malloc(MAX_CANDS * sizeof(Cand));
        if (!g_cands) {
            log_line("scan: out of memory");
            return 0;
        }
    }

    build_regions();
    size_t pages = build_pages();
    if (!pages) {
        log_line("scan: no readable memory");
        return 0;
    }

    if (g_round == 1) {
        log_line("scan: round 1 baseline, %d regions, %zu pages, %lu ms",
                 g_region_count, pages, GetTickCount() - t0);
        return 0;
    }

    if (g_round == 2)
        collect_changed();
    else
        filter_two_states();

    log_line("scan: round %d done, %d candidates, %lu ms", g_round, (int)g_cand_count,
             GetTickCount() - t0);
    return (int)g_cand_count;
}

static DWORD WINAPI round_thread(LPVOID unused)
{
    (void)unused;
    int n = scan_round_work();
    log_line("scan: round %d finished, %d candidates", g_round, n);
    InterlockedExchange(&g_busy, 0);
    return 0;
}

/* Runs in the background: a round must not stop the game or lose key presses. */
int scan_round_async(void)
{
    if (InterlockedCompareExchange(&g_busy, 1, 0) != 0) {
        log_line("scan: round still running, key ignored");
        return 0;
    }
    HANDLE thread = CreateThread(NULL, 0, round_thread, NULL, 0, NULL);
    if (!thread) {
        InterlockedExchange(&g_busy, 0);
        log_line("scan: cannot start the scan thread");
        return 0;
    }
    CloseHandle(thread);
    return 1;
}

int scan_round(void)
{
    return scan_round_work();
}

void scan_dump(void)
{
    if (g_busy) {
        log_line("scan: round running, wait before writing the list");
        return;
    }
    const char *local = getenv("LOCALAPPDATA");
    char path[MAX_PATH];
    snprintf(path, sizeof(path), "%s\\wdlegion-scan.txt", local ? local : ".");

    FILE *f = fopen(path, "w");
    if (!f) {
        log_line("scan: cannot write %s", path);
        return;
    }
    fprintf(f, "round %d, %d candidates\n", g_round, (int)g_cand_count);
    for (size_t i = 0; i < g_cand_count; i++) {
        char where[160];
        describe(g_cands[i].addr, where, sizeof(where));
        float as_float;
        memcpy(&as_float, &g_cands[i].value, 4);
        if (g_cands[i].value2 == 0xFFFFFFFFu)
            fprintf(f, "%-56s value=0x%08X int=%u float=%.4f\n", where, g_cands[i].value,
                    g_cands[i].value, as_float);
        else
            fprintf(f, "%-56s value=0x%08X int=%u float=%.4f other=0x%08X\n", where,
                    g_cands[i].value, g_cands[i].value, as_float, g_cands[i].value2);
    }
    fclose(f);
    log_line("scan: %d candidates written to %s", (int)g_cand_count, path);
}
