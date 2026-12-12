/*
 * Talk to the game's own Lua engine (Domino, Lua 5.1).
 *
 * Same method the public Cheat Engine tables use: find three Lua functions in
 * DuniaDemo_clang_64_*.dll by byte pattern, then load and run a small piece of
 * Lua inside the game.  Nothing is written to the game, no memory scan.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "log.h"
#include "lua.h"

typedef void *(*lua_state_fn)(void);
typedef int (*lua_loadbuf_fn)(void *L, const char *buff, size_t size, const char *name);
typedef int (*lua_pcall_fn)(void *L, int nargs, int nresults, int errfunc);

static lua_state_fn   p_state   = NULL;
static lua_loadbuf_fn p_loadbuf = NULL;
static lua_pcall_fn   p_pcall   = NULL;

static int g_probe_done = 0;   /* do not repeat the "not found" log */
static int g_selftest_done = 0;
static int g_fails = 0;
static char g_last[3072] = "";
static int g_loading = -1;     /* 1 loading screen, 0 playing, -1 unknown */
static DWORD g_clock = 0;      /* in-game clock, 0 = unknown */
static char g_probe[1536] = ""; /* the other game values, for the log */
static int g_extra = 0;         /* test switch: probe the extra candidates */
static int g_deep = 0;          /* 1 = the world is up: entity calls are safe */
static char g_extra_text[1600] = ""; /* their last answer, for the log */
static double g_speed = 0;      /* car speed from the last answer */
static int g_speed_ok = 0;      /* the speed was read */
static int g_car_moving = -1;   /* 1 the car moves, 0 it stands, -1 unknown */
static int g_player_ok = 0;     /* 1 the entity id is real: the world is up */
static int g_menu = -1;         /* 1 main menu / loading, 0 playing, -1 unknown */
static int g_cinematic = -1;    /* 1 a narrative/cinematic plays, 0 no, -1 unknown */
static double g_clock_f = 0;    /* the world clock, full precision */
static double g_clock_prev = 0; /* its value on the probe before */
static int g_paused = 0;        /* 1 the world clock stopped: pause menu open */
static int g_pos_ok = 0;         /* a player position was read */
static double g_pos[3] = {0, 0, 0}; /* last player position */
static DWORD g_moved_at = 0;     /* when the position last changed */

static void lua_path(char *out, size_t size);

static const char *k_modules[] = {
    "DuniaDemo_clang_64_dx12.dll",
    "DuniaDemo_clang_64_dx11.dll",
    "DuniaDemo_clang_64_dx12_plus.dll",
    "DuniaDemo_clang_64_dx11_plus.dll",
    NULL
};

/* Patterns from the public table.  '?' is any byte. */
static const char *k_pat_state = "E8 ? ? ? ? 48 89 C7 48 8B 43 ? 44";
static const char *k_pat_load  = "E8 ? ? ? ? 85 C0 75 ? 8A 84 24 ? ? ? ? 84 C0";
static const char *k_pat_pcall = "E8 ? ? ? ? 31 D2 85 C0 0F 94 C2";

static int parse_pattern(const char *text, unsigned char *pat, unsigned char *mask, int max)
{
    int n = 0;
    const char *p = text;
    while (*p && n < max) {
        while (*p == ' ')
            p++;
        if (!*p)
            break;
        if (*p == '?') {
            pat[n] = 0;
            mask[n] = 0;
            p++;
            if (*p == '?')
                p++;
        } else {
            char hex[3];
            if (!p[1])
                break;
            hex[0] = p[0];
            hex[1] = p[1];
            hex[2] = 0;
            pat[n] = (unsigned char)strtoul(hex, NULL, 16);
            mask[n] = 0xFF;
            p += 2;
        }
        n++;
    }
    return n;
}

static uintptr_t scan_bytes(const unsigned char *data, size_t size,
                            const unsigned char *pat, const unsigned char *mask, int n)
{
    if (!data || size < (size_t)n)
        return 0;
    size_t last = size - (size_t)n;
    for (size_t i = 0; i <= last; i++) {
        if (mask[0] && data[i] != pat[0])
            continue;
        int j = 1;
        for (; j < n; j++) {
            if (mask[j] && data[i + j] != pat[j])
                break;
        }
        if (j == n)
            return (uintptr_t)(data + i);
    }
    return 0;
}

static uintptr_t find_in_module(HMODULE mod, const char *pattern)
{
    unsigned char pat[64];
    unsigned char mask[64];
    int n = parse_pattern(pattern, pat, mask, 64);
    if (n < 4)
        return 0;

    unsigned char *base = (unsigned char *)mod;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return 0;
    IMAGE_NT_HEADERS64 *nt = (IMAGE_NT_HEADERS64 *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return 0;

    IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE))
            continue;
        uintptr_t hit = scan_bytes(base + sec->VirtualAddress, sec->Misc.VirtualSize,
                                   pat, mask, n);
        if (hit)
            return hit;
    }
    return 0;
}

/* A pattern like "E8 ?? ?? ?? ??" is a relative call: follow it. */
static uintptr_t call_target(uintptr_t at)
{
    int32_t disp = 0;
    memcpy(&disp, (void *)(at + 1), sizeof(disp));
    return (uintptr_t)((int64_t)(at + 5) + disp);
}

