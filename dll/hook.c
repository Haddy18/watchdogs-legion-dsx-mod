/*
 * Watch Dogs: Legion - in-game DSX mod.
 *
 * Loaded as dinput8.dll (the engine imports DirectInput8Create).  It forwards
 * that export to the real system DLL and then runs the mod from inside the
 * game: reads the controller, decides the effects and sends them to DSX.
 *
 * Keys: F5 = ask the game's Lua right now (only for checking),
 *       F6 = write the memory scan candidate list,
 *       F4 = dump every global and function of the game to a file.
 * The mod arms itself once the game is past its loading screen.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#include <dinput.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "dsx.h"
#include "effects.h"
#include "log.h"
#include "lua.h"
#include "pad.h"
#include "rumble.h"
#include "scan.h"

/* 1 when the named file exists in %LOCALAPPDATA%: used as a test switch. */
static int flag_file(const char *name)
{
    char path[MAX_PATH];
    const char *base = getenv("LOCALAPPDATA");
    snprintf(path, sizeof(path), "%s\\%s", base ? base : ".", name);
    FILE *f = fopen(path, "rb");
    if (!f)
        return 0;
    fclose(f);
    return 1;
}

/* --- DirectInput forwarding -------------------------------------------- */

typedef HRESULT(WINAPI *DirectInput8Create_t)(HINSTANCE, DWORD, REFIID, LPVOID *, LPUNKNOWN);
static DirectInput8Create_t g_real_dinput8create = NULL;

__declspec(dllexport) HRESULT WINAPI DirectInput8Create(HINSTANCE instance, DWORD version,
                                                        REFIID riid, LPVOID *out,
                                                        LPUNKNOWN outer)
{
    if (!g_real_dinput8create) {
        HMODULE mod = LoadLibraryA("C:\\Windows\\System32\\dinput8.dll");
        if (mod)
            g_real_dinput8create = (DirectInput8Create_t)GetProcAddress(mod, "DirectInput8Create");
    }
    if (!g_real_dinput8create)
        return E_FAIL;
    return g_real_dinput8create(instance, version, riid, out, outer);
}

/* --- main loop ---------------------------------------------------------- */

static volatile LONG g_running = 1;
static int g_dsx_ok = 0;
/* When the pad last gave a new order.  A phone call plays in the narrative
 * queue, like a cinematic, but the player still drives: the pad is the way to
 * tell the two apart. */
static volatile LONG g_input_at = 0;
#define INPUT_QUIET_MS 2500

static int pad_changed(const PadState *a, const PadState *b)
{
    if (a->buttons != b->buttons)
        return 1;
    if (abs(a->l2 - b->l2) > 2 || abs(a->r2 - b->r2) > 2)
        return 1;
    if (abs(a->lx - b->lx) > 3 || abs(a->ly - b->ly) > 3)
        return 1;
    if (abs(a->rx - b->rx) > 3 || abs(a->ry - b->ry) > 3)
        return 1;
    return 0;
}

/* The game's Lua belongs to the game's own thread.  Calling it from the mod
 * thread crashes the game.  So the mod borrows the game window's message
 * thread: F5 posts a message, the game pumps it, and the Lua call runs there,
 * between two of the game's own Lua calls. */

#define WM_WDL_LUA (WM_USER + 0x510)

static HWND g_wnd = NULL;
static WNDPROC g_old_proc = NULL;
static volatile LONG g_dump_request = 0;  /* F4: run the dump on the game thread */
static int g_lua_value = -2; /* start off any real value so the first log shows */
/* Calling the game's Lua while it still loads (the splash window) crashes
 * it.  So the calls stay off until the real game window has been up for a
 * while, and F5 can still force them on. */
static volatile LONG g_armed = 0;
static DWORD g_ready_at = 0;   /* when the real game window appeared */
#define ARM_DELAY_MS 12000     /* splash is gone; give the game time to load */

/* The splash window class is NomadSplash, the game window is NomadWD2. */
static int game_window_ready(void)
{
    if (!g_wnd || !IsWindow(g_wnd))
        return 0;
    char cls[128] = "";
    GetClassNameA(g_wnd, cls, sizeof(cls));
    return cls[0] && !strstr(cls, "NomadSplash");
}

static BOOL CALLBACK find_window_cb(HWND hwnd, LPARAM param)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(hwnd))
        return TRUE;
    *(HWND *)param = hwnd;
    return FALSE;
}

static HWND find_game_window(void)
{
    HWND found = NULL;
    EnumWindows(find_window_cb, (LPARAM)&found);
    return found;
}

