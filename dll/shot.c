/*
 * Shot detection for Watch Dogs: Legion.
 *
 * The game does not report its own rumble or call scePadSetVibration when the
 * player shoots on PC.  A hook in the weapon slot read (module + 0x247c3e0)
 * captures the player's controller object.  From that object:
 *
 *   ctrl + 0xe8 -> weapon component
 *   wpn  + 0x98    item id of the weapon (high bit set for a real item)
 *   wpn  + 0xa4    rounds in the clip (drops by one for each bullet)
 *
 * Each drop of the clip count is one shot.  Two gaps under 170 ms in a row
 * mean an automatic weapon; a longer gap means a semi-automatic one.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <stdint.h>
#include <string.h>

#include "log.h"
#include "lua.h"
#include "shot.h"

/* Data shared with shot.S. */
volatile unsigned long long g_slot_count = 0;
volatile unsigned long long g_slot_ctrl = 0;
volatile unsigned long long g_slot_out = 0;
volatile unsigned int g_slot_idx = 0;
volatile unsigned long long g_slot_back = 0;

extern void shot_stub_slot(void);

#define MODULE_NAME "DuniaDemo_clang_64_dx12.dll"
#define SLOT_RVA 0x247c3e0ULL

static int g_installed = 0;   /* 0 = still trying, 1 = done */
static int g_install_tried = 0;

/* --- inline hook helper ------------------------------------------------ */

static void *alloc_near(uintptr_t target)
{
    uintptr_t min = target > 0x7FFF0000ULL ? target - 0x7FFF0000ULL : 0x10000ULL;
    uintptr_t max = target + 0x7FFF0000ULL;
    uintptr_t a = min & ~0xFFFFULL;
    int tries = 0;
    while (a < max && tries < 200000) {
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery((void *)a, &mbi, sizeof(mbi)))
            break;
        uintptr_t rend = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
        if (mbi.State == MEM_FREE && mbi.RegionSize >= 0x1000) {
            void *p = VirtualAlloc((void *)a, 0x1000, MEM_COMMIT | MEM_RESERVE,
                                   PAGE_EXECUTE_READWRITE);
            if (p)
                return p;
        }
        if (rend <= a)
            break;
        a = (rend + 0xFFFFULL) & ~0xFFFFULL;
        tries++;
    }
    return NULL;
}

/* Only the threads this code suspended are resumed: the game may keep some
 * threads suspended on purpose, and resuming those would break it. */
#define MAX_SUSPENDED 512
static HANDLE g_suspended[MAX_SUSPENDED];
static int g_suspended_count = 0;

static void suspend_other_threads(int suspend)
{
    DWORD pid = GetCurrentProcessId();
    DWORD self = GetCurrentThreadId();
    if (!suspend) {
        for (int i = 0; i < g_suspended_count; i++) {
            if (g_suspended[i]) {
                ResumeThread(g_suspended[i]);
                CloseHandle(g_suspended[i]);
            }
        }
        g_suspended_count = 0;
        return;
    }
    g_suspended_count = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE)
        return;
    THREADENTRY32 te;
    te.dwSize = sizeof(te);
    if (Thread32First(snap, &te)) {
        do {
            if (te.dwSize >= FIELD_OFFSET(THREADENTRY32, th32OwnerProcessID) +
                                 sizeof(te.th32OwnerProcessID) &&
                te.th32OwnerProcessID == pid && te.th32ThreadID != self &&
                g_suspended_count < MAX_SUSPENDED) {
                HANDLE h = OpenThread(THREAD_SUSPEND_RESUME, FALSE, te.th32ThreadID);
                if (h) {
                    if (SuspendThread(h) != (DWORD)-1)
                        g_suspended[g_suspended_count++] = h;
                    else
                        CloseHandle(h);
                }
            }
            te.dwSize = sizeof(te);
        } while (Thread32Next(snap, &te));
    }
    CloseHandle(snap);
}

static int patch_site(const char *name, uintptr_t target, const unsigned char *orig,
                      size_t orig_len, void *stub, volatile unsigned long long *back_slot)
{
    if (orig_len < 5 || orig_len > 16)
        return 0;
    if (memcmp((const void *)target, orig, orig_len) != 0)
        return 0;

    /* Relay within +-2 GB: FF 25 00 00 00 00 <stub>. */
    unsigned char *relay = (unsigned char *)alloc_near(target);
    if (!relay)
        return 0;
    relay[0] = 0xFF;
    relay[1] = 0x25;
    relay[2] = 0;
    relay[3] = 0;
    relay[4] = 0;
    relay[5] = 0;
    uint64_t stub_addr = (uint64_t)(uintptr_t)stub;
    memcpy(relay + 6, &stub_addr, 8);

    *back_slot = (unsigned long long)(target + orig_len);

    int64_t delta = (int64_t)(uintptr_t)relay - (int64_t)(target + 5);
    if (delta > 0x7FFFFFFFLL || delta < -0x80000000LL)
        return 0;

    unsigned char patch[16];
    memset(patch, 0x90, sizeof(patch));
    patch[0] = 0xE9;
    int32_t rel = (int32_t)delta;
    memcpy(patch + 1, &rel, 4);

    suspend_other_threads(1);
    DWORD old = 0;
    int ok = 0;
    if (VirtualProtect((void *)target, orig_len, PAGE_EXECUTE_READWRITE, &old)) {
        memcpy((void *)target, patch, orig_len);
        FlushInstructionCache(GetCurrentProcess(), (void *)target, orig_len);
        VirtualProtect((void *)target, orig_len, old, &old);
        ok = 1;
    }
    suspend_other_threads(0);
    if (ok)
        log_line("shot: %s hook at %p (relay %p)", name, (void *)target, relay);
    return ok;
}