int lua_probe(void)
{
    if (p_state && p_loadbuf && p_pcall)
        return 1;

    HMODULE mod = NULL;
    for (int i = 0; k_modules[i]; i++) {
        mod = GetModuleHandleA(k_modules[i]);
        if (mod)
            break;
    }
    if (!mod)
        return 0;

    uintptr_t a = find_in_module(mod, k_pat_state);
    uintptr_t b = find_in_module(mod, k_pat_load);
    uintptr_t c = find_in_module(mod, k_pat_pcall);
    if (!a || !b || !c) {
        if (!g_probe_done) {
            g_probe_done = 1;
            log_line("lua: pattern missing (state=%d loadbuffer=%d pcall=%d); "
                     "this build needs new patterns", a ? 1 : 0, b ? 1 : 0, c ? 1 : 0);
        }
        return 0;
    }

    p_state = (lua_state_fn)call_target(a);
    p_loadbuf = (lua_loadbuf_fn)call_target(b);
    p_pcall = (lua_pcall_fn)call_target(c);
    log_line("lua: ready (state=%p loadbuffer=%p pcall=%p)", (void *)p_state,
             (void *)p_loadbuf, (void *)p_pcall);
    return 1;
}

int lua_ready(void)
{
    return p_state && p_loadbuf && p_pcall;
}

/* Test switch: also ask the "is the game playing" candidates and write their
 * answers to the probe.  Off unless %LOCALAPPDATA%\wdlegion-probe-extra
 * exists, so the normal run keeps its short answer. */
void lua_set_extra(int on)
{
    g_extra = on ? 1 : 0;
    if (g_extra)
        log_line("lua: extra probe on");
}

int lua_extra_on(void)
{
    return g_extra;
}

/* 1 = the world is up and the entity calls are safe. */
void lua_set_deep(int on)
{
    if ((on ? 1 : 0) == g_deep)
        return;
    g_deep = on ? 1 : 0;
    log_line("lua: world %s", g_deep ? "up" : "not up");
}

int lua_deep(void)
{
    return g_deep;
}

int lua_run(const char *code)
{
    return lua_run_ex(code, NULL, NULL) ? 1 : 0;
}

/* Run one chunk and report both codes: load != 0 means the chunk did not
 * compile, pcall != 0 means it raised an error.  They are the only things the
 * engine tells us without more of the Lua API, so we log them. */
int lua_run_ex(const char *code, int *load_rc, int *pcall_rc)
{
    if (load_rc)
        *load_rc = -1;
    if (pcall_rc)
        *pcall_rc = -1;
    if (!p_state || !p_loadbuf || !p_pcall)
        return 0;
    void *L = p_state();
    if (!L) {
        if (!g_probe_done) {
            g_probe_done = 1;
            log_line("lua: no state (engine not up yet)");
        }
        return 0;
    }
    int lr = p_loadbuf(L, code, strlen(code), "=wdlegion");
    if (load_rc)
        *load_rc = lr;
    if (lr)
        return 0;
    int pr = p_pcall(L, 0, 0, 0);
    if (pcall_rc)
        *pcall_rc = pr;
    return pr == 0;
}

/* One-off report of what the engine lets us use.  io is there, so the answer
 * can come back in a file. */
void lua_selftest(void)
{
    static const char *tests[] = {
        "return 1",
        "return io",
        "return os.execute",
        "return print",
        "return GetLocalPlayerId",
        "return GetCurrentVehicleEntityId",
        "return IsEntityInVehicle",
    };
    if (g_selftest_done || !p_state || !p_loadbuf || !p_pcall)
        return;
    g_selftest_done = 1;
    for (int i = 0; i < 7; i++) {
        int lr = -1, pr = -1;
        lua_run_ex(tests[i], &lr, &pr);
        log_line("lua: test [%s] load=%d pcall=%d", tests[i], lr, pr);
    }
}

const char *lua_last(void)
{
    return g_last;
}

/* One-off sweep of the engine's global table for anything about ammo, bullets
 * or weapons, plus the return value of the read-only candidates.  The answer
 * comes back in a file, then goes to the log.  It runs once per game start. */
