/* RScene and its action queue, and the action classes:
 * MovieAction, StartNIBAction, EndNIBAction, ActionQueue, CompositeAction, DelayAction, SoundAction,
 * LoadResourceGroupAction, UnloadResourceGroupAction, LoadResourceAction (and a stand-in for action classes that
 * aren't written yet). Rebuilt from 3rdadv32.exe.c: RScene::ctor_or_dtor, script_addToQueueBack, script_startQueue,
 * uses_queueFinished(_2) (interrupts), uses_queueFinished_4 (the scene's keys), MovieAction::vf3/vf5/vf6,
 * RSmackerMovie::RSmackerMovie, StartNIBAction / EndNIBAction, CompositeAction::vf3/vf5/vf6, DelayAction. */
#include "obj.h"
#include "animplay.h"
#include "mps.h"
#include "smk.h"
#include "snd.h"
#include "platform.h"
#include "common.h"
#include "dialog.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int is(const char *a, const char *b) { return str_ieq(a, b); }
static void out_int(char *out, int outsz, int v) { snprintf(out, (size_t)outsz, "%d", v); }
extern char g_movie_dir[1024];

/* ================================================================ RScene <aseq id>
 * The scene's picture and palette, its screen cursor, and the action queue the scripts fill with
 * addToQueueBack "<variable>" and run with startQueue; "queueFinished" fires when it runs dry or is interrupted.
 * Esc interrupts the queue (uses_queueFinished_2), Ctrl-Q asks whether to quit (uses_queueFinished_4 /
 * uses_vtable_OMLink_21: dialog 0x92). */
typedef struct { AnimRes a; int id; ActionList q; int qinterrupt; int toolkit_z, black, laptrap; } Scene;
Obj *laptrap_open(int z, int no_map, void (*event)(void *ctx, const char *ev), void *ctx);
const char *laptrap_map_scene(void);
/* laptrapClosed / goToSignin (the LapTrap has gone), goToMapScene (it stays until the scene goes) */
static void scene_laptrap_event(void *ctx, const char *ev) {
    Obj *o = ctx; Scene *d = o->data;
    if (strcmp(ev, "goToMapScene")) d->laptrap = 0;
    obj_fire(o, ev);
}

static Obj *g_scene;                    /* DAT_0054d17c */
void scene_tools_end(void);
void scene_toolkit_set(const char *what, int argc, const char **argv);
void scene_toolkit(int open, int z, int pouch);
void scene_drop_treasure(int aseq, int type, int x, int y, int z, int count, int sfx);
int scene_treasures_showing(void);
static void scene_queue_empty(void *ctx) { obj_fire((Obj *)ctx, "queueFinished"); }

/* uses_queueFinished: a click on a character or hot spot while the queue runs interrupts it first */
Obj *scene_obj(void) { return g_scene; }
int scene_id(void) { return g_scene ? ((Scene *)g_scene->data)->id : 0; }
int scene_click_allowed(void) {
    if (!g_scene) return 1;
    Scene *d = g_scene->data;
    if (!d->qinterrupt || !aq_busy(&d->q)) return 1;
    if (!aq_can_interrupt(&d->q)) return 0;
    if (!aq_halt_to_barrier(&d->q)) return 0;          /* a no-interrupt block goes on */
    obj_fire(g_scene, "queueFinished");
    return 1;
}

static int scene_init(Obj *o, int argc, const char **argv) {
    Scene *d = o->data;
    d->id = arg_int(argc, argv, 0, 0);
    d->q.on_empty = scene_queue_empty; d->q.ctx = o;
    d->qinterrupt = 1;
    g_scene_queue = &d->q;
    g_scene = o;
    return anim_res_load(&d->a, (uint32_t)d->id);
}
static void scene_fini(Obj *o) { Scene *d = o->data; if (g_scene == o) { g_scene = NULL; scene_tools_end(); } aq_free(&d->q); anim_res_free(&d->a); }

