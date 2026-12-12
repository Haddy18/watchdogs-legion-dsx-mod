#ifndef WDL_CONFIG_H
#define WDL_CONFIG_H

/* Settings the user can change, read from wdlegion.ini next to the DLL. */
typedef struct {
    int log;       /* 1 = write the log file */
    int lightbar;  /* 1 = set the lightbar colour */
    int haptics;   /* 1 = rumble on shots, aim, weapon switch and the car */

    int aim_on, aim_mode, aim_start, aim_end, aim_strength;
    int idle_on, idle_start, idle_strength;

    int fire_on, fire_mode, fire_start, fire_end, fire_strength, fire_auto;

    int veh_on;
    int brake_start, brake_strength;
    int throttle_start, throttle_strength;

    int ini_found; /* 0 = no file, the built-in defaults are in use */
} Config;

extern Config g_cfg;

void config_load(void);
const char *config_path(void);

#endif
