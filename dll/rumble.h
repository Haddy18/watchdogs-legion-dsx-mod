#ifndef WDL_RUMBLE_H
#define WDL_RUMBLE_H

/* Follow the vibration values the game asks the pad for. */
int rumble_hook(void);

/* Fire cadence seen in the game's own rumble: -1 unknown, 0 semi automatic,
 * 1 automatic.  Used to pick the trigger mode for the weapon. */
int rumble_auto(void);

/* Milliseconds between the last two strong bursts of that rumble, 0 unknown.
 * A shot every 100 ms is 10 Hz on the trigger. */
int rumble_gap(void);

#endif