static int scene_play(Obj *o, const char *m, int argc, const char **argv, int sync) {
    Scene *d = o->data; (void)sync;
    if (is(m, "start")) {
        o->visible = 1;
        obj_set_backdrop(NULL, 0, 0, 0, 0);
        obj_set_palette_res((uint32_t)d->id, (uint32_t)d->id);
        return -1;
    }
    if (is(m, "blacken")) { d->black = 1; o->visible = 1; obj_raise(o); return -1; }   /* a black screen over everything (before a movie) */
    if (is(m, "setScreenCursor")) { obj_set_scene_cursor(arg_int(argc, argv, 0, 0)); return -1; }
    if (is(m, "addToQueueBack")) {
        const char *name = arg_str(argc, argv, 0, "");
        Obj *a = obj_by_name(name);
        if (!a) log_msg("RScene: addToQueueBack: no object \"%s\"", name);
        else aq_add(&d->q, a);
        return -1;
    }
    if (is(m, "startQueue")) { aq_start(&d->q); return -1; }
    if (is(m, "enableAsynchronousResourceLoading") || is(m, "disableAsynchronousResourceLoading")) return -1;   /* all in memory */
    /* the backpack toolkit and treasures (cls_tool.c) */
    if (is(m, "setToolkitZ")) { d->toolkit_z = arg_int(argc, argv, 0, 0); return -1; }
    if (is(m, "setToolkitCharacter") || is(m, "setToolkitLightAnim") || is(m, "setToolkitHotspot")) { scene_toolkit_set(m, argc, argv); return -1; }
    if (is(m, "toggleToolkit") || is(m, "openToolkit") || is(m, "closeToolkit")) {
        scene_toolkit(is(m, "toggleToolkit") ? 2 : is(m, "openToolkit"), arg_int(argc, argv, 0, d->toolkit_z), arg_int(argc, argv, 1, 0));
        return -1;
    }
    if (is(m, "dropTreasure")) {
        scene_drop_treasure(arg_int(argc, argv, 0, 0), arg_int(argc, argv, 1, 0), arg_int(argc, argv, 2, -1), arg_int(argc, argv, 3, -1),
                            arg_int(argc, argv, 4, 0), arg_int(argc, argv, 5, 1), arg_int(argc, argv, 6, 0));
        return -1;
    }
    /* the LapTrap (cls_laptrap.c; uses_vtable_OMLink_103) */
    if (is(m, "openLaptrap")) {
        if (obj_find_id(d->laptrap)) return -1;
        Obj *lt = laptrap_open(arg_int(argc, argv, 0, 1000), 0, scene_laptrap_event, o);
        if (lt) d->laptrap = lt->id;
        else obj_fire(o, "laptrapClosed");
        return -1;
    }
    return 0;
}
static int scene_set(Obj *o, const char *p, int argc, const char **argv, const char *v) {
    Scene *d = o->data; (void)argc; (void)argv;
    if (is(p, "actionQInterrupt")) { d->qinterrupt = atoi(v); return 1; }
    return 0;
}
static int scene_get(Obj *o, const char *p, int argc, const char **argv, char *out, int outsz) {
    Scene *d = o->data; (void)argc; (void)argv;
    if (is(p, "actionQInterrupt")) { out_int(out, outsz, d->qinterrupt); return 1; }
    if (is(p, "treasuresShowing")) { out_int(out, outsz, scene_treasures_showing()); return 1; }
    if (is(p, "mapScene")) { snprintf(out, (size_t)outsz, "%s", laptrap_map_scene()); return 1; }
    return 0;
}
static void scene_key(Obj *o, const char *k) {
    Scene *d = o->data;
    if (is(k, "Esc")) {
        if (!d->qinterrupt || !aq_busy(&d->q) || !aq_can_interrupt(&d->q)) return;
        aq_halt_all(&d->q);
        obj_fire(o, "queueFinished");
    } else if (!strcmp(k, "Ctrl-Q")) obj_command("ShutDown", 0, NULL);
}
static void scene_draw(Obj *o, uint8_t *fb, const Clip *clip) {
    Scene *d = o->data;
    if (d->black) { for (int y = clip->y0; y < clip->y1; y++) memset(fb + y * SCREEN_W + clip->x0, 0, (size_t)(clip->x1 - clip->x0)); return; }
    if (!d->a.ok || !d->a.a.nseqs) return;
    AseqSeq *s = &d->a.a.seqs[0];
    for (int i = 0; i < s->nsteps; i++) if (s->steps[i].cel >= 0) { anim_res_draw_step(&d->a, fb, clip, 0, i, s->rx, s->ry); break; }
}
const ObjClass CLS_RScene = { "RScene", sizeof(Scene), scene_init, scene_fini, scene_set, scene_get, scene_play, scene_draw,
                              NULL, NULL, scene_key, NULL, NULL };

/* ================================================================ MovieAction <file> <x> <y> <buffer> <usePalette>
 * Plays a Smacker movie from Movies\ over everything, with its sound; other sounds pause meanwhile.
 * A click anywhere stops it (it then finishes normally); the cursor is 1937 meanwhile.
 * restoreScene 1 (default): the scene's palette comes back afterwards; 0: the last frame stays on screen
 * (until the next scene starts). warnOnInterrupt 1 (default): a skip asks first (MovieAction::vf3: dialog 0x86,
 * Skip / Continue; the movie stands still meanwhile, like everything else under a dialog). Skip ends the movie as
 * if it had played out; the original then passes the click on again (MovieAction::vf5), which isn't copied. */
