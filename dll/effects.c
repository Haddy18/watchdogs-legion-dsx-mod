/*
 * Turn controller input into adaptive trigger effects and haptics.
 * The numbers live in wdlegion.ini; the built-in defaults are here.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "config.h"
#include "dsx.h"
#include "effects.h"
#include "log.h"
#include "shot.h"

/* --- adaptive triggers -------------------------------------------------- */

/* Ranges DSX accepts (values outside are dropped):
 *   FEEDBACK  (21) start 0-9, strength 0-8
 *   WEAPON    (22) start 2-7, end 2-8, strength 0-8
 *   VIBRATION (23) start 0-9, amplitude 0-8, frequency Hz
 *   SLOPE     (24) start 0-8, end start+1..9, start strength, end strength 1-8
 *   MULTI     (25) ten strengths 0-8, zone 0 first
 */
/* The numbers for each effect.  effects_init() fills them from wdlegion.ini,
 * so a user can change them without a rebuild. */
static int k_left_idle[3];      /* light wall on the whole travel */
/* Aim: the same idea as the brake, but over the whole travel.  Mode 21
 * (feedback) from zone 0 puts a steady resistance on every millimetre, and the
 * strength never changes while the trigger is held, so the trigger is not
 * re-armed and cannot flicker. */
static int k_left_aim[3];
static int k_left_vehicle[3];   /* brake */
static int k_right_vehicle[3];  /* throttle */
static int k_right_idle[3] = {2, 6, 6};  /* click at 20-60% */
static int k_right_aim[3] = {2, 5, 6};   /* shorter, firmer click */
static int k_right_fire[3];     /* pistol: wall at 30-60%, firm clack */
/* Mode and value count come from the ini; feedback uses two values. */
static int g_aim_mode = 21, g_aim_n = 2;
static int g_fire_mode = 22, g_fire_n = 3;
/* Automatic weapons use mode 23 (a wall that buzzes while R2 is down).  The
 * game's own rumble gives the time between two shots, and the frequency
 * follows it; 10 Hz is the fallback when the cadence is not known yet. */
static const int k_right_fire_zone = 1;
static const int k_right_fire_amplitude = 5;
#define FIRE_HZ_DEFAULT 30
#define FIRE_HZ_MIN 30   /* a 30 Hz buzz is the documented starting point */
#define FIRE_HZ_MAX 120

/* No effect on this trigger: ask DSX to take it back. */
#define TRIGGER_L_OFF dsx_trigger(DSX_SIDE_LEFT, DSX_TRIGGER_OFF, NULL, 0)
#define TRIGGER_R_OFF dsx_trigger(DSX_SIDE_RIGHT, DSX_TRIGGER_OFF, NULL, 0)

/* DSX wants a different list of values per mode:
 *   feedback  (21): start, strength
 *   weapon    (22): start, end, strength
 *   vibration (23): start, strength, Hz
 * Returns how many values the list holds. */
static int fill_values(int mode, int start, int end, int strength, int hz, int *v)
{
    switch (mode) {
    case DSX_TRIGGER_WEAPON:
        v[0] = start;
        v[1] = end;
        v[2] = strength;
        return 3;
    case DSX_TRIGGER_VIBRATION:
        v[0] = start;
        v[1] = strength;
        v[2] = hz;
        return 3;
    default:
        v[0] = start;
        v[1] = strength;
        return 2;
    }
}

/* --- haptics ------------------------------------------------------------ */

/* Every haptic goes through this switch, so "haptics = 0" in the ini stops
 * all of them. */
#define HAPTICS(...) (g_cfg.haptics ? dsx_haptics(__VA_ARGS__) : (void)0)
#define HAPTIC_SHOT HAPTICS(DSX_WHITE_NOISE, 120, 120, 60)
#define HAPTIC_WEAPON_SWITCH HAPTICS(DSX_SINE, 180, 45, 30)
#define HAPTIC_AIM_IN HAPTICS(DSX_SINE, 220, 30, 25)
#define HAPTIC_AIM_OUT HAPTICS(DSX_SINE, 140, 18, 20)
#define HAPTIC_VEHICLE_ON HAPTICS(DSX_SINE, 90, 60, 120)
#define HAPTIC_VEHICLE_OFF HAPTICS(DSX_SINE, 60, 40, 100)

/* --- state -------------------------------------------------------------- */

#define THRESHOLD 30
/* Aim is a latch, not a threshold.  A value that sits on the line turned the
 * effect on and off many times a second: the resistance moves the analog
 * reading, so removing the effect changed the reading again.
 *   - it starts on a clear press (AIM_ENTER),
 *   - it stays for at least AIM_MIN_MS,
 *   - it ends only after the trigger is nearly let go (AIM_RELEASE) for a
 *     moment (AIM_RELEASE_MS).  The effect cannot pull it that low, so the
 *     press itself cannot end the aim. */
