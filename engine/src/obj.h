/* Script objects ("trinkets"): the interface the interpreter uses (class factories, bare commands, set/get/play,
 * events) and the display list they draw into.
 * The original's equivalents: mps_HasClassFactory / mps_NewObject, mps_FindCommand, OMScriptableObject's property
 * and method tables, anim_FireScriptEvent, OMTrinketWindow (z-order, drawing, mouse routing). */
#ifndef CF3_OBJ_H
#define CF3_OBJ_H
#include <stdint.h>
#include <stddef.h>
#include "aseq.h"

typedef struct Obj Obj;
typedef struct Script Script;

#define MAX_ARGS 32
#define AO_COORDS 11111         /* "useAOCoords": take the position from the animation's registration point */

/* Actions (the original's Action vtable, wrapped for scripts by SOBActionAdapter): queued by RScene / ActionQueue,
 * grouped by CompositeAction, or run alone with `play act start` (then they fire "finished").
 *   start:         vf6. The action calls action_finish(o) when it is done (possibly at once, inside start).
 *   halt:          vf5. Skip to the end state without finishing normally: stops a running action, and applies
 *                  the end state of one that never ran (a queue being interrupted halts everything still waiting).
 *   can_interrupt: vf3. 0 = refuses (NULL = always yes). */
typedef struct {
    void (*start)(Obj *o);
    void (*halt)(Obj *o);
    int  (*can_interrupt)(Obj *o);
} ActionOps;

typedef struct {
    const char *name;
    size_t data_size;           /* class state, zeroed, in o->data */
    int  (*init)(Obj *o, int argc, const char **argv);
    void (*fini)(Obj *o);
    int  (*set)(Obj *o, const char *prop, int argc, const char **argv, const char *value);
    int  (*get)(Obj *o, const char *prop, int argc, const char **argv, char *out, int outsz);
    int  (*play)(Obj *o, const char *method, int argc, const char **argv, int sync);
    void (*draw)(Obj *o, uint8_t *fb, const Clip *clip);
    int  (*hit)(Obj *o, int x, int y);                  /* is (x, y) on the object? */
    void (*mouse)(Obj *o, int type, int x, int y);      /* EV_MOUSE_DOWN, then MOVE / UP while it has the mouse */
    void (*key)(Obj *o, const char *name);              /* RKbdInp-style key name */
    void (*tick)(Obj *o, uint32_t now);
    const ActionOps *act;       /* set for action classes */
} ObjClass;

/* an action's run state */
typedef struct {
    void *ctx; void (*done)(void *ctx, Obj *a);   /* who to tell when it finishes (NULL: fire "finished") */
    int running, finished, sync;
} ActState;

typedef struct { char event[32]; int proc_pc; } Handler;

struct Obj {
    const ObjClass *cls;
    char clsname[40];
    int id;
    int refs;
    int visible;                /* drawn (and hit-tested) when the class has draw */
    int cursor;                 /* cursor shown over the object (0 = the scene's) */
    Handler handlers[24]; int nhandlers;
    void *data;
    ActState act;
    /* native listener for this object's events (scenes built in C from standard objects); called before handlers */
    void (*on_event)(void *ctx, Obj *o, const char *event); void *event_ctx;
    int z;                      /* zOrder: the display list is sorted by it (equal: creation order) */
    Obj *prev, *next;           /* drawing order */
};

/* ---- interpreter side */
int obj_is_class(const char *name);
Obj *obj_new(const char *cls, int argc, const char **argv);
Obj *obj_clone(Obj *o);                 /* another reference */
void obj_delete(Obj *o);                /* drops a reference */
int obj_command(const char *name, int argc, const char **argv);
int obj_set(Obj *o, const char *prop, int argc, const char **argv, const char *value);
int obj_set_handler(Obj *o, const char *event, int proc_pc);
int obj_set_class_handler(const char *cls, const char *event, int proc_pc);
int obj_get(Obj *o, const char *prop, int argc, const char **argv, char *out, int outsz);
int obj_play(Obj *o, const char *method, int argc, const char **argv, int sync);
void obj_report(void);

