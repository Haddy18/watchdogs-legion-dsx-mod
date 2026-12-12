#ifndef WDL_LUA_H
#define WDL_LUA_H

/* Talk to the game's own Lua engine (Domino).  Replaces the memory scanner. */

int lua_probe(void);        /* find the Lua functions in the game module */
int lua_run(const char *code);
int lua_ready(void);           /* 1 while the engine calls are usable */
int lua_run_ex(const char *code, int *load_rc, int *pcall_rc); /* + error codes */
void lua_selftest(void);    /* log which globals the engine allows, once */
int lua_vehicle(void);      /* 1 = in a car, 0 = on foot, -1 = unknown */
int lua_loading(void);      /* 1 = loading screen, 0 = playing, -1 = unknown */
unsigned int lua_clock(void); /* in-game clock from the last answer, 0 = unknown */
const char *lua_probe_text(void); /* mode=.. pc=.. spawn=.., for the log */
int lua_moving(void);             /* 1 = the player moved, so the game is live */
int lua_car_moving(void);   /* 1 car moving, 0 standing still, -1 unknown */
int lua_player_ok(void);    /* 1 a real player entity exists (world is up) */
int lua_menu(void);         /* 1 main menu / loading, 0 playing, -1 unknown */
int lua_cinematic(void);    /* 1 a narrative scene plays, 0 no, -1 unknown */
int lua_paused(void);       /* 1 the world clock stopped: the pause menu is open */
void lua_scan(void);        /* one-off: list every ammo/weapon global, once */
void lua_dump_globals(void); /* write every global and nested function to a file */
void lua_set_extra(int on);  /* test switch: probe the gameplay candidates */
int  lua_extra_on(void);     /* 1 while the test probe is on */
void lua_set_deep(int on);   /* 1 = the world is up: entity calls are safe */
int  lua_deep(void);         /* 1 while the world is up */
const char *lua_last(void); /* last text the Lua side wrote */

#endif