void lua_scan(void)
{
    static int done = 0;
    if (done || !p_state || !p_loadbuf || !p_pcall)
        return;
    done = 1;

    char path[MAX_PATH];
    lua_path(path, sizeof(path));
    char out[MAX_PATH];
    snprintf(out, sizeof(out), "%s", path);
    char *slash = strrchr(out, '/');
    if (!slash) {
        snprintf(out, sizeof(out), "wdlegion-scan.txt");
    } else {
        snprintf(slash + 1, sizeof(out) - (size_t)(slash + 1 - out), "wdlegion-scan.txt");
    }

    /* The pattern words are checked one by one: Lua patterns have no "or". */
    char chunk[4096];
    int wrote = snprintf(chunk, sizeof(chunk),
        "local f=io.open(\"%s\",\"w\") or io.open(\"wdlegion-scan.txt\",\"w\")\n"
        "if not f then return end\n"
        "local w={\"ammo\",\"bullet\",\"clip\",\"magaz\",\"shoot\",\"shot\",\"fire\","
        "\"weapon\",\"gun\",\"reload\",\"projectile\",\"item\",\"invent\","
        "\"munici\",\"trigger\",\"hand\",\"aim\",\"adsight\",\"zoom\","
        "\"target\"}\n"
        "local function m(s)\n"
        " if type(s)~=\"string\" then return false end\n"
        " local t=string.lower(s)\n"
        " for i=1,#w do if string.find(t,w[i],1,true) then return true end end\n"
        " return false\n"
        "end\n"
        "local keys,n={},0\n"
        "for k in pairs(_G) do n=n+1 keys[#keys+1]=k end\n"
        "table.sort(keys,function(a,b) return tostring(a)<tostring(b) end)\n"
        "f:write(\"total=\",n,\"\\n\")\n"
        "for i=1,#keys do local k=keys[i] local v=_G[k]\n"
        " if m(k) then f:write(\"G \",tostring(k),\" \",type(v),\"\\n\") end\n"
        " if type(v)==\"table\" then\n"
        "  for k2,v2 in pairs(v) do\n"
        "   if m(k2) then f:write(\"T \",tostring(k),\".\",tostring(k2),\" \",type(v2),\"\\n\") end\n"
        "  end\n"
        " end\n"
        "end\n"
        "local pl=nil\n"
        "if GetLocalPlayerEntityId then local ok,v=pcall(GetLocalPlayerEntityId)"
        " if ok then pl=v end end\n"
        "local function p(name,...)\n"
        " local fn=_G[name]\n"
        " if type(fn)~=\"function\" then f:write(\"P \",name,\" absent\\n\") return end\n"
        " local ok,a=pcall(fn,...)\n"
        " f:write(\"P \",name,\" ok=\",tostring(ok),\" v=\",tostring(a),\"\\n\")\n"
        "end\n"
        "if pl~=nil then\n"
        " p(\"GetItemCount\",pl)\n"
        " p(\"GetItemCount\",pl,0)\n"
        " p(\"GetProjectileItemId\",pl)\n"
        " p(\"GetAmmoCount\",pl)\n"
        " p(\"GetPlayerAmmo\",pl)\n"
        " p(\"GetWeaponAmmo\",pl)\n"
        " p(\"GetCurrentWeaponId\",pl)\n"
        " p(\"IsWeaponInHands\",pl)\n"
        " p(\"AgentDrawWeaponType\",pl)\n"
        " p(\"AgentDrawWeaponShootingType\",pl)\n"
        /* Aiming: the names below are guesses, checked with no argument and
         * with the player id.  The log says which ones exist. */
        " p(\"IsAiming\",pl)\n"
        " p(\"IsPlayerAiming\",pl)\n"
        " p(\"AgentIsAiming\",pl)\n"
        " p(\"IsAimingWeapon\",pl)\n"
        " p(\"IsWeaponAiming\",pl)\n"
        " p(\"IsAimingDownSight\",pl)\n"
        " p(\"IsPlayerAimingDownSight\",pl)\n"
        " p(\"IsTargeting\",pl)\n"
        " p(\"IsPlayerTargeting\",pl)\n"
        " p(\"GetAimState\",pl)\n"
        " p(\"GetPlayerAimState\",pl)\n"
        " p(\"IsForceAiming\",pl)\n"
        " p(\"IsWeaponDrawn\",pl)\n"
        " p(\"IsPlayerAimAssist\",pl)\n"
        "else f:write(\"P no player id\\n\") end\n"
        "f:close()\n",
        out);
    if (wrote < 0 || (size_t)wrote >= sizeof(chunk)) {
        log_line("lua scan: chunk too long (%d bytes), not run", wrote);
        return;
    }

    remove(out);
    int lr = -1, pr = -1;
    lua_run_ex(chunk, &lr, &pr);
    log_line("lua scan: load=%d pcall=%d file=%s", lr, pr, out);

    FILE *f = fopen(out, "rb");
    if (!f)
        f = fopen("wdlegion-scan.txt", "rb");
    if (!f) {
        log_line("lua scan: no file");
        return;
    }
    char line[256];
    int lines = 0;
    while (lines < 400 && fgets(line, sizeof(line), f)) {
        size_t n = strlen(line);
        while (n && (line[n - 1] == 10 || line[n - 1] == 13))
            line[--n] = 0;
        log_line("scan: %s", line);
        lines++;
    }
    fclose(f);
    log_line("lua scan: %d lines", lines);
}

static void lua_path(char *out, size_t size)
{
    const char *base = getenv("LOCALAPPDATA");
    char sep = (char)92;
    snprintf(out, size, "%s%cwdlegion-lua.txt", base ? base : ".", sep);
    for (char *p = out; *p; p++) {
        if (*p == sep)
            *p = '/';
    }
}

static int lua_read_answer(char *path, char *alt, int *lr, int *pr)
{
    /* The game may refuse the absolute path, so also try a name without a
     * folder: the game and the mod share the same working directory. */
    FILE *f = fopen(path, "rb");
    if (!f)
        f = fopen(alt, "rb");
    if (!f) {
        snprintf(g_last, sizeof(g_last), "no file (load=%d pcall=%d)", *lr, *pr);
        return 0;
    }
    size_t got = fread(g_last, 1, sizeof(g_last) - 1, f);
    fclose(f);
    g_last[got] = 0;
    return 1;
}

/* Dump every global, and every function inside a global table, to
 * wdlegion-globals.txt.  The game has over a thousand globals: the file is
 * the best way to find a function that says "the game is playing" (pause,
 * menu, HUD, player alive...).  Must run on the game's own thread. */
