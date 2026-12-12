/*
 * Listen to the game's own rumble.
 *
 * The game imports scePadSetVibration from libscepad.dll, so every vibration
 * it asks the pad for passes through that one import.  We point the import at
 * our function, call the real one, and write the two motor values in the log.
 * A shot is a strong short burst, so the time between bursts is the fire
 * cadence: that is how the mod can tell a pistol from a rifle without asking
 * the game anything.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <string.h>

#include "log.h"
#include "rumble.h"

typedef int (*vib_fn)(int, const unsigned char *);
static vib_fn g_real = NULL;

static unsigned char g_last_large = 0;
static unsigned char g_last_small = 0;
static int g_have_last = 0;
static DWORD g_last_burst = 0;
static DWORD g_events = 0;
static DWORD g_bursts = 0;

/* A "burst" is a clamp the player can feel, not idle ticking. */
#define BURST_LEVEL 40

/* A full auto weapon repeats a clamp quickly; a pistol needs a new press.
 * Three short gaps in a row are enough to call it automatic. */
#define AUTO_GAP_MS 170
#define AUTO_MIN_GAP_MS 30

static int g_auto = -1;   /* -1 unknown, 0 semi automatic, 1 automatic */
static int g_short_gaps = 0;
static DWORD g_gap = 0;  /* ms between the last two strong bursts */

int rumble_auto(void)
{
    return g_auto;
}

int rumble_gap(void)
{
    return (int)g_gap;
}

static int set_vibration(int handle, const unsigned char *param)
{
    if (param) {
        unsigned char large = param[0];
        unsigned char small = param[1];
        DWORD now = GetTickCount();
        if ((large || small) && (!g_have_last || large != g_last_large || small != g_last_small)) {
            DWORD since = g_last_burst ? now - g_last_burst : 0;
            g_have_last = 1;
            g_events++;
            if (large >= BURST_LEVEL) {
                g_bursts++;
                log_line("rumble: large=%u small=%u gap=%lu ms (%lu)", large, small, since,
                         g_bursts);
                if (since > AUTO_MIN_GAP_MS && since < AUTO_GAP_MS) {
                    if (g_short_gaps < 3)
                        g_short_gaps++;
                    if (g_short_gaps >= 3 && g_auto != 1) {
                        g_auto = 1;
                        log_line("weapon: automatic (gaps under %d ms)", AUTO_GAP_MS);
                    }
                } else if (since >= AUTO_GAP_MS) {
                    g_short_gaps = 0;
                    if (g_auto != 0) {
                        g_auto = 0;
                        log_line("weapon: semi automatic (gap %lu ms)", since);
                    }
                }
                g_last_burst = now;
                g_gap = since;
            } else {
                log_line("rumble: large=%u small=%u weak", large, small);
            }
            g_last_large = large;
            g_last_small = small;
        }
    }
    if (g_real)
        return g_real(handle, param);
    return 0;
}

/* Find "scePadSetVibration" in the game's import table and swap the pointer. */
static int hook_imports(HMODULE mod, const char *dll, const char *func)
{
    unsigned char *base = (unsigned char *)mod;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return 0;
    IMAGE_NT_HEADERS64 *nt = (IMAGE_NT_HEADERS64 *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return 0;

    IMAGE_DATA_DIRECTORY *dir = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir->VirtualAddress || !dir->Size)
        return 0;

    IMAGE_IMPORT_DESCRIPTOR *desc =
        (IMAGE_IMPORT_DESCRIPTOR *)(base + dir->VirtualAddress);
    for (; desc->Name; desc++) {
        const char *name = (const char *)(base + desc->Name);
        if (_stricmp(name, dll) != 0)
            continue;

        IMAGE_THUNK_DATA64 *orig =
            (IMAGE_THUNK_DATA64 *)(base + (desc->OriginalFirstThunk ? desc->OriginalFirstThunk
                                                                   : desc->FirstThunk));
        void **slot = (void **)(base + desc->FirstThunk);
        for (int i = 0; orig[i].u1.AddressOfData; i++) {
            if (orig[i].u1.Ordinal & IMAGE_ORDINAL_FLAG64)
                continue;
            IMAGE_IMPORT_BY_NAME *ibn =
                (IMAGE_IMPORT_BY_NAME *)(base + orig[i].u1.AddressOfData);
            if (strcmp((const char *)ibn->Name, func) != 0)
                continue;

            DWORD old = 0;
            if (!VirtualProtect(&slot[i], sizeof(void *), PAGE_READWRITE, &old))
                return 0;
            g_real = (vib_fn)slot[i];
            slot[i] = (void *)set_vibration;
            VirtualProtect(&slot[i], sizeof(void *), old, &old);
            log_line("rumble: hooked %s!%s at %p", dll, func, (void *)g_real);
            return 1;
        }
    }
    return 0;
}

int rumble_hook(void)
{
    static const char *mods[] = {
        "DuniaDemo_clang_64_dx12.dll",
        "DuniaDemo_clang_64_dx11.dll",
        "DuniaDemo_clang_64_dx12_plus.dll",
        "DuniaDemo_clang_64_dx11_plus.dll",
        NULL
    };
    for (int i = 0; mods[i]; i++) {
        HMODULE mod = GetModuleHandleA(mods[i]);
        if (!mod)
            continue;
        if (hook_imports(mod, "libscepad.dll", "scePadSetVibration"))
            return 1;
    }
    return 0;
}
