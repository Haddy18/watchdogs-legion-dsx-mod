#ifndef WDL_PAD_H
#define WDL_PAD_H

typedef struct {
    int l2;
    int r2;
    int lx;
    int ly;
    int rx;
    int ry;
    unsigned int buttons;
    DWORD stamp;
    int connected;
} PadState;

enum {
    PAD_SQUARE = 1 << 0,
    PAD_CROSS = 1 << 1,
    PAD_CIRCLE = 1 << 2,
    PAD_TRIANGLE = 1 << 3,
    PAD_L1 = 1 << 4,
    PAD_R1 = 1 << 5,
    PAD_L2 = 1 << 6,
    PAD_R2 = 1 << 7,
    PAD_SHARE = 1 << 8,
    PAD_OPTIONS = 1 << 9,
    PAD_L3 = 1 << 10,
    PAD_R3 = 1 << 11,
    PAD_PS = 1 << 12,
    PAD_TOUCHPAD = 1 << 13,
};

int  pad_start(void);
void pad_stop(void);
void pad_scan(void);
void pad_snapshot(PadState *out);

#endif