/* ---- engine side (main loop) */
void obj_attach(Script *s);             /* the script that receives events */
void obj_input(int type, int x, int y, int key);   /* platform events */
void obj_update(uint32_t now);          /* ticks objects, then runs queued events */
void obj_render(uint8_t *fb);           /* draws the display list and the cursor */
const uint8_t *obj_palette(void);
void obj_clear_all(void);               /* drops every object (script switch) */
int obj_quit_requested(void);

/* ---- for classes */
extern uint32_t obj_now;
void obj_fire(Obj *o, const char *event);           /* queues the object's handler for the event */
Obj *obj_new_args(const char *cls, const char *args);   /* obj_new with the arguments in one string ("11111 11111 14120") */
void obj_sync_done(Obj *o);                         /* a `play obj ... }` on o has finished */
void obj_set_palette_res(uint32_t rrgb_id, uint32_t aseq_id);
void obj_set_scene_cursor(int aseq_id);
int arg_int(int argc, const char **argv, int i, int def);
const char *arg_str(int argc, const char **argv, int i, const char *def);
void obj_count(const char *kind, const char *a, const char *b);   /* usage report */
Obj *obj_find_id(int id);                           /* a weak reference: the object with that id, if it still exists */
Obj *obj_by_name(const char *var);                  /* the object a script variable holds (call_mps_ResolveObjectSymbol) */
void obj_raise(Obj *o);                             /* to the top of the display list (above every z) */
void obj_set_z(Obj *o, int z);                      /* after every object with z <= this (OMList_InsertSorted) */
void obj_set_palette(const uint8_t pal[768]);
/* a full-screen picture drawn under every object (what a movie leaves on screen); NULL clears it */
void obj_set_backdrop(const uint8_t *pixels, int w, int h, int x, int y);
int obj_mouse_x(void), obj_mouse_y(void);
/* a modal object (a dialog): only it gets input and ticks, queued events wait, the script waits. NULL ends it. */
void obj_set_modal(Obj *o);
Obj *obj_modal(void);
extern uint32_t obj_paused_ms;          /* how long ticks have stood still for dialogs, in all */
void obj_quit(void);                    /* ends the game (OMApp::app_Quit) */

/* ---- actions (action.c) */
void action_start(Obj *a, void *ctx, void (*done)(void *ctx, Obj *a));
void action_finish(Obj *a);             /* the class says it is done */
void action_halt(Obj *a);               /* skip to the end state; no completion callback */
int action_can_interrupt(Obj *a);
int obj_is_action(Obj *o);

/* a queue of actions run one after another (the original's ActionQueue) */
typedef struct {
    Obj **items; int n, cap;
    Obj *cur;
    int starting;
    int barrier;                        /* +0x38: a StartNIBAction was skipped: an interrupt stops here */
    void (*on_empty)(void *ctx); void *ctx;   /* called when the last action finishes */
} ActionList;
void aq_add(ActionList *q, Obj *a);
void aq_start(ActionList *q);
int aq_busy(const ActionList *q);
int aq_can_interrupt(const ActionList *q);
void aq_halt_all(ActionList *q);        /* interrupt everything (Esc) */
int aq_halt_to_barrier(ActionList *q);  /* interrupt up to a no-interrupt block; 1 if the queue is now clear */
void aq_free(ActionList *q);
extern ActionList *g_scene_queue;       /* the current RScene's queue (DAT_0054d17c + 0x20) */

/* animations from ASEQ resources */
typedef struct { Aseq a; int ok; } AnimRes;
int anim_res_load(AnimRes *r, uint32_t id);
void anim_res_free(AnimRes *r);
/* draws the cel of step `step` of sequence `seq` at (x + step.x, y + step.y) */
void anim_res_draw_step(AnimRes *r, uint8_t *fb, const Clip *clip, int seq, int step, int x, int y);
/* bounding box of a cel drawn that way */
int anim_res_step_rect(AnimRes *r, int seq, int step, int x, int y, int rect[4]);

#endif