void shot_init(void)
{
    if (g_installed)
        return;
    if (!g_install_tried) {
        g_install_tried = 1;
        log_line("shot: hooking the weapon slot read in %s", MODULE_NAME);
    }
    HMODULE mod = GetModuleHandleA(MODULE_NAME);
    if (!mod)
        return;
    uintptr_t base = (uintptr_t)mod;

    static const unsigned char slot_orig[] = { 0x48, 0x89, 0xD0, 0x41, 0x83, 0xF8, 0xFF };
    if (!patch_site("slot", base + SLOT_RVA, slot_orig, sizeof(slot_orig),
                    (void *)shot_stub_slot, &g_slot_back))
        log_line("shot: slot not patched at %p (bytes differ or no relay)",
                 (void *)(base + SLOT_RVA));
    g_installed = 1;
}

/* --- clip ammo watch --------------------------------------------------- */

static uintptr_t g_wctrl = 0;   /* controller whose +0xe8 is read */
static uintptr_t g_wwpn = 0;    /* weapon component seen last */
static unsigned int g_wclip = 0;
static int g_whave = 0;
static DWORD g_wseq = 0;
static DWORD g_wlast = 0;
static DWORD g_wgap = 0;
static int g_wauto = -1;
static int g_wshort = 0;
static int g_wlog = 0;

static int page_readable(DWORD protect)
{
    if (protect & PAGE_GUARD)
        return 0;
    switch (protect & 0xFF) {
    case PAGE_READONLY:
    case PAGE_READWRITE:
    case PAGE_WRITECOPY:
    case PAGE_EXECUTE_READ:
    case PAGE_EXECUTE_READWRITE:
    case PAGE_EXECUTE_WRITECOPY:
        return 1;
    default:
        return 0;
    }
}

static int read_exact(uintptr_t addr, void *out, size_t size)
{
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery((void *)addr, &mbi, sizeof(mbi)))
        return 0;
    if (mbi.State != MEM_COMMIT || !page_readable(mbi.Protect))
        return 0;
    uintptr_t rend = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
    if (addr + size > rend)
        return 0;
    memcpy(out, (void *)addr, size);
    return 1;
}

DWORD shot_seq(void)
{
    return g_wseq;
}

int shot_auto(void)
{
    return g_wauto;
}

int shot_gap(void)
{
    return (int)g_wgap;
}

static void shot_watch(DWORD now)
{
    uintptr_t ctrl = (uintptr_t)g_slot_ctrl;
    if (!ctrl || !lua_deep())
        return;
    if (ctrl != g_wctrl) {
        g_wctrl = ctrl;
        g_wwpn = 0;
        g_whave = 0;
    }
    uintptr_t wpn = 0;
    if (!read_exact(ctrl + 0xe8, &wpn, sizeof(wpn)) || !wpn) {
        g_whave = 0;
        return;
    }
    uint64_t item = 0;
    uint32_t clip = 0;
    if (!read_exact(wpn + 0x98, &item, sizeof(item)) ||
        !read_exact(wpn + 0xa4, &clip, sizeof(clip))) {
        g_whave = 0;
        return;
    }
    /* A weapon item id always has the high bit set; anything else is not
     * the weapon component. */
    if ((item >> 63) == 0 || clip > 5000) {
        g_whave = 0;
        return;
    }
    if (wpn != g_wwpn) {
        g_wwpn = wpn;
        g_whave = 1;
        g_wclip = clip;
        if (g_wlog < 30) {
            g_wlog++;
            log_line("shotwatch: weapon=%p item=%llx clip=%u", (void *)wpn,
                     (unsigned long long)item, clip);
        }
        return;
    }
    if (!g_whave) {
        g_whave = 1;
        g_wclip = clip;
        return;
    }
    if (clip < g_wclip) {
        DWORD delta = g_wclip - clip;
        g_wclip = clip;
        DWORD since = g_wlast ? now - g_wlast : 0;
        g_wgap = since;
        g_wlast = now;
        g_wseq += delta;
        if (since > 30 && since < 170) {
            if (g_wshort < 2)
                g_wshort++;
            if (g_wshort >= 2 && g_wauto != 1) {
                g_wauto = 1;
                log_line("shotwatch: automatic (gaps under 170 ms)");
            }
        } else if (since >= 170) {
            g_wshort = 0;
            if (g_wauto != 0) {
                g_wauto = 0;
                log_line("shotwatch: semi automatic (gap %lu ms)", (unsigned long)since);
            }
        }
        if (g_wlog < 60) {
            g_wlog++;
            log_line("shotwatch: shot #%lu delta=%lu clip=%u gap=%lu ms item=%llx",
                     (unsigned long)g_wseq, (unsigned long)delta, clip,
                     (unsigned long)since, (unsigned long long)item);
        }
    } else if (clip > g_wclip) {
        g_wclip = clip;
        if (g_wlog < 60) {
            g_wlog++;
            log_line("shotwatch: reload clip=%u", clip);
        }
    }
}

void shot_poll(DWORD now)
{
    shot_watch(now);
}
