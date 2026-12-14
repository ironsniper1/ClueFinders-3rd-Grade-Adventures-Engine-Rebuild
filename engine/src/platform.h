/* The engine's only interface to the system. Backends: plat_headless.c (tests), plat_win32.c (Windows). */
#ifndef CF3_PLATFORM_H
#define CF3_PLATFORM_H
#include <stdint.h>

enum { EV_NONE, EV_QUIT, EV_MOUSE_MOVE, EV_MOUSE_DOWN, EV_MOUSE_UP, EV_KEY_DOWN, EV_KEY_UP, EV_CHAR };
typedef struct { int type, x, y, button, key; } PlatEvent;

/* key codes (EV_KEY_*): Windows virtual-key numbers, the engine's scripts use them too */
enum { KEY_BACK = 8, KEY_TAB = 9, KEY_ENTER = 13, KEY_ESC = 27, KEY_SPACE = 32,
       KEY_LEFT = 37, KEY_UP = 38, KEY_RIGHT = 39, KEY_DOWN = 40, KEY_DELETE = 46 };

typedef void (*AudioCallback)(int16_t *out, int frames, void *user);   /* stereo, interleaved */

/* Parses backend options it knows (e.g. --out, --input for headless) from argv. Returns 0 on success. */
int plat_init(int argc, char **argv, int w, int h, const char *title);
void plat_shutdown(void);
uint32_t plat_ticks(void);                  /* milliseconds */
void plat_sleep(int ms);
int plat_poll(PlatEvent *ev);               /* 1 if an event was returned */
/* Shows an 8-bit frame (w*h bytes, pitch = w) with a 256-colour RGB palette. */
void plat_present(const uint8_t *fb, const uint8_t pal[768]);
void plat_set_cursor_visible(int visible);
int plat_audio_start(int rate, AudioCallback cb, void *user);
void plat_audio_lock(int lock);
int plat_running_headless(void);

#endif