#define AIM_ENTER 40
#define AIM_RELEASE 12
#define AIM_RELEASE_MS 90
#define AIM_MIN_MS 350
#define ACTIVE 6
#define HOLD_MS 350
#define RESEND_MS 200   /* the game clears the triggers, so repeat them */
#define AUTO_REPEAT_MS 90
#define ALWAYS_ON 0
/* The throttle wall only exists at the start of the press: that is where the
 * engine pushes back.  After this time the pedal runs free. */
#define THROTTLE_START_MS 1200

static int  g_vehicle = 0;
static int  g_live = 0;        /* playing, not in a menu or loading */
static int  g_car_moving = -1; /* 1 the car moves, 0 it stands still */
static DWORD g_throttle_since = 0;
static int  g_aiming = 0;
static int  g_firing = 0;
static int  g_idle = 1;
static DWORD g_last_shot = 0;
static DWORD g_right_until = 0;
static unsigned int g_last_buttons = 0;
static int g_left_sent = -1;
static DWORD g_aim_since = 0;      /* when the aim started */
static DWORD g_aim_low_since = 0;  /* first moment of the near release */
static int g_fire_hz = -1;     /* frequency sent for an automatic weapon */
static DWORD g_pulse_until = 0; /* end of the current trigger buzz pulse */
#define AUTO_PULSE_MS 40       /* trigger buzz lasts this long after each bullet */
static DWORD g_shot_seq = 0;   /* last shot counter seen from the rumble hook */
static int g_shot_kick = 0;    /* a shot happened: resend the trigger effect */
static int g_right_sent = -1;
static int g_color_sent = -1;
static DWORD g_last_send = 0;

void effects_init(void)
{
    /* Read the numbers from wdlegion.ini. */
    g_aim_mode = g_cfg.aim_mode;
    g_aim_n = fill_values(g_aim_mode, g_cfg.aim_start, g_cfg.aim_end,
                          g_cfg.aim_strength, FIRE_HZ_DEFAULT, k_left_aim);
    g_fire_mode = g_cfg.fire_mode;
    g_fire_n = fill_values(g_fire_mode, g_cfg.fire_start, g_cfg.fire_end,
                           g_cfg.fire_strength, FIRE_HZ_DEFAULT, k_right_fire);
    k_left_idle[0] = g_cfg.idle_start;
    k_left_idle[1] = g_cfg.idle_strength;
    k_left_vehicle[0] = g_cfg.brake_start;
    k_left_vehicle[1] = g_cfg.brake_strength;
    k_right_vehicle[0] = g_cfg.throttle_start;
    k_right_vehicle[1] = g_cfg.throttle_strength;
    log_line("config: ini=%s log=%d lightbar=%d haptics=%d",
             g_cfg.ini_found ? config_path() : "missing, defaults", g_cfg.log,
             g_cfg.lightbar, g_cfg.haptics);
    log_line("config: aim=%d mode=%d start=%d end=%d strength=%d", g_cfg.aim_on,
             g_cfg.aim_mode, g_cfg.aim_start, g_cfg.aim_end, g_cfg.aim_strength);
    log_line("config: fire=%d mode=%d start=%d end=%d strength=%d auto=%d",
             g_cfg.fire_on, g_cfg.fire_mode, g_cfg.fire_start, g_cfg.fire_end,
             g_cfg.fire_strength, g_cfg.fire_auto);
    log_line("config: idle=%d/%d/%d vehicle=%d brake=%d/%d throttle=%d/%d",
             g_cfg.idle_on, g_cfg.idle_start, g_cfg.idle_strength, g_cfg.veh_on,
             g_cfg.brake_start, g_cfg.brake_strength, g_cfg.throttle_start,
             g_cfg.throttle_strength);

    g_vehicle = 0;
    g_aiming = 0;
    g_firing = 0;
    g_idle = 1;
    g_left_sent = -1;
    g_right_sent = -1;
    g_color_sent = -1;
    g_aim_since = 0;
    g_aim_low_since = 0;
    g_fire_hz = -1;
    g_throttle_since = 0;
    g_shot_seq = shot_seq();
    g_shot_kick = 0;
    g_pulse_until = 0;
}

/* The game is playing: only then a trigger may resist. */
void effects_set_live(int on)
{
    on = on ? 1 : 0;
    if (on == g_live)
        return;
    g_live = on;
    log_line("live: %s", g_live ? "yes" : "no");
    if (!g_live)
        effects_clear();
    else {
        g_left_sent = -1;
        g_right_sent = -1;
    }
}