static LRESULT CALLBACK lua_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    /* Alt-Tab: the log then says whether the game had or lost the focus. */
    if (msg == WM_ACTIVATEAPP)
        log_line("game focus: %s", wp ? "on" : "off");
    if (msg == WM_WDL_LUA) {
        if (!lua_ready())
            return 0;
        static int probe_n = 0;
        probe_n++;
        int v = lua_vehicle();
        static char last_probe[4096] = "";
        if (strcmp(last_probe, lua_probe_text()) != 0) {
            strncpy(last_probe, lua_probe_text(), sizeof(last_probe) - 1);
            last_probe[sizeof(last_probe) - 1] = 0;
            log_line("lua probe %d: %s", probe_n, last_probe);
        }
        /* The one-off scan walks the whole global table: run it only once the
         * engine answers, never during the boot, where a stall closes the game. */
        if (v >= 0)
            lua_scan();
        if (v != g_lua_value) {
            g_lua_value = v;
            log_line("lua: %s [%s]", v == 1 ? "car" : (v == 0 ? "foot" : "no answer"),
                     lua_last());
        }
        if (v >= 0)
            effects_set_vehicle(v);
        /* Effects only while the player is really playing: not in the main
         * menu, not on a loading screen, not in a pause, not in a cinematic
         * (the player has no control there, so a trigger must not resist).
         * A phone call also counts as a narrative, but the player keeps
         * driving, so a phone call with the pad in use is still playing. */
        DWORD now = GetTickCount();
        DWORD quiet = g_input_at ? now - (DWORD)g_input_at : 0xFFFFFFFF;
        int live = lua_menu() == 0 && lua_loading() == 0 && !lua_paused() &&
                   (lua_cinematic() != 1 || quiet <= INPUT_QUIET_MS);
        static int last_live = -1;
        if (live != last_live) {
            last_live = live;
            log_line("gate: live=%d menu=%d loading=%d paused=%d cine=%d quiet=%lu",
                     live, lua_menu(), lua_loading(), lua_paused(), lua_cinematic(),
                     (unsigned long)quiet);
        }
        effects_set_live(live);
        effects_set_car_moving(lua_car_moving());
        /* The full dump is heavy: it walks every global on the game's window
         * thread and the game closes itself when that thread stalls.  It runs
         * only when F4 asks for it. */
        if (InterlockedExchange(&g_dump_request, 0))
            lua_dump_globals();
        return 0;
    }
    if (g_old_proc)
        return CallWindowProcA(g_old_proc, hwnd, msg, wp, lp);
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static int hook_window(void)
{
    for (int i = 0; i < 50; i++) {
        HWND w = find_game_window();
        if (w) {
            char cls[128] = "";
            char title[128] = "";
            GetClassNameA(w, cls, sizeof(cls));
            GetWindowTextA(w, title, sizeof(title));
            WNDPROC old = (WNDPROC)SetWindowLongPtrA(w, GWLP_WNDPROC, (LONG_PTR)lua_wndproc);
            g_wnd = w;
            g_old_proc = old;
            log_line("lua: window hooked: class=%s title=\"%s\" old=%p", cls, title, (void *)old);
            return old ? 1 : 0;
        }
        Sleep(200);
    }
    log_line("lua: game window not found");
    return 0;
}

static void ask_lua(void)
{
    /* The game closes its first window and opens another one, so look again
     * every time and hook the one that exists now. */
    if (!g_wnd || !IsWindow(g_wnd)) {
        g_wnd = NULL;
        g_old_proc = NULL;
        if (!hook_window())
            return;
    }
    if (PostMessageA(g_wnd, WM_WDL_LUA, 0, 0))
        return;

    log_line("lua: PostMessage failed (%lu), looking for the window again", GetLastError());
    g_wnd = NULL;
    g_old_proc = NULL;
    if (!hook_window())
        return;
    if (PostMessageA(g_wnd, WM_WDL_LUA, 0, 0))
        return;
    log_line("lua: still cannot post (%lu); the game window may be recreated",
             GetLastError());
}

static int key_down(int vk)
{
    return (GetAsyncKeyState(vk) & 0x8000) != 0;
}

