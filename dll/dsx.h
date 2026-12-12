#ifndef WDL_DSX_H
#define WDL_DSX_H

/* Trigger modes of DSX v3. */
enum {
    DSX_TRIGGER_OFF = 20,
    DSX_TRIGGER_FEEDBACK = 21,
    DSX_TRIGGER_WEAPON = 22,
    DSX_TRIGGER_VIBRATION = 23,
    DSX_TRIGGER_SLOPE = 24,
    DSX_TRIGGER_GALLOPING = 15,
    DSX_TRIGGER_MULTI_FEEDBACK = 25,
};

enum { DSX_SIDE_LEFT = 1, DSX_SIDE_RIGHT = 2 };

enum {
    DSX_SINE = 0,
    DSX_SQUARE = 1,
    DSX_TRIANGLE = 2,
    DSX_SAWTOOTH = 3,
    DSX_WHITE_NOISE = 4,
    DSX_PINK_NOISE = 5,
};

/* Last resort when DSX_UDP_PortNumber.txt is missing. */
#define DSX_FALLBACK_PORT 6969

unsigned short dsx_port_read(void);   /* 0 = file missing or unreadable */
unsigned short dsx_port(void);        /* the file, or DSX_FALLBACK_PORT */

int  dsx_init(unsigned short port);   /* 0 = read the port from the DSX file */
void dsx_shutdown(void);
int  dsx_connected(void);
int  dsx_ping(void);
void dsx_touch(void);

/* Each call sends one packet.  Values are clamped. */
void dsx_trigger(int side, int mode, const int *values, int count);
void dsx_haptics(int waveform, int frequency, int intensity, int duration);
void dsx_rumble(int large, int small, int duration);
void dsx_light(int red, int green, int blue, int brightness);
void dsx_reset(void);

#endif