void effects_set_car_moving(int on)
{
    on = on < 0 ? -1 : (on ? 1 : 0);
    if (on == g_car_moving)
        return;
    g_car_moving = on;
    g_left_sent = -1;
    log_line("car: %s", on < 0 ? "unknown" : (on ? "moving" : "standing"));
}

int effects_vehicle(void)
{
    return g_vehicle;
}

void effects_set_vehicle(int on)
{
    on = on ? 1 : 0;
    if (on == g_vehicle)
        return;
    g_vehicle = on;
    g_left_sent = -1;
    g_right_sent = -1;
    if (g_vehicle)
        HAPTIC_VEHICLE_ON;
    else
        HAPTIC_VEHICLE_OFF;
    log_line("vehicle: %s", g_vehicle ? "car" : "foot");
}

void effects_toggle_vehicle(void)
{
    effects_set_vehicle(!g_vehicle);
}

void effects_clear(void)
{
    dsx_reset();
    g_left_sent = -1;
    g_right_sent = -1;
    g_color_sent = -1;
    g_aim_since = 0;
    g_aim_low_since = 0;
    g_fire_hz = -1;
    g_pulse_until = 0;
    g_shot_kick = 0;
    g_shot_seq = shot_seq();
    g_idle = 1;
    g_aiming = 0;
    g_firing = 0;
}

static void apply_triggers(const PadState *state, int aim, int fire, DWORD now)
{
    int left_kind;
    int right_kind;

    if (state->r2 > ACTIVE)
        g_right_until = now + HOLD_MS;

    if (g_vehicle) {
        if (!g_cfg.veh_on) {
            left_kind = -1;
            right_kind = -1;
        } else {
            /* Brake: the wall only appears while the car rolls.  With the car
             * stopped there is nothing to brake against. */
            left_kind = (g_car_moving == 0) ? -1 : 2;
            /* Throttle: the wall pushes only when the pedal starts to move. */
            if (state->r2 > ACTIVE) {
                if (!g_throttle_since)
                    g_throttle_since = now;
            } else {
                g_throttle_since = 0;
            }
            right_kind = (g_throttle_since && now - g_throttle_since < THROTTLE_START_MS)
                             ? 3 : -1;
        }
    } else {
        /* On foot R2 alone is the run button, and a wall there fights the
         * sprint.  L2 always has a light wall, so the trigger never drops back
         * to the DSX profile in the middle of a press: that jump between the
         * profile effect and ours was half of the flicker. */
        /* Each effect can be turned off in the ini: -1 asks DSX to take the
         * trigger back. */
        left_kind = aim ? (g_cfg.aim_on ? 1 : -1) : (g_cfg.idle_on ? 0 : -1);
        if (!fire)
            right_kind = (aim && g_cfg.aim_on) ? 1 : -1;
        else
            right_kind = g_cfg.fire_on ? 2 : -1;
    }

    if (!ALWAYS_ON && now > g_right_until)
        right_kind = -1;
    g_idle = 0;

    /* Automatic weapon: the trigger buzzes at the rate of the shots. */
    int fire_hz = 0;
    if (right_kind == 2 && g_cfg.fire_auto && shot_auto() == 1) {
        int gap = shot_gap();
        fire_hz = gap > 0 ? 1000 / gap : FIRE_HZ_DEFAULT;
        if (fire_hz < FIRE_HZ_MIN)
            fire_hz = FIRE_HZ_MIN;
        if (fire_hz > FIRE_HZ_MAX)
            fire_hz = FIRE_HZ_MAX;
    }

    static int last_auto = -1;
    int auto_now = fire_hz ? 1 : 0;
    if (right_kind == 2 && auto_now != last_auto) {
        last_auto = auto_now;
        if (auto_now)
            log_line("fire: automatic gap=%d ms hz=%d", shot_gap(), fire_hz);
        else
            log_line("fire: single clack gap=%d ms", shot_gap());
    }
    if (right_kind != 2)
        last_auto = -1;

    int kick = g_shot_kick;
    g_shot_kick = 0;
    if (right_kind == 2 && kick)
        log_line("fire: shot hz=%d", fire_hz);
    /* Automatic weapon: the trigger buzzes only for a short pulse after each
     * bullet, then goes back to off until the next bullet. */
    int desired = right_kind;
    if (right_kind == 2 && fire_hz) {
        if (kick)
            g_pulse_until = now + AUTO_PULSE_MS;
        if (now >= g_pulse_until)
            desired = 4;   /* between bullets: trigger free */
    }
    int changed = (left_kind != g_left_sent) || (desired != g_right_sent) ||
                  (right_kind == 2 && kick) ||
                  (right_kind == 2 && fire_hz && desired == 2 && fire_hz != g_fire_hz);
    if (!changed && now - g_last_send < RESEND_MS)
        return;
    g_last_send = now;

    switch (left_kind) {
    case 2:
        dsx_trigger(DSX_SIDE_LEFT, DSX_TRIGGER_FEEDBACK, k_left_vehicle, 2);
        break;
    case 1:
        dsx_trigger(DSX_SIDE_LEFT, g_aim_mode, k_left_aim, g_aim_n);
        break;
    case 0:
        dsx_trigger(DSX_SIDE_LEFT, DSX_TRIGGER_FEEDBACK, k_left_idle, 2);
        break;
    default: TRIGGER_L_OFF; break;
    }
    switch (desired) {
    case 3:
        dsx_trigger(DSX_SIDE_RIGHT, DSX_TRIGGER_FEEDBACK, k_right_vehicle, 2);
        break;
    case 4:
        TRIGGER_R_OFF;
        g_fire_hz = -1;
        break;
    case 2:
        if (fire_hz) {
            int values[3] = {k_right_fire_zone, k_right_fire_amplitude, fire_hz};
            dsx_trigger(DSX_SIDE_RIGHT, DSX_TRIGGER_VIBRATION, values, 3);
            g_fire_hz = fire_hz;
        } else {
            dsx_trigger(DSX_SIDE_RIGHT, g_fire_mode, k_right_fire, g_fire_n);
            g_fire_hz = -1;
        }
        break;
    case 1:
        dsx_trigger(DSX_SIDE_RIGHT, DSX_TRIGGER_WEAPON, k_right_aim, 3);
        break;
    case 0:
        dsx_trigger(DSX_SIDE_RIGHT, DSX_TRIGGER_WEAPON, k_right_idle, 3);
        break;
    default: TRIGGER_R_OFF; break;
    }
    g_left_sent = left_kind;
    g_right_sent = desired;
}

