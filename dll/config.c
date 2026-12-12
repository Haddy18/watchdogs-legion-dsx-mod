/*
 * Read wdlegion.ini, so the user can change the effects without a rebuild.
 * The file sits next to dinput8.dll.  Bad or missing values fall back to the
 * defaults, so a half-edited file cannot break the mod.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "config.h"

Config g_cfg;
static char g_ini[MAX_PATH];

const char *config_path(void)
{
    return g_ini;
}

static void own_dir(char *out, DWORD size)
{
    HMODULE self = NULL;
    /* The DLL handle from our own address: works with any file name. */
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCSTR)own_dir, &self);
    DWORD len = GetModuleFileNameA(self, out, size);
    if (!len || len >= size) {
        out[0] = 0;
        return;
    }
    char *slash = strrchr(out, '\\');
    if (slash)
        *slash = 0;
}

static int clamp(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

/* DSX trigger modes the ini accepts: 21 feedback, 22 weapon, 23 vibration. */
static int mode_ok(int m)
{
    return m == 21 || m == 22 || m == 23;
}

static int get(const char *section, const char *key, int def)
{
    return (int)GetPrivateProfileIntA(section, key, def, g_ini);
}

static int get_on(const char *section, const char *key, int def)
{
    return get(section, key, def) ? 1 : 0;
}

static int get_mode(const char *section, int def)
{
    int m = get(section, "mode", def);
    return mode_ok(m) ? m : def;
}

void config_load(void)
{
    char dir[MAX_PATH];
    own_dir(dir, sizeof(dir));
    snprintf(g_ini, sizeof(g_ini), "%s\\wdlegion.ini", dir);

    FILE *f = fopen(g_ini, "rb");
    g_cfg.ini_found = f != NULL;
    if (f)
        fclose(f);

    g_cfg.log = get_on("general", "log", 0);
    g_cfg.lightbar = get_on("general", "lightbar", 1);
    g_cfg.haptics = get_on("haptics", "enabled", 1);

    g_cfg.aim_on = get_on("aim", "enabled", 1);
    g_cfg.aim_mode = get_mode("aim", 21);
    g_cfg.aim_start = clamp(get("aim", "start", 0), 0, 9);
    g_cfg.aim_end = clamp(get("aim", "end", 6), 2, 8);
    g_cfg.aim_strength = clamp(get("aim", "strength", 5), 0, 8);

    g_cfg.idle_on = get_on("idle", "enabled", 1);
    g_cfg.idle_start = clamp(get("idle", "start", 0), 0, 9);
    g_cfg.idle_strength = clamp(get("idle", "strength", 4), 0, 8);

    g_cfg.fire_on = get_on("fire", "enabled", 1);
    g_cfg.fire_mode = get_mode("fire", 22);
    g_cfg.fire_start = clamp(get("fire", "start", 3), 0, 9);
    g_cfg.fire_end = clamp(get("fire", "end", 6), 2, 8);
    g_cfg.fire_strength = clamp(get("fire", "strength", 7), 0, 8);
    g_cfg.fire_auto = get_on("fire", "auto", 1);

    g_cfg.veh_on = get_on("vehicle", "enabled", 1);
    g_cfg.brake_start = clamp(get("vehicle", "brake_start", 3), 0, 9);
    g_cfg.brake_strength = clamp(get("vehicle", "brake_strength", 5), 0, 8);
    g_cfg.throttle_start = clamp(get("vehicle", "throttle_start", 5), 0, 9);
    g_cfg.throttle_strength = clamp(get("vehicle", "throttle_strength", 2), 0, 8);
}