typedef struct {
    char file[128]; int x, y, usepal, restore, warn;
    Smk *s; int snd, frame; uint32_t t0, paused0;
    uint8_t savepal[768];
} Movie;

static int movie_init(Obj *o, int argc, const char **argv) {
    Movie *d = o->data;
    snprintf(d->file, sizeof d->file, "%s", arg_str(argc, argv, 0, ""));
    d->x = arg_int(argc, argv, 1, 0); d->y = arg_int(argc, argv, 2, 0);
    d->usepal = arg_int(argc, argv, 4, 1);
    d->restore = 1; d->warn = 1;
    return 0;
}

static void movie_stop(Obj *o, int finish) {
    Movie *d = o->data;
    if (d->s) {
        log_msg("movie: %s %s at frame %d", d->file, finish ? "ended" : "halted", d->frame);
        if (!d->restore) obj_set_backdrop(d->s->pixels, d->s->w, d->s->h, d->x, d->y);
        else if (d->usepal) obj_set_palette(d->savepal);
        snd_stop(d->snd); d->snd = 0;
        snd_resume_all();
        smk_close(d->s); d->s = NULL;
    }
    o->visible = 0; o->cursor = 0;
    if (finish) action_finish(o);
}

static void movie_start(Obj *o) {
    Movie *d = o->data;
    char path[1300];
    if (!find_file_ci(g_movie_dir, d->file, path, sizeof path) || !(d->s = smk_open(path))) {
        log_msg("MovieAction: can't play %s", d->file);
        action_finish(o);
        return;
    }
    if (d->usepal) memcpy(d->savepal, obj_palette(), 768);
    snd_pause_all();
    if (d->s->audio) d->snd = snd_play_pcm(d->s->audio, d->s->audio_bytes, d->s->audio_hz, d->s->audio_bits, d->s->audio_channels, 0, 256);
    log_msg("movie: %s (%d frames, %.0f ms each)", d->file, d->s->frames, d->s->ms_per_frame);
    d->t0 = obj_now; d->paused0 = obj_paused_ms; d->frame = 0;
    smk_decode(d->s, 0);
    obj_set_palette(d->s->pal);
    obj_raise(o);
    o->visible = 1; o->cursor = 1937;
}

static void movie_tick(Obj *o, uint32_t now) {
    Movie *d = o->data;
    if (!d->s || !o->act.running) return;
    int64_t ms = snd_pos_ms(d->snd);                    /* the picture follows the sound */
    if (ms < 0) ms = (int64_t)(now - d->t0) - (int64_t)(obj_paused_ms - d->paused0);   /* time under dialogs doesn't count */
    int target = (int)((double)ms / d->s->ms_per_frame);
    if (target >= d->s->frames) { movie_stop(o, 1); return; }
    while (d->frame < target && smk_decode(d->s, d->frame + 1) == 0) d->frame++;
    obj_set_palette(d->s->pal);
}

