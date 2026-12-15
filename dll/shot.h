#ifndef WDL_SHOT_H
#define WDL_SHOT_H

/* Shots are read from the clip ammo of the weapon component on the player's
 * controller object.  The controller pointer is captured with one hook. */
void shot_init(void);
void shot_poll(DWORD now);

DWORD shot_seq(void);   /* +1 per bullet */
int shot_auto(void);    /* -1 unknown, 0 semi automatic, 1 automatic */
int shot_gap(void);     /* ms between the last two shots */

#endif