static void apply_light(int aim, int fire)
{
    int color;
    if (g_idle || !g_cfg.lightbar)
        return;
    if (g_vehicle)
        color = 4;
    else if (fire)
        color = 3;
    else if (aim)
        color = 2;
    else
        color = 1;
    if (color == g_color_sent)
        return;
    g_color_sent = color;
    switch (color) {
    case 4: dsx_light(200, 90, 0, 120); break;
    case 3: dsx_light(200, 40, 30, 120); break;
    case 2: dsx_light(200, 200, 200, 120); break;
    default: dsx_light(0, 60, 140, 120); break;
    }
}

/* Latch for the aim.  g_aiming is the state from the previous update. */
static int aim_state(const PadState *state, DWORD now)
{
    if (!g_aiming)
        return state->l2 >= AIM_ENTER;
    if (state->l2 > AIM_RELEASE) {
        g_aim_low_since = 0;
        return 1;
    }
    if (!g_aim_low_since)
        g_aim_low_since = now;
    if (now - g_aim_since < AIM_MIN_MS)   /* a quick tap still aims */
        return 1;
    return now - g_aim_low_since < AIM_RELEASE_MS;
}

void effects_update(const PadState *state, DWORD now)
{
    /* Menu, loading or no answer yet: nothing may resist. */
    if (!g_live)
        return;

    int aim = aim_state(state, now);
    if (aim && !g_aiming) {
        g_aim_since = now;
        g_aim_low_since = 0;
        log_line("aim on (l2=%d)", state->l2);
    } else if (!aim && g_aiming) {
        g_aim_low_since = 0;
        log_line("aim off (l2=%d)", state->l2);
    }
    if (!aim)
        g_aim_low_since = 0;
    /* On foot R2 alone is the run button, and the gun only fires while L2
     * aims.  In a car R2 is the throttle, so it counts by itself. */
    int fire = state->r2 > THRESHOLD && (g_vehicle || aim);
    unsigned int added = state->buttons & ~g_last_buttons;

    if (aim && !g_aiming)
        HAPTIC_AIM_IN;
    else if (!aim && g_aiming)
        HAPTIC_AIM_OUT;

    if (fire && !g_firing) {
        if (g_vehicle)
            HAPTIC_VEHICLE_ON;
        else
            HAPTIC_SHOT;
        g_last_shot = now;
    }
    if (!fire && g_firing && g_vehicle)
        HAPTIC_VEHICLE_OFF;

    if (added & PAD_L1)
        HAPTIC_WEAPON_SWITCH;

    /* Every strong rumble burst of the game is a shot: kick the trigger once
     * per bullet.  A pistol gives a clack per shot; a rifle stays on the buzz
     * and resends it at the shot cadence. */
    DWORD seq = shot_seq();
    if (seq != g_shot_seq) {
        g_shot_seq = seq;
        if (!g_vehicle)
            g_shot_kick = 1;
    }

    g_aiming = aim;
    g_firing = fire;
    g_last_buttons = state->buttons;

    apply_triggers(state, aim, fire, now);
    apply_light(aim, fire);
}