static DWORD WINAPI mod_thread(LPVOID unused)
{
    (void)unused;
    /* The ini decides whether there is a log, so read it first. */
    config_load();
    log_open();
    log_line("mod loaded, process %lu", GetCurrentProcessId());

    /* Test switch: a file in %LOCALAPPDATA% turns off the DSX side, so the
     * game can be watched with only the Lua probe running. */
    int no_dsx = flag_file("wdlegion-nodsx");
    if (no_dsx)
        log_line("test: DSX, pad and rumble are off");

    if (!no_dsx) {
        if (!dsx_init(0))
            log_line("DSX init failed");
        else {
            log_line("DSX socket ready");
            g_dsx_ok = dsx_ping();
            log_line("DSX ping: %d", g_dsx_ok);
        }
        pad_start();
    }
    effects_init();
    log_line("lua: probing the game engine");
    /* Test switch: probe the "is the game playing" candidates as well.
     * The file can be created and removed while the game runs: without it the
     * light one-second probe runs, with it the heavy probe and 250 ms work.
     * That keeps normal play cheap and needs no hotkey (F7-F9 are media keys
     * on many keyboards). */
    lua_set_extra(0);
    if (lua_probe())
        hook_window();
    if (!no_dsx && !rumble_hook())
        log_line("rumble: libscepad!scePadSetVibration not found; no fire cadence");

    static int f4_held = 0, f5_held = 0, f6_held = 0;
    static DWORD last_lua_poll = 0;
    while (g_running) {
        if (!no_dsx)
            dsx_touch();

        int f4 = key_down(VK_F4);
        int f5 = key_down(VK_F5);
        int f6 = key_down(VK_F6);
        if (f5 && !f5_held) {
            int ready = lua_probe();
            log_line("F5: lua=%d, asking the game", ready);
            if (ready) {
                g_armed = 1;
                lua_selftest();
                ask_lua();
            }
        }
        if (f6 && !f6_held) {
            scan_dump();
            log_line("F6: candidate list written");
        }
        if (f4 && !f4_held) {
            InterlockedExchange(&g_dump_request, 1);
            log_line("F4: globals dump requested");
        }
        f4_held = f4;
        f5_held = f5;
        f6_held = f6;

        PadState state;
        static DWORD last_scan = 0;
        DWORD now = GetTickCount();
        if (!no_dsx) {
            pad_snapshot(&state);
            static PadState prev_state;
            static int have_prev = 0;
            if (!have_prev || pad_changed(&state, &prev_state))
                g_input_at = (LONG)now;
            have_prev = 1;
            prev_state = state;
            effects_update(&state, now);
        }
        static DWORD last_ping = 0;
        if (!no_dsx && !g_dsx_ok && now - last_ping > 5000) {
            last_ping = now;
            g_dsx_ok = dsx_ping() > 0;
            log_line("DSX ping retry: %d", g_dsx_ok);
        }
        if (!no_dsx && now - last_scan > 3000) {
            last_scan = now;
            pad_scan();
        }
        /* Arm on its own: find the game window, wait past the loading
         * screen, then ask every 500 ms through the game's window thread. */
        static DWORD last_win_check = 0;
        if (now - last_win_check > 1000) {
            last_win_check = now;
            if (!lua_ready())
                lua_probe();
            if ((!g_wnd || !IsWindow(g_wnd)) && lua_ready()) {
                g_wnd = NULL;
                g_old_proc = NULL;
                hook_window();
            }
            if (game_window_ready()) {
                if (!g_ready_at) {
                    g_ready_at = now;
                    log_line("game window is up, arming in %d ms", ARM_DELAY_MS);
                } else if (!g_armed && now - g_ready_at > ARM_DELAY_MS) {
                    g_armed = 1;
                    log_line("lua: armed automatically");
                }
            }
        }
        static DWORD last_lua_poll = 0;
        /* The heavy candidates come and go with the flag file: create it to
         * start probing at 250 ms, remove it to go back to normal. */
        static DWORD last_flag_check = 0;
        if (now - last_flag_check > 250) {
            last_flag_check = now;
            int want_extra = flag_file("wdlegion-probe-extra");
            if (want_extra != lua_extra_on()) {
                lua_set_extra(want_extra);
                last_lua_poll = 0;
            }
        }
        /* Fast only in the game world.  In the login and the menu the engine
         * is busy loading and a fast probe stalls its window. */
        DWORD poll_ms = lua_extra_on() ? 250
                     : (lua_deep() ? 1000 : (lua_player_ok() ? 500 : 5000));
        if (g_armed && lua_ready() && now - last_lua_poll > poll_ms) {
            last_lua_poll = now;
            /* The level load recreates the game window: ask_lua() checks the
             * handle and hooks the new one instead of posting to the dead one. */
            ask_lua();
            /* Entity calls stay off until two answers in a row say the world
             * is up.  The loading flag can drop for a moment while a level is
             * still streaming, and calling the entity inside that window
             * closes the game. */
            static int world_streak = 0;
            world_streak = (lua_loading() == 0 && lua_menu() == 0)
                         ? world_streak + 1 : 0;
            if (world_streak > 3)
                world_streak = 3;
            int deep = world_streak >= 2;
            if (deep != lua_deep()) {
                lua_set_deep(deep);
                last_lua_poll = 0;
            }
        }
        Sleep(20);
    }

    effects_clear();
    pad_stop();
    dsx_shutdown();
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(instance);
        HANDLE thread = CreateThread(NULL, 0, mod_thread, NULL, 0, NULL);
        if (thread)
            CloseHandle(thread);
    }
    return TRUE;
}
