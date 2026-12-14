/* Building blocks for the scenes the exe builds itself (the mini-games MMA1..3, KY1..3, the ending).
 * The original builds them from C++ objects (RAnimation, RCharacter, RCHotSpot, the Action classes) wired with
 * OMLink callbacks; here the same script classes are made with obj_new and referred to by id ("#<id>", which
 * obj_by_name understands), and two small internal classes fill the gaps:
 *   _MGSprite: an animation (or a custom drawing) the scene owns, with an optional click callback;
 *   _MGAct:    an action that calls back into the scene (start, and optionally halt), or wraps another action
 *              so that it can't be interrupted (the original's NoninterruptibleAction).
 * Action trees are made with mg_seq (an ActionQueue: one after another) and mg_par (a CompositeAction: all at
 * once); both take ownership of the actions given to them. */
#ifndef CF3_MG_H
#define CF3_MG_H
#include "animplay.h"

/* ---- sprites */
typedef void (*MGDraw)(void *ctx, Obj *o, uint8_t *fb, const Clip *clip);
typedef void (*MGClick)(void *ctx, Obj *o, int x, int y);
Obj *mg_sprite(int aseq, int x, int y, int z);      /* hidden; x / y < 0: the registration point */
Obj *mg_canvas(MGDraw draw, void *ctx, int z);      /* a custom drawing, shown */
AnimPlayer *mg_ap(Obj *s);                           /* the sprite's player (NULL if it has none) */
void mg_on_click(Obj *s, MGClick fn, void *ctx, const int *rect);   /* rect NULL: the picture */
void mg_on_press(Obj *s, MGClick fn, void *ctx);   /* a mouse button pressed on it (same hit test as clicks) */
void mg_on_drag(Obj *s, MGClick drag, MGClick release, void *ctx);   /* the mouse moved / let go after a press on it */
void mg_on_hit(Obj *s, int (*fn)(void *ctx, int x, int y), void *ctx);   /* its own hit test (for clicks and presses) */
void mg_remap(Obj *s, const uint8_t *pairs, int n); /* draw with n (from, to) palette swaps; n 0: none */
void mg_show(Obj *s, int on);
void mg_pic(Obj *s, int n);                         /* show the n-th picture (and the sprite) */
int mg_npics(Obj *s);
void mg_place(Obj *s, int x, int y);                /* the player's origin */
void mg_center(Obj *s, int cx, int cy, int pic);    /* the origin so that picture `pic` is centred on (cx, cy) */
void mg_play(Obj *s, void (*done)(void *), void *ctx);   /* one play, shown */
int mg_rect(Obj *s, int r[4]);                      /* the shown picture's box */

/* ---- actions */
typedef void (*MGStart)(void *ctx, Obj *act);      /* must lead to mg_finish(act), now or later */
typedef void (*MGFn)(void *ctx);
Obj *mg_call(MGStart start, MGFn halt, void *ctx);
Obj *mg_now(MGFn fn, void *ctx);                    /* fn runs; done at once (also when halted before it ran) */
void mg_finish(Obj *act);
Obj *mg_noint(Obj *a);                              /* takes ownership */
Obj *mg_seq(Obj *first, ...);                       /* NULL-terminated; NULL items are skipped */
Obj *mg_par(Obj *first, ...);
Obj *mg_speech(Obj *ch, int wave);                  /* SpeechAction; ch NULL: just the voice */
Obj *mg_char_anim(Obj *ch, int anim);               /* CharacterAction type 8 */
Obj *mg_settle(Obj *ch);                            /* SettledPoseAction */
Obj *mg_delay_ms(int ms);
Obj *mg_sound(int wave);                            /* SoundAction */
Obj *mg_anim_act(int aseq, int z, int wave);        /* AnimAction at the registration point */
Obj *mg_sprite_play(Obj *s);                        /* an action: one play of the sprite */
Obj *mg_movie(const char *file);                    /* MovieAction */
void mg_seq_add(Obj *seq, Obj *a);                  /* add to a queue made with mg_seq (takes ownership) */

/* ---- characters (RCharacter) */
Obj *mg_char(int set, int z);                       /* at the registration point, its pose shown */
void mg_char_layer(Obj *ch, const char *which, int aseq);   /* "setHead" / "setBody" / "setArms" */
void mg_char_add_anim(Obj *ch, int anim);           /* setAnim at the registration point */
void mg_char_hide_settled(Obj *ch, int anim);
void mg_cursor(Obj *o, int cursor);

/* text in a scene's palette: the index nearest an RGB colour */
uint8_t mg_colour(int r, int g, int b);

/* ---- the help screen (RadioHelpScene: vf21_shared7, uses_RAnimation_3, uses_vtable_OMLink_45 / Action_23).
 * mg_help_open makes Help.grp's two helpers (hidden) and returns a queue that plays the holder's animation
 * (if any) and the opening; add the dialogue (speeches by *left / *right), then mg_help_close(seq) adds the
 * closing. mg_help_kill removes a help screen still up (the scene is going). */
Obj *mg_help_open(Obj *holder, int holder_anim, Obj **left, Obj **right);
void mg_help_close(Obj *seq);
void mg_help_kill(void);

#endif