static void movie_draw(Obj *o, uint8_t *fb, const Clip *clip) {
    Movie *d = o->data;
    if (!d->s) return;
    for (int r = 0; r < d->s->h; r++) {
        int y = d->y + r; if (y < clip->y0 || y >= clip->y1) continue;
        int x0 = d->x, x1 = d->x + d->s->w, c0 = 0;
        if (x0 < clip->x0) { c0 = clip->x0 - x0; x0 = clip->x0; }
        if (x1 > clip->x1) x1 = clip->x1;
        if (x1 > x0) memcpy(fb + y * SCREEN_W + x0, d->s->pixels + r * d->s->w + c0, (size_t)(x1 - x0));
    }
}
static int movie_hit(Obj *o, int x, int y) { (void)x; (void)y; return ((Movie *)o->data)->s != NULL; }   /* a full-screen hot spot */
static void movie_mouse(Obj *o, int type, int x, int y) {
    (void)x; (void)y;
    if (type == EV_MOUSE_DOWN && ((Movie *)o->data)->s && action_can_interrupt(o)) movie_stop(o, 1);
}
static void movie_halt(Obj *o) { movie_stop(o, 0); }
static void movie_answer(void *ctx, int answer) {      /* callback_of_MovieAction_vf3 -> MovieAction::vf5 */
    Obj *o = obj_find_id((int)(intptr_t)ctx);
    if (o && ((Movie *)o->data)->s && answer == 1) movie_stop(o, 1);   /* Skip; Continue (2) plays on */
}
static int movie_can_interrupt(Obj *o) {
    Movie *d = o->data;
    if (!d->warn || !d->s) return 1;
    return dlg_open(DLG_MOVIE_SKIP, movie_answer, (void *)(intptr_t)o->id) < 0;   /* no dialog: skip as asked */
}
static void movie_fini(Obj *o) { Movie *d = o->data; if (d->s) { snd_stop(d->snd); snd_resume_all(); smk_close(d->s); d->s = NULL; } }
static int movie_set(Obj *o, const char *p, int argc, const char **argv, const char *v) {
    Movie *d = o->data; (void)argc; (void)argv;
    if (is(p, "restoreScene")) { d->restore = atoi(v); return 1; }
    if (is(p, "warnOnInterrupt")) { d->warn = atoi(v); return 1; }
    return 0;
}
static int movie_get(Obj *o, const char *p, int argc, const char **argv, char *out, int outsz) {
    Movie *d = o->data; (void)argc; (void)argv;
    if (is(p, "restoreScene")) { out_int(out, outsz, d->restore); return 1; }
    if (is(p, "warnOnInterrupt")) { out_int(out, outsz, d->warn); return 1; }
    return 0;
}
static const ActionOps MOVIE_OPS = { movie_start, movie_halt, movie_can_interrupt };
const ObjClass CLS_MovieAction = { "MovieAction", sizeof(Movie), movie_init, movie_fini, movie_set, movie_get, NULL, movie_draw,
                                   movie_hit, movie_mouse, NULL, movie_tick, &MOVIE_OPS };

/* ================================================================ StartNIBAction / EndNIBAction
 * Mark a no-interrupt block in the scene's queue: an interrupt that skips a StartNIBAction stops there and the
 * queue carries on normally from the action after it (part_of_StartNIBAction_vf5 sets the queue's +0x38). */
static void finish_now(Obj *o) { action_finish(o); }
static void nib_start_halt(Obj *o) { (void)o; if (g_scene_queue) g_scene_queue->barrier = 1; }
static const ActionOps NIB_START_OPS = { finish_now, nib_start_halt, NULL };
static const ActionOps NIB_END_OPS = { finish_now, NULL, NULL };
const ObjClass CLS_StartNIBAction = { "StartNIBAction", 0, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &NIB_START_OPS };
const ObjClass CLS_EndNIBAction = { "EndNIBAction", 0, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &NIB_END_OPS };

/* actions that only need to say "done": the resource ones (everything is in memory already) */
static const ActionOps INSTANT_OPS = { finish_now, NULL, NULL };
const ObjClass CLS_LoadResourceGroupAction = { "LoadResourceGroupAction", 0, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &INSTANT_OPS };
const ObjClass CLS_UnloadResourceGroupAction = { "UnloadResourceGroupAction", 0, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &INSTANT_OPS };
const ObjClass CLS_LoadResourceAction = { "LoadResourceAction", 0, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &INSTANT_OPS };
/* stand-in for action classes not written yet (obj_new uses it; the usage report lists them) */
const ObjClass CLS_StubAction = { "(stub action)", 0, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &INSTANT_OPS };

/* ================================================================ ActionQueue: addToBack "<variable>"; start runs them in turn */
typedef struct { ActionList q; } Queue;
static void queue_empty(void *ctx) { Obj *o = ctx; if (o->act.running) action_finish(o); }
static int queue_init(Obj *o, int argc, const char **argv) { (void)argc; (void)argv; Queue *d = o->data; d->q.on_empty = queue_empty; d->q.ctx = o; return 0; }
static void queue_fini(Obj *o) { aq_free(&((Queue *)o->data)->q); }
static int queue_play(Obj *o, const char *m, int argc, const char **argv, int sync) {
    Queue *d = o->data; (void)sync;
    if (is(m, "addToBack")) {
        const char *name = arg_str(argc, argv, 0, "");
        Obj *a = obj_by_name(name);
        if (!a) log_msg("ActionQueue: addToBack: no object \"%s\"", name);
        else aq_add(&d->q, a);
        return -1;
    }
    return 0;
}
static void queue_start(Obj *o) { aq_start(&((Queue *)o->data)->q); }
static void queue_halt(Obj *o) { aq_halt_all(&((Queue *)o->data)->q); }
static int queue_can_interrupt(Obj *o) { return aq_can_interrupt(&((Queue *)o->data)->q); }
static const ActionOps QUEUE_OPS = { queue_start, queue_halt, queue_can_interrupt };
const ObjClass CLS_ActionQueue = { "ActionQueue", sizeof(Queue), queue_init, queue_fini, NULL, NULL, queue_play, NULL, NULL, NULL, NULL, NULL, &QUEUE_OPS };

