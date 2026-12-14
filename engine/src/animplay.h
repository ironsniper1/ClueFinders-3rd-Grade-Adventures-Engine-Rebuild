/* Playing an ASEQ sequence over time: the part of OMAnimation the script classes share
 * (RAnimation, RAmbientAnim, RCharacter's layers and animations, AnimAction).
 * Step codes (aseq.h): a picture, -1 end, -2 loop (back to step 0), -4 pause = the settle point an animation rests at,
 * -101 a sound (extra = WAVE id), <= -500 a script event.
 * Playing starts at step 0 and runs to the next settle point (or the end); "continuous" play loops instead,
 * the way ambient animations do. */
#ifndef CF3_ANIMPLAY_H
#define CF3_ANIMPLAY_H
#include "obj.h"

typedef struct { int step, wave; } FrameSound;

typedef struct {
    AnimRes r;
    int x, y;                   /* origin: a picture is drawn at (x + step.x, y + step.y) */
    int step;                   /* the step whose picture shows, -1 = none */
    int playing, continuous, shown;
    uint32_t next; int ms;      /* when the next step is due; time per step (the sequence's fps) */
    FrameSound fs[16]; int nfs; /* addFrameSound <step> <wave id> */
    void (*done)(void *ctx); void *ctx;   /* reached the settle point or the end (not called for continuous play) */
} AnimPlayer;

/* x / y < 0 or AO_COORDS: the animation's registration point */
int ap_load(AnimPlayer *p, uint32_t id, int x, int y);
void ap_free(AnimPlayer *p);
void ap_show_pic(AnimPlayer *p, int n);     /* stop and show the n-th picture (0 = the first; past the last: the last) */
int ap_npics(const AnimPlayer *p);
void ap_play(AnimPlayer *p, int continuous, void (*done)(void *ctx), void *ctx);
void ap_stop(AnimPlayer *p);                /* stays on the current picture; done is not called */
void ap_tick(AnimPlayer *p, uint32_t now);  /* may call done */
void ap_draw(AnimPlayer *p, uint8_t *fb, const Clip *clip);
int ap_hit(AnimPlayer *p, int x, int y);    /* on the picture's bounding box */
void ap_add_frame_sound(AnimPlayer *p, int step, int wave);

/* Clicks on characters and hot spots while the scene's queue runs: the original interrupts the queue first
 * (uses_queueFinished): 0 = the click is refused (the queue can't be interrupted, or a no-interrupt block remains). */
int scene_click_allowed(void);
/* the scene's toolkit / LapTrap hooks (not written yet) are in cls_action.c */

#endif