void lua_dump_globals(void)
{
    if (!p_state || !p_loadbuf || !p_pcall)
        return;

    char path[MAX_PATH];
    lua_path(path, sizeof(path));
    char out[MAX_PATH];
    snprintf(out, sizeof(out), "%s", path);
    char *slash = strrchr(out, '/');
    if (!slash)
        snprintf(out, sizeof(out), "wdlegion-globals.txt");
    else
        snprintf(slash + 1, sizeof(out) - (size_t)(slash + 1 - out), "wdlegion-globals.txt");

    char chunk[4096];
    int wrote = snprintf(chunk, sizeof(chunk),
        "local f=io.open(\"%s\",\"w\") or io.open(\"wdlegion-globals.txt\",\"w\")\n"
        "if not f then return end\n"
        "local n=0\n"
        "local keys={}\n"
        "for k in pairs(_G) do keys[#keys+1]=k end\n"
        "table.sort(keys,function(a,b) return tostring(a)<tostring(b) end)\n"
        "for i=1,#keys do\n"
        " local k=keys[i] local v=_G[k] local tv=type(v)\n"
        " f:write(\"G \",tostring(k),\" \",tv,\"\\n\") n=n+1\n"
        " if tv==\"table\" then\n"
        "  local sub={}\n"
        "  for k2 in pairs(v) do sub[#sub+1]=k2 end\n"
        "  table.sort(sub,function(a,b) return tostring(a)<tostring(b) end)\n"
        "  for j=1,#sub do\n"
        "   local k2=sub[j] local v2=v[k2] local t2=type(v2)\n"
        "   if t2~=\"table\" and t2~=\"nil\" then\n"
        "    f:write(\"T \",tostring(k),\".\",tostring(k2),\" \",t2,\"\\n\") n=n+1\n"
        "   end\n"
        "  end\n"
        " end\n"
        "end\n"
        "f:write(\"total=\",n,\"\\n\")\n"
        "f:close()\n",
        out);
    if (wrote < 0 || (size_t)wrote >= sizeof(chunk)) {
        log_line("lua dump: chunk too long (%d bytes), not run", wrote);
        return;
    }

    int lr = -1, pr = -1;
    lua_run_ex(chunk, &lr, &pr);

    FILE *f = fopen(out, "rb");
    if (!f)
        f = fopen("wdlegion-globals.txt", "rb");
    if (!f) {
        log_line("lua dump: load=%d pcall=%d, no file (%s)", lr, pr, out);
        return;
    }
    /* Everything goes to the log, unfiltered, so nothing is lost. */
    char line[256];
    int total = 0, lines = 0;
    while (fgets(line, sizeof(line), f)) {
        size_t n = strlen(line);
        while (n && (line[n - 1] == 10 || line[n - 1] == 13))
            line[--n] = 0;
        if (!strncmp(line, "total=", 6)) {
            total = atoi(line + 6);
            continue;
        }
        log_line("dump: %s", line);
        lines++;
    }
    fclose(f);
    log_line("lua dump: %d entries in the file, %d lines in the log, file=%s",
             total, lines, out);
}

/* Read "key=word" out of the answer. */
static int field_text(const char *text, const char *key, char *out, size_t size)
{
    const char *at = strstr(text, key);
    if (!at)
        return 0;
    at += strlen(key);
    size_t n = 0;
    while (*at && *at != ' ' && *at != '\n' && *at != '\r' && n + 1 < size)
        out[n++] = *at++;
    out[n] = 0;
    return n > 0;
}

const char *lua_probe_text(void)
{
    return g_probe;
}

/* 1 = the player moved in the last 1.5 s, so the game is live. */
int lua_moving(void)
{
    return g_pos_ok && g_moved_at && GetTickCount() - g_moved_at < 1500;
}

/* 1 = the game reports a real player entity, so the world is up. */
int lua_player_ok(void)
{
    return g_player_ok;
}

/* 1 = the car moves, 0 = it stands still, -1 = no answer. */
int lua_car_moving(void)
{
    return g_car_moving;
}

/* 1 = the world clock stopped, so the game is paused (the pause menu freezes
 * it).  Loading and the main menu also stop it, but those two are already
 * told apart by lua_loading() and lua_menu(). */
int lua_paused(void)
{
    return g_paused;
}

/* 1 = main menu or loading, 0 = in the game world, -1 = no answer. */
int lua_menu(void)
{
    return g_menu;
}

/* 1 = a narrative scene (cinematic) plays.  The player has no control there,
 * so no trigger may resist. */
int lua_cinematic(void)
{
    return g_cinematic;
}

/* Read "key=123" out of the answer. */
static int field_long(const char *text, const char *key, long *out)
{
    const char *at = strstr(text, key);
    if (!at)
        return 0;
    at += strlen(key);
    char *end = NULL;
    long v = strtol(at, &end, 10);
    if (end == at)
        return 0;
    *out = v;
    return 1;
}

int lua_loading(void)
{
    return g_loading;
}

unsigned int lua_clock(void)
{
    return (unsigned int)g_clock;
}