/* ================================================================ CompositeAction: add "<variable>"; start runs them together */
#define MAX_KIDS 64
typedef struct { Obj *kids[MAX_KIDS]; int n, pending; } Comp;
static void comp_child_done(void *ctx, Obj *a) {
    Obj *o = ctx; Comp *d = o->data; (void)a;
    if (d->pending > 0 && --d->pending == 0) action_finish(o);
}
static int comp_play(Obj *o, const char *m, int argc, const char **argv, int sync) {
    Comp *d = o->data; (void)sync;
    if (is(m, "add")) {
        const char *name = arg_str(argc, argv, 0, "");
        Obj *a = obj_by_name(name);
        if (!a) log_msg("CompositeAction: add: no object \"%s\"", name);
        else if (d->n < MAX_KIDS) d->kids[d->n++] = obj_clone(a);
        return -1;
    }
    return 0;
}
static void comp_start(Obj *o) {
    Comp *d = o->data;
    if (!d->n) { action_finish(o); return; }
    d->pending = d->n;
    for (int i = 0; i < d->n && o->act.running; i++) action_start(d->kids[i], o, comp_child_done);
}
static void comp_halt(Obj *o) {
    Comp *d = o->data;
    d->pending = 0;
    for (int i = 0; i < d->n; i++) if (d->kids[i]->act.running || !d->kids[i]->act.finished) action_halt(d->kids[i]);
}
static int comp_can_interrupt(Obj *o) {
    Comp *d = o->data;
    for (int i = 0; i < d->n; i++) if (!action_can_interrupt(d->kids[i])) return 0;
    return 1;
}
static void comp_fini(Obj *o) {
    Comp *d = o->data;
    for (int i = 0; i < d->n; i++) { if (d->kids[i]->act.ctx == o) { d->kids[i]->act.done = NULL; d->kids[i]->act.ctx = NULL; } obj_delete(d->kids[i]); }
    d->n = 0;
}
static const ActionOps COMP_OPS = { comp_start, comp_halt, comp_can_interrupt };
const ObjClass CLS_CompositeAction = { "CompositeAction", sizeof(Comp), NULL, comp_fini, NULL, NULL, comp_play, NULL, NULL, NULL, NULL, NULL, &COMP_OPS };

/* ================================================================ DelayAction <seconds> (an RAlarm inside) */
typedef struct { double secs; uint32_t due; } Delay;
static int delay_init(Obj *o, int argc, const char **argv) { ((Delay *)o->data)->secs = atof(arg_str(argc, argv, 0, "0")); return 0; }
static void delay_start(Obj *o) { Delay *d = o->data; d->due = obj_now + (uint32_t)(d->secs * 1000.0); }
static void delay_tick(Obj *o, uint32_t now) { Delay *d = o->data; if (o->act.running && (int32_t)(now - d->due) >= 0) action_finish(o); }
static const ActionOps DELAY_OPS = { delay_start, NULL, NULL };
const ObjClass CLS_DelayAction = { "DelayAction", sizeof(Delay), delay_init, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, delay_tick, &DELAY_OPS };

/* ================================================================ SoundAction <wave id>: plays it, done when it ends */
typedef struct { int id, handle; } SndAct;
static int sndact_init(Obj *o, int argc, const char **argv) { ((SndAct *)o->data)->id = arg_int(argc, argv, 0, 0); return 0; }
static void sndact_start(Obj *o) {
    SndAct *d = o->data;
    d->handle = snd_play((uint32_t)d->id, 0, 256);
    if (!d->handle) action_finish(o);
}
static void sndact_tick(Obj *o, uint32_t now) { (void)now; SndAct *d = o->data; if (o->act.running && !snd_playing(d->handle)) action_finish(o); }
static void sndact_halt(Obj *o) { SndAct *d = o->data; snd_stop(d->handle); d->handle = 0; }
static void sndact_fini(Obj *o) { sndact_halt(o); }
static const ActionOps SNDACT_OPS = { sndact_start, sndact_halt, NULL };
const ObjClass CLS_SoundAction = { "SoundAction", sizeof(SndAct), sndact_init, sndact_fini, NULL, NULL, NULL, NULL, NULL, NULL, NULL, sndact_tick, &SNDACT_OPS };
