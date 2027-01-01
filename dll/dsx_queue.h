#ifndef WDL_DSX_QUEUE_H
#define WDL_DSX_QUEUE_H

/* Shared memory between the game DLL and dsxhelper.exe.

 * Packets sent from inside the game process do not reach DSX as effects, but
 * the same packets sent from a separate program do.  So the DLL writes the
 * packets here and the helper sends them.
 */

#define DSX_QUEUE_NAME "Local\\WDLegionDsxQueue"
#define DSXQ_SLOTS 64
#define DSXQ_ENTRY 224

typedef struct {
    volatile LONG head;      /* written by the DLL */
    volatile LONG tail;      /* written by the helper */
    volatile LONG heartbeat; /* DLL alive stamp, GetTickCount */
    volatile LONG connected; /* last ping result, set by the helper */
    volatile LONG haptics;   /* IsSupportHaptics from the reply: -1 unknown,
                                0 the pad has no haptics, 1 it has */
    volatile LONG pid;       /* game process id, for exit detection */
    char entries[DSXQ_SLOTS][DSXQ_ENTRY];
} DsxQueue;

#endif