int lua_vehicle(void)
{
    char path[MAX_PATH];
    char alt[MAX_PATH];
    lua_path(path, sizeof(path));
    snprintf(alt, sizeof(alt), "wdlegion-lua.txt");

    char chunk[16384];
    int wrote = snprintf(chunk, sizeof(chunk),
        /* Any error must stay inside Lua: an error that reaches the C caller
         * leaves the object on the engine's stack. */
        "local extra_on=%d\n"
        "local deep=%d\n"
        "local s\n"
        "local ok,err=pcall(function()\n"
        "local function OK(e)\n"
        " if e==nil then return false end\n"
        " local t=tostring(e)\n"
        " return t~=\"nil\" and t~=\"0\" and t~=\"18446744073709551615\" and t~=\"-1\"\n"
        "end\n"
        /* The loading flag comes first: while a level loads the player entity
         * is gone, and calling the engine with it closes the game. */
        "local ld=\"?\"\n"
        "if IsLoadingScreenDisplayed then local ok,v=pcall(IsLoadingScreenDisplayed)"
        " if ok then ld=tostring(v) end end\n"
        "local busy=(ld==\"1\" or ld==\"true\")\n"
        /* The engine prints numbers with decimals ("1.000000"): compare as a
         * number or the loading screen is never recognised. */
        "local ln=tonumber(ld)\n"
        "if ln and ln~=0 then busy=true end\n"
        /* The player: GetLocalPlayerId gives a player id, the entity comes from
         * GetEntityIdFromPlayerIndex.  The entity is read only once the world
         * is up: a valid entity while a level still loads closes the game. */
        "local plid,ent,pawn=nil,nil,nil\n"
        "if deep==1 then\n"
        " if GetLocalPlayerId then local ok,v=pcall(GetLocalPlayerId)"
        " if ok then plid=v end end\n"
        "if not busy and OK(plid) and GetEntityIdFromPlayerIndex then\n"
        " local ok,v=pcall(GetEntityIdFromPlayerIndex,plid) if ok then ent=v end\n"
        "end\n"
        "if not busy and not OK(ent) and GetLocalPlayerEntityId then\n"
        " local ok,v=pcall(GetLocalPlayerEntityId) if ok then ent=v end\n"
        "end\n"
        "if not busy and OK(plid) and GetPawnIdFromPlayerId then\n"
        " local ok,v=pcall(GetPawnIdFromPlayerId,plid)\n"
        " if ok and OK(v) then pawn=v end\n"
        "end\n"
        "if not busy and not OK(ent) and OK(pawn) then ent=pawn end\n"
        "end\n"
        /* The car: only its speed and the parked flag are needed. */
        "local e=nil\n"
        "if not busy and OK(ent) and GetCurrentVehicleEntityId then\n"
        " local ok,v=pcall(GetCurrentVehicleEntityId,ent) if ok then e=v end\n"
        "end\n"
        "local n=\"0\"\n"
        "if OK(e) then n=\"1\" end\n"
        "local spd=\"?\"\n"
        "if not busy and OK(e) and GetVehicleSpeed then\n"
        " local ok,v=pcall(GetVehicleSpeed,e) if ok then spd=tostring(v) end\n"
        "end\n"
        /* Pause menu: the game mode does not change there, so this is the only
         * candidate left.  The position says whether the player walks. */
        "local ep=\"?\"\n"
        "if not busy and OK(ent) and IsMoveableEntityPaused then\n"
        " local ok,v=pcall(IsMoveableEntityPaused,ent) if ok then ep=tostring(v) end\n"
        "end\n"
        /* Two more candidates for the pause menu, and a check for the car. */
        "local pc,sp=\"?\",\"?\"\n"
        "if IsActiveInputPC then local ok,v=pcall(IsActiveInputPC) if ok then pc=tostring(v) end end\n"
        "if IsWorldSpawningEnabled then local ok,v=pcall(IsWorldSpawningEnabled)"
        " if ok then sp=tostring(v) end end\n"
        "local px,py,pz=\"?\",\"?\",\"?\"\n"
        "local pv=\"?\"\n"
        "if not busy and OK(ent) and GetEntityPosition then\n"
        " local ok,x,y,z=pcall(GetEntityPosition,ent)\n"
        " if ok then\n"
        "  if type(x)==\"table\" then x,y,z=x[1],x[2],x[3] end\n"
        "  if type(x)==\"number\" then px,py,pz=x,y,z pv=\"num\"\n"
        "  elseif type(x)==\"userdata\" then\n"
        "   pv=\"ud\"\n"
        "   local function gv(k)\n"
        "    local o,v=pcall(function() return x[k] end)\n"
        "    if o then return v end\n"
        "   end\n"
        "   local a,b,c=gv(\"x\"),gv(\"y\"),gv(\"z\")\n"
        "   if type(a)==\"number\" then px,py,pz=a,b,c pv=\"xyz\"\n"
        "   else\n"
        "    a,b,c=gv(1),gv(2),gv(3)\n"
        "    if type(a)==\"number\" then px,py,pz=a,b,c pv=\"123\" end\n"
        "   end\n"
        /* The userdata may hide its fields behind methods: ask for any.
         * A vector usually has only "x", "y" and "z", so these probes are
         * cheap and pcall keeps a wrong name harmless. */
        "   if pv==\"ud\" then\n"
        "    local names={\"X\",\"Y\",\"Z\",\"posx\",\"posy\",\"posz\"}\n"
        "    local vals={}\n"
        "    for i=1,#names do vals[i]=gv(names[i]) end\n"
        "    if type(vals[1])==\"number\" then px,py,pz=vals[1],vals[2],vals[3]"
        " pv=\"XYZ\" end\n"
        "   end\n"
        "  else pv=type(x) end\n"
        " end\n"
        "end\n"
        /* The world clock and the game mode say when the game is not playing. */
        /* Whether the weapon is out.  The game has no "is aiming" call, so this
         * is the closest hint: the aim effect is still driven by L2. */
        "local wd,wt=\"?\",\"?\"\n"
        "if not busy and OK(ent) and IsDrawingWeapon then\n"
        " local ok,v=pcall(IsDrawingWeapon,ent) if ok then wd=tostring(v) end\n"
        "end\n"
        "if not busy and OK(ent) and AgentDrawWeaponType then\n"
        " local ok,v=pcall(AgentDrawWeaponType,ent) if ok then wt=tostring(v) end\n"
        "end\n"
        "local gt=\"?\"\n"
        "if GetGameTime then local ok,v=pcall(GetGameTime) if ok then gt=tostring(v) end end\n"
        "local md=\"?\"\n"
        "if GetCurrentGameModeName then local ok,v=pcall(GetCurrentGameModeName)"
        " if ok then md=tostring(v) end end\n"
        /* Cinematics: the queue flag is 1 while a narrative scene plays (seen
         * during the intro scene, 0 in the menu and while walking).  It is a
         * plain read, so it runs on every probe. */
        "local cn=\"?\"\n"
        "if IsNarrativePlayingInTheQueue then local ok,v=pcall(IsNarrativePlayingInTheQueue)"
        " if ok then cn=tostring(v) end end\n"
        /* Test switch: every candidate that could say "the game is playing".
         * They are read-only and wrapped, so a wrong signature only writes
         * "err" and the game keeps running. */
        "local npl=-1\n"
        "if GetNumberOfPlayers then local ok,v=pcall(GetNumberOfPlayers)\n"
        " if ok then npl=tonumber(v) or -1 end end\n"
        "local ex=\"\"\n"
        /* Only in gameplay: opening a menu while a heavy probe runs hung the
         * game window once, so the candidate reads wait for the game. */
        "if extra_on==1 and not busy and npl==1 then\n"
        " local t={}\n"
        " local function add(k,v) t[#t+1]=k..\"=\"..tostring(v) end\n"
        " local function Q0(k)\n"
        "  local fn=_G[k]\n"
        "  if type(fn)~=\"function\" then add(k,\"absent\") return end\n"
        "  local ok,v=pcall(fn) if ok then add(k,v) else add(k,\"err\") end\n"
        " end\n"
        " local function QE(k)\n"
        "  if type(_G[k])~=\"function\" then add(k,\"absent\") return end\n"
        "  if not OK(ent) then add(k,\"noent\") return end\n"
        "  local ok,v=pcall(_G[k],ent) if ok then add(k,v) else add(k,\"err\") end\n"
        " end\n"
        " Q0(\"IsInitialSpawnDone\") Q0(\"IsConversationInteractionAllowed\")\n"
        " Q0(\"IsNarrativePlayingInTheQueue\") Q0(\"GetNumberOfPlayers\")\n"
        " Q0(\"GetDownloadGameplayRemainingTime\") Q0(\"GetLocalCameraId\")\n"
        " Q0(\"HasSecurityCameraDetectedPlayer\") Q0(\"GetNetworkSurfingState\")\n"
        " QE(\"IsEntityInVehicle\") QE(\"IsAlive\") QE(\"IsDead\")\n"
        " QE(\"IsEntityValid\") QE(\"IsEntityLoaded\") QE(\"IsEntityUsable\")\n"
        " QE(\"PlayerIsDoingAction\") QE(\"IsMoveableEntityBlocked\") QE(\"CanRevive\")\n"
        " QE(\"IsWounded\") QE(\"IsEntityBeingProfiled\") QE(\"GetAIState\")\n"
        " QE(\"GetMoveableEntityMovementDirection\") QE(\"GetLocationState_v2\")\n"
        " QE(\"IsPlayerPawnLocal\") QE(\"GetEntityAngle\")\n"
        /* A fall moves the body down but the game gives no velocity and
         * GetEntityPosition answers nil.  Ask the bone calls for numbers: a
         * bone height that drops fast is the fall. */
        " if type(_G[\"GetEntityBonePosition\"])==\"function\" and OK(ent) then\n"
        "  local bn={\"root\",\"Root\",\"pelvis\",\"Pelvis\",\"spine\"}\n"
        "  for i=1,#bn do\n"
        "   local ok,a,b,c=pcall(_G[\"GetEntityBonePosition\"],ent,bn[i])\n"
        "   add(\"b_\"..bn[i], ok and (type(a)..\":\"..tostring(a)..\"/\"..tostring(b)"
        "..\"/\"..tostring(c)) or \"err\")\n"
        "  end\n"
        " end\n"
        " if type(_G[\"PlayerIsDoingAction\"])==\"function\" and type(plid)==\"number\""
        " and plid==0 then\n"
        "  local ok,v=pcall(_G[\"PlayerIsDoingAction\"],plid)\n"
        "  if ok then add(\"doingPl\",v) else add(\"doingPl\",\"err\") end\n"
        " end\n"
        " add(\"pawn\",tostring(pawn))\n"
        /* The globals "PlayerEntity" may be a script object with methods
         * (position, velocity...).  Show its type and the names it offers:
         * that would give a real fall test instead of guessing. */
        " local pe=_G[\"PlayerEntity\"]\n"
        " add(\"PE\",type(pe)..\":\"..tostring(pe))\n"
        " if pe~=nil then\n"
        "  local mt=getmetatable(pe)\n"
        "  add(\"PEmt\",type(mt))\n"
        "  local mi=(type(mt)==\"table\") and mt.__index or nil\n"
        "  add(\"PEidx\",type(mi))\n"
        "  local src=(type(mi)==\"table\") and mi or nil\n"
        "  if not src and type(pe)==\"table\" then src=pe end\n"
        "  if src then\n"
        "   local ks={}\n"
        "   for k,v in pairs(src) do\n"
        "    if type(k)==\"string\" and #ks<25 then ks[#ks+1]=k end\n"
        "   end\n"
        "   table.sort(ks)\n"
        "   add(\"PEkeys\",table.concat(ks,\",\"))\n"
        "  end\n"
        " end\n"
        /* Position: the old probe only kept plain numbers, so a vector object
         * looked like "?".  Show the raw types now. */
        " if type(_G[\"GetEntityPosition\"])==\"function\" and OK(ent) then\n"
        "  local ok,a,b,c=pcall(_G[\"GetEntityPosition\"],ent)\n"
        "  local function tv(v)\n"
        "   if v==nil then return \"nil\" end\n"
        "   return type(v)..\":\"..tostring(v)\n"
        "  end\n"
        "  if ok then add(\"posraw\",tv(a)..\"/\"..tv(b)..\"/\"..tv(c))"
        " else add(\"posraw\",\"err\") end\n"
        " end\n"

        " if type(_G[\"IsPlasmaPhoneCommunication\"])==\"function\" then\n"
        "  if type(plid)==\"number\" and plid==0 then\n"
        "   local ok,v=pcall(_G[\"IsPlasmaPhoneCommunication\"],plid)\n"
        "   if ok then add(\"plasmaPl\",v) else add(\"plasmaPl\",\"err\") end\n"
        "  end\n"
        "  local ok2,v2=pcall(_G[\"IsPlasmaPhoneCommunication\"],ent)\n"
        "  if ok2 then add(\"plasmaEnt\",v2) else add(\"plasmaEnt\",\"err\") end\n"
        " end\n"
        " if type(_G[\"IsPlayerLocal\"])==\"function\" and type(plid)==\"number\""
        " and plid==0 then\n"
        "  local ok,v=pcall(_G[\"IsPlayerLocal\"],plid)\n"
        "  if ok then add(\"IsPlayerLocal\",v) else add(\"IsPlayerLocal\",\"err\") end\n"
        " end\n"
        " if type(_G[\"GetSequenceManager\"])==\"function\" and OK(ent) then\n"
        "  local ok,sm=pcall(_G[\"GetSequenceManager\"])\n"
        "  if ok and sm then\n"
        "   add(\"seq\",type(sm))\n"
        "   local ok2,ip=pcall(function() return sm.IsPaused end)\n"
        "   if ok2 and type(ip)==\"function\" then\n"
        "    local ok3,v3=pcall(ip,sm)\n"
        "    if ok3 then add(\"seqPaused\",v3) else add(\"seqPaused\",\"err\") end\n"
        "   end\n"
        "   local ok4,sy=pcall(function() return sm.DominoGetSequenceSyncPointName() end)\n"
        "   if ok4 then add(\"sync\",sy) else add(\"sync\",\"err\") end\n"
        "   local ok5,nm=pcall(function() return sm.GetSequenceDominoName() end)\n"
        "   if ok5 then add(\"seqname\",nm) else add(\"seqname\",\"err\") end\n"
        "  else add(\"seq\",ok and \"nil\" or \"err\") end\n"
        " end\n"
        " ex=\" extra=\"..table.concat(t,\" \")\n"
        "end\n"
        "s=\"vehicle=\"..n..\" ent=\"..tostring(ent)..\" plid=\"..tostring(plid)"
        "..\" spd=\"..spd\n"
        "..\" loading=\"..ld..\" clock=\"..gt..\" mode=\"..md..\" entpaused=\"..ep"
        "..\" pc=\"..pc..\" spawn=\"..sp"
        "..\" weapon=\"..wd..\" wtype=\"..wt"
        "..\" pos=\"..tostring(px)..\",\"..tostring(py)..\",\"..tostring(pz)"
        "..\" cine=\"..cn..\" posv=\"..tostring(pv)..ex\n"
        "end)\n"
        "if not ok then s=\"err=\"..tostring(err) end\n"
        "local f=nil\n"
        "if io and io.open then f=io.open(\"%s\",\"w\") end\n"
        "if not f and io and io.open then f=io.open(\"%s\",\"w\") end\n"
        "if f then f:write(s) f:close() end\n",
        g_extra, g_deep, path, alt);

    if (wrote < 0 || (size_t)wrote >= sizeof(chunk)) {
        log_line("lua: chunk too long (%d bytes), not run", wrote);
        return -1;
    }

    remove(path);
    remove(alt);
    int lr = -1, pr = -1;
    lua_run_ex(chunk, &lr, &pr);

    if (!lua_read_answer(path, alt, &lr, &pr)) {
        if (++g_fails >= 3) {
            log_line("lua: no answer from the engine, polling stopped");
            p_state = NULL;
            p_loadbuf = NULL;
            p_pcall = NULL;
        }
        return -1;
    }
    g_fails = 0;

    /* A real player means the game world is up.  Until then the probe runs
     * slowly: asking the engine during the login stalls its window and the
     * game closes itself. */
    const char *me = strstr(g_last, "ent=");
    if (me) {
        me += 4;
        g_player_ok = strncmp(me, "18446744073709551615", 20) != 0 && strncmp(me, "nil", 3) != 0 &&
                      strncmp(me, "0 ", 2) != 0 && strncmp(me, "-1 ", 3) != 0;
    } else {
        g_player_ok = 0;
    }

    long value = 0;
    g_loading = field_long(g_last, "loading=", &value) ? (value ? 1 : 0) : -1;
    g_clock = field_long(g_last, "clock=", &value) ? (DWORD)value : 0;

    /* Car speed decides the brake.  Measured in a taxi: 0.008 stopped (noise
     * up to 0.015), 50.5 accelerating, 36.4 coasting, 10.8 braking.  The other
     * two calls are no use here and were removed: GetIsVehicleParked always
     * answers 0, and IsMoveableEntityMoving answers 0 even at 50 km/h, which
     * kept the brake wall switched off. */
    const char *sp = strstr(g_last, "spd=");
    if (sp && sscanf(sp + 4, "%lf", &g_speed) == 1) {
        g_speed_ok = 1;
        g_car_moving = g_speed > 0.5 || g_speed < -0.5;
    } else {
        g_speed_ok = 0;
        g_car_moving = -1;
    }

    /* Pause: the world clock stops.  Compare it with the value on the probe
     * before, full precision, or a slow second would look like a pause. */
    const char *ck = strstr(g_last, "clock=");
    double clock_now = 0;
    if (ck && sscanf(ck + 6, "%lf", &clock_now) == 1) {
        g_paused = (g_clock_prev != 0 && clock_now == g_clock_prev);
        g_clock_prev = clock_now;
        g_clock_f = clock_now;
    } else {
        g_paused = 0;
    }

    long cine = 0;
    g_cinematic = field_long(g_last, "cine=", &cine) ? (cine ? 1 : 0) : -1;

    /* Main menu or loading: no effects at all. */
    if (strstr(g_last, "mode=DriverMainMenu"))
        g_menu = 1;
    else if (strstr(g_last, "mode="))
        g_menu = 0;
    else
        g_menu = -1;

    /* The test candidates, kept as they came: one key=value list. */
    const char *exs = strstr(g_last, " extra=");
    if (exs) {
        exs += 7;
        size_t exn = strcspn(exs, "\r\n");
        if (exn >= sizeof(g_extra_text))
            exn = sizeof(g_extra_text) - 1;
        memcpy(g_extra_text, exs, exn);
        g_extra_text[exn] = 0;
    } else {
        g_extra_text[0] = 0;
    }

    char mode[32] = "?", pc[32] = "?", spawn[32] = "?", spawn0[32] = "?",
         paused[32] = "?", moving[32] = "?", blocked[32] = "?", loc[32] = "?",
         dead[32] = "?", alive[32] = "?", wtype[32] = "?", wshoot[32] = "?";
    field_text(g_last, "mode=", mode, sizeof(mode));
    field_text(g_last, "pc=", pc, sizeof(pc));
    field_text(g_last, "spawn=", spawn, sizeof(spawn));
    field_text(g_last, "spawn0=", spawn0, sizeof(spawn0));
    field_text(g_last, "entpaused=", paused, sizeof(paused));
    field_text(g_last, "moving=", moving, sizeof(moving));
    field_text(g_last, "blocked=", blocked, sizeof(blocked));
    field_text(g_last, "loc=", loc, sizeof(loc));
    field_text(g_last, "dead=", dead, sizeof(dead));
    field_text(g_last, "alive=", alive, sizeof(alive));
    field_text(g_last, "wtype=", wtype, sizeof(wtype));
    field_text(g_last, "wshoot=", wshoot, sizeof(wshoot));
    char spd[32] = "?", parked[32] = "?", vmove[32] = "?";
    field_text(g_last, "spd=", spd, sizeof(spd));
    field_text(g_last, "pk=", parked, sizeof(parked));
    field_text(g_last, "vmove=", vmove, sizeof(vmove));
    snprintf(g_probe, sizeof(g_probe),
             "loading=%d clock=%lu mode=%s spd=%s pk=%s vmove=%s entpaused=%s "
             "cine=%d moving=%s loc=%s alive=%s wtype=%s wshoot=%s "
             "pos=%.1f,%.1f,%.1f %s",
             g_loading, (unsigned long)g_clock, mode, spd, parked, vmove, paused,
             g_cinematic, moving, loc, alive, wtype, wshoot,
             g_pos[0], g_pos[1], g_pos[2], g_extra_text);

    /* Walking or driving: the position changes.  5 cm is enough to count. */
    const char *at = strstr(g_last, "pos=");
    double x = 0, y = 0, z = 0;
    if (at && sscanf(at + 4, "%lf,%lf,%lf", &x, &y, &z) == 3) {
        if (g_pos_ok) {
            double dx = x - g_pos[0], dy = y - g_pos[1], dz = z - g_pos[2];
            if (dx * dx + dy * dy + dz * dz > 0.0025)
                g_moved_at = GetTickCount();
        }
        g_pos_ok = 1;
        g_pos[0] = x;
        g_pos[1] = y;
        g_pos[2] = z;
    }

    if (strstr(g_last, "vehicle=1"))
        return 1;
    if (strstr(g_last, "vehicle=0"))
        return 0;
    return -1;
}
