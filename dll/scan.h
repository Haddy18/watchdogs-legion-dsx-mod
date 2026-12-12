#ifndef WDL_SCAN_H
#define WDL_SCAN_H

/* Differential memory scanner, used to find the game state flags
 * (aiming, driving, firing).  It runs inside the game process. */

void scan_reset(void);
int  scan_round(void);       /* one snapshot + diff, blocks until it ends */
int  scan_round_async(void); /* same, in a background thread; 0 if busy */
int  scan_busy(void);
void scan_dump(void);        /* write the candidates to a text file */

#endif
