/* Animations on the scene: the shared player (animplay.h) and the classes
 * RAnimation, RAmbientAnim, RCHotSpot, AnimAction, PlayAnimAction, ShowAnimAction, HideAnimAction,
 * ShowHotSpotAction, HideHotSpotAction.
 * Rebuilt from 3rdadv32.exe.c: OMAnimation::Play / vf61 (stepping, loop, settle points, frame sounds),
 * script_RAmbientAnim + RAmbientAnim::vf78/vf79 + uses_vtable_OMLink_35 (the replay alarm), script_showBetweenPlays,
 * script_RCHotSpot, script_AnimAction / AnimAction::vf6 / vf5, script_PlayAnimAction / PlayAnimAction::vf6 / vf5,
 * script_ShowAnimAction, script_HideAnimAction, Show/HideHotSpotAction::vf6 / vf5. */
#include "animplay.h"
#include "snd.h"
#include "world.h"
#include "platform.h"
#include "common.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int is(const char *a, const char *b) { return str_ieq(a, b); }
static void out_int(char *out, int outsz, int v) { snprintf(out, (size_t)outsz, "%d", v); }

/* ================================================================ the player */
static AseqSeq *seq0(AnimPlayer *p) { return p->r.ok && p->r.a.nseqs ? &p->r.a.seqs[0] : NULL; }

int ap_load(AnimPlayer *p, uint32_t id, int x, int y) {
    memset(p, 0, sizeof *p);
    p->step = -1;
    if (anim_res_load(&p->r, id) != 0) return -1;
    AseqSeq *s = seq0(p);
    p->x = (x < 0 || x == AO_COORDS) && s ? s->rx : x;
    p->y = (y < 0 || y == AO_COORDS) && s ? s->ry : y;
    p->ms = p->r.a.fps > 0 ? 1000 / p->r.a.fps : 125;
    ap_show_pic(p, 0);
    return 0;
}
void ap_free(AnimPlayer *p) { anim_res_free(&p->r); p->playing = 0; p->done = NULL; }

int ap_npics(const AnimPlayer *p) {
    if (!p->r.ok || !p->r.a.nseqs) return 0;
    const AseqSeq *s = &p->r.a.seqs[0]; int n = 0;
    for (int i = 0; i < s->nsteps; i++) if (s->steps[i].cel >= 0) n++;
    return n;
}
void ap_show_pic(AnimPlayer *p, int n) {
    AseqSeq *s = seq0(p);
    p->playing = 0;
    if (!s) return;
    int found = -1;
    for (int i = 0; i < s->nsteps; i++) if (s->steps[i].cel >= 0) { found = i; if (n-- == 0) break; }
    p->step = found;
}

static void frame_sounds(AnimPlayer *p, int step) {
    for (int i = 0; i < p->nfs; i++) if (p->fs[i].step == step) snd_play((uint32_t)p->fs[i].wave, 0, 256);
}

/* the play has reached its end: stop and tell the owner (which may free or restart the player) */
static void finish(AnimPlayer *p) {
    p->playing = 0;
    void (*done)(void *) = p->done; void *ctx = p->ctx;
    p->done = NULL; p->ctx = NULL;
    if (done) done(ctx);
}

/* goes to the next picture; returns 0 when the play ended */
static int advance(AnimPlayer *p) {
    AseqSeq *s = seq0(p);
    if (!s) { finish(p); return 0; }
    int k = p->shown ? p->step + 1 : 0;
    for (int guard = 0; guard < 2 * s->nsteps + 4; guard++) {
        if (k >= s->nsteps) { finish(p); return 0; }
        const AseqStep *st = &s->steps[k];
        if (st->cel >= 0 && st->cel < p->r.a.ncels) {
            p->step = k; p->shown = 1;
            frame_sounds(p, k);
            return 1;
        }
        switch (st->cel) {
        case -1: finish(p); return 0;                                   /* end */
        case -2:                                                        /* loop */
            if (!p->continuous && p->shown) { finish(p); return 0; }
            k = 0; continue;
        case -4:                                                        /* the settle point */
            if (p->shown && !p->continuous) { finish(p); return 0; }
            k++; continue;
        case -101: snd_play(st->extra, 0, 256); k++; continue;          /* a sound */
        default:
            if (st->cel <= -500) obj_count("anim", "script event", NULL);
            k++; continue;
        }
    }
    finish(p);
    return 0;
}

void ap_play(AnimPlayer *p, int continuous, void (*done)(void *ctx), void *ctx) {
    p->done = done; p->ctx = ctx;
    p->continuous = continuous;
    p->playing = 1; p->shown = 0;
    p->next = obj_now + (uint32_t)p->ms;
    advance(p);
}
void ap_stop(AnimPlayer *p) { p->playing = 0; p->done = NULL; p->ctx = NULL; }

void ap_tick(AnimPlayer *p, uint32_t now) {
    for (int n = 0; p->playing && (int32_t)(now - p->next) >= 0 && n < 8; n++) {
        p->next += (uint32_t)p->ms;
        if (!advance(p)) return;
    }
    if (p->playing && (int32_t)(now - p->next) >= 0) p->next = now + (uint32_t)p->ms;   /* fell far behind */
}

void ap_draw(AnimPlayer *p, uint8_t *fb, const Clip *clip) { if (p->step >= 0) anim_res_draw_step(&p->r, fb, clip, 0, p->step, p->x, p->y); }

int ap_hit(AnimPlayer *p, int x, int y) {
    int r[4];
    if (p->step < 0 || !anim_res_step_rect(&p->r, 0, p->step, p->x, p->y, r)) return 0;
    return x >= r[0] && x < r[2] && y >= r[1] && y < r[3];
}

void ap_add_frame_sound(AnimPlayer *p, int step, int wave) {
    if (p->nfs < 16) { p->fs[p->nfs].step = step; p->fs[p->nfs].wave = wave; p->nfs++; }
}

/* ================================================================ RAnimation <aseq> <x> <y> <z>
 * Hidden until "show"; then it rests on its first picture. clickable (default 1): "clicked" on a click.
 * RAmbientAnim <aseq> <x> <y> <z> <interval s> <sound>: "start" / "show" plays it: over and over (interval 0), or once
 * every interval seconds (with the sound, if any), hidden in between unless showBetweenPlays is 1. */
typedef struct {
    AnimPlayer p; int clickable;
    int ambient, interval, between, running, off, amb_sfx; uint32_t due;
    void (*done)(void *ctx); void *ctx;     /* a PlayAnimAction waiting for the play to end */
} Anim;

extern const ObjClass CLS_RAnimation, CLS_RAmbientAnim, CLS_RCHotSpot;
static int is_anim(Obj *o) { return o && (o->cls == &CLS_RAnimation || o->cls == &CLS_RAmbientAnim); }

static int anim_init(Obj *o, int argc, const char **argv) {
    Anim *d = o->data;
    d->clickable = 1;
    obj_set_z(o, arg_int(argc, argv, 3, 0));
    return ap_load(&d->p, (uint32_t)arg_int(argc, argv, 0, 0), arg_int(argc, argv, 1, -1), arg_int(argc, argv, 2, -1));
}
static void anim_fini(Obj *o) { ap_free(&((Anim *)o->data)->p); }
static void anim_tick(Obj *o, uint32_t now) { ap_tick(&((Anim *)o->data)->p, now); }
static void anim_draw(Obj *o, uint8_t *fb, const Clip *clip) { ap_draw(&((Anim *)o->data)->p, fb, clip); }
static int anim_hit(Obj *o, int x, int y) { Anim *d = o->data; return d->clickable && ap_hit(&d->p, x, y); }
static void anim_mouse(Obj *o, int type, int x, int y) {
    if (type == EV_MOUSE_UP && anim_hit(o, x, y) && scene_click_allowed()) obj_fire(o, "clicked");
}
static int anim_set(Obj *o, const char *p, int argc, const char **argv, const char *v) {
    Anim *d = o->data; (void)argc; (void)argv;
    if (is(p, "clickable")) { d->clickable = atoi(v) != 0; return 1; }
    if (is(p, "cursor")) { o->cursor = atoi(v); return 1; }
    if (is(p, "zOrder")) { obj_set_z(o, atoi(v)); return 1; }
    if (is(p, "showBetweenPlays")) { d->between = atoi(v) != 0; if (d->running && !d->p.playing) o->visible = d->between; return 1; }
    return 0;
}
static int anim_get(Obj *o, const char *p, int argc, const char **argv, char *out, int outsz) {
    Anim *d = o->data; (void)argc; (void)argv;
    if (is(p, "clickable")) { out_int(out, outsz, d->clickable); return 1; }
    if (is(p, "zOrder")) { out_int(out, outsz, o->z); return 1; }
    if (is(p, "showBetweenPlays")) { out_int(out, outsz, d->between); return 1; }
    return 0;
}

/* a play for a PlayAnimAction */
static void anim_play_done(void *ctx) {
    Obj *o = ctx; Anim *d = o->data;
    void (*done)(void *) = d->done; void *c = d->ctx;
    d->done = NULL; d->ctx = NULL;
    if (done) done(c);
}
static void anim_play_once(Obj *o, void (*done)(void *), void *ctx) {
    Anim *d = o->data;
    d->running = 0;
    d->done = done; d->ctx = ctx;
    o->visible = 1;
    ap_play(&d->p, 0, anim_play_done, o);
}
static void anim_cancel(Obj *o, void *ctx) {    /* the waiting action goes away */
    Anim *d = o->data;
    if (d->ctx == ctx) { d->done = NULL; d->ctx = NULL; ap_stop(&d->p); }
}

static int anim_play(Obj *o, const char *m, int argc, const char **argv, int sync) {
    Anim *d = o->data; (void)sync;
    if (is(m, "show")) { o->visible = 1; return -1; }
    if (is(m, "hide")) { o->visible = 0; ap_stop(&d->p); return -1; }
    if (is(m, "addFrameSound")) { ap_add_frame_sound(&d->p, arg_int(argc, argv, 0, 0), arg_int(argc, argv, 1, 0)); return -1; }
    return 0;
}
const ObjClass CLS_RAnimation = { "RAnimation", sizeof(Anim), anim_init, anim_fini, anim_set, anim_get, anim_play, anim_draw,
                                  anim_hit, anim_mouse, NULL, anim_tick };

/* The player's "background animations OFF" setting (record 0x68, set on the LapTrap's settings page): ambient
 * animations stay still on their current picture and don't replay (uses_script_stop_4 + uses_OMAnimation_Pause);
 * turning it back on restarts them (uses_vtable_OMLink_126 / 34). Each ambient notices a change on its next tick. */
static int ambients_off(void) { return rec_i16(REC_ANIMS_OFF) != 0; }

static void amb_played(void *ctx);
static void amb_go(Obj *o) {
    Anim *d = o->data;
    o->visible = 1;
    if (d->interval <= 0) ap_play(&d->p, 1, NULL, NULL);
    else { ap_play(&d->p, 0, amb_played, o); if (d->amb_sfx > 0) snd_play((uint32_t)d->amb_sfx, 0, 256); }   /* its RSound (+0x1e1) with each play */
}
static void amb_played(void *ctx) {
    Obj *o = ctx; Anim *d = o->data;
    if (!d->between) o->visible = 0;
    d->due = obj_now + (uint32_t)d->interval * 1000u;
}
static int amb_init(Obj *o, int argc, const char **argv) {
    Anim *d = o->data;
    int r = anim_init(o, argc, argv);
    d->ambient = 1;
    d->interval = arg_int(argc, argv, 4, 0);
    d->amb_sfx = arg_int(argc, argv, 5, 0);
    return r;
}
static int amb_play(Obj *o, const char *m, int argc, const char **argv, int sync) {
    Anim *d = o->data; (void)argc; (void)argv; (void)sync;
    if (is(m, "start") || is(m, "show")) {
        if (!d->running) {
            d->running = 1;
            d->off = ambients_off();
            if (d->off) o->visible = 1; else amb_go(o);
        }
        return -1;
    }
    if (is(m, "hide") || is(m, "stop")) { d->running = 0; ap_stop(&d->p); o->visible = 0; return -1; }
    return anim_play(o, m, argc, argv, sync);
}
static void amb_tick(Obj *o, uint32_t now) {
    Anim *d = o->data;
    int off = ambients_off();
    if (off != d->off) {
        d->off = off;
        if (off) ap_stop(&d->p);
        else if (d->running) amb_go(o);
    }
    if (d->off) return;
    ap_tick(&d->p, now);
    if (d->running && d->interval > 0 && !d->p.playing && (int32_t)(now - d->due) >= 0) amb_go(o);
}
const ObjClass CLS_RAmbientAnim = { "RAmbientAnim", sizeof(Anim), amb_init, anim_fini, anim_set, anim_get, amb_play, anim_draw,
                                    anim_hit, anim_mouse, NULL, amb_tick };

/* ================================================================ RCHotSpot <x1> <y1> <x2> <y2> [z]
 * An invisible clickable rectangle (corners included): "hit" on a click. Shown when made. */
typedef struct { int x1, y1, x2, y2; } Spot;
static int spot_init(Obj *o, int argc, const char **argv) {
    Spot *d = o->data;
    d->x1 = arg_int(argc, argv, 0, 0); d->y1 = arg_int(argc, argv, 1, 0);
    d->x2 = arg_int(argc, argv, 2, 0); d->y2 = arg_int(argc, argv, 3, 0);
    if (argc > 4) obj_set_z(o, atoi(argv[4]));
    o->visible = 1;
    return 0;
}
static int spot_hit(Obj *o, int x, int y) { Spot *d = o->data; return x >= d->x1 && x <= d->x2 && y >= d->y1 && y <= d->y2; }
static void spot_mouse(Obj *o, int type, int x, int y) {
    if (type == EV_MOUSE_UP && spot_hit(o, x, y) && scene_click_allowed()) obj_fire(o, "hit");
}
static int spot_set(Obj *o, const char *p, int argc, const char **argv, const char *v) {
    (void)argc; (void)argv;
    if (is(p, "cursor")) { o->cursor = atoi(v); return 1; }
    if (is(p, "zOrder")) { obj_set_z(o, atoi(v)); return 1; }
    return 0;
}
static int spot_get(Obj *o, const char *p, int argc, const char **argv, char *out, int outsz) {
    (void)argc; (void)argv;
    if (is(p, "zOrder")) { out_int(out, outsz, o->z); return 1; }
    return 0;
}
static int spot_play(Obj *o, const char *m, int argc, const char **argv, int sync) {
    (void)argc; (void)argv; (void)sync;
    if (is(m, "show")) { o->visible = 1; return -1; }
    if (is(m, "hide")) { o->visible = 0; return -1; }
    return 0;
}
const ObjClass CLS_RCHotSpot = { "RCHotSpot", sizeof(Spot), spot_init, NULL, spot_set, spot_get, spot_play, NULL,
                                 spot_hit, spot_mouse, NULL, NULL };

/* ================================================================ AnimAction <aseq> <x> <y> <z> <wave id>
 * Shows an animation for one play (with its sound), then takes it away. */
typedef struct { AnimPlayer p; int ok, sfx, snd; } AnimAct;
static int aa_init(Obj *o, int argc, const char **argv) {
    AnimAct *d = o->data;
    obj_set_z(o, arg_int(argc, argv, 3, 0));
    d->sfx = arg_int(argc, argv, 4, 0);
    d->ok = ap_load(&d->p, (uint32_t)arg_int(argc, argv, 0, 0), arg_int(argc, argv, 1, -1), arg_int(argc, argv, 2, -1)) == 0;
    return 0;
}
static void aa_fini(Obj *o) { AnimAct *d = o->data; if (d->ok) ap_free(&d->p); }
static void aa_done(void *ctx) { Obj *o = ctx; o->visible = 0; action_finish(o); }
static void aa_start(Obj *o) {
    AnimAct *d = o->data;
    if (d->sfx > 0) d->snd = snd_play((uint32_t)d->sfx, 0, 256);
    if (!d->ok) { action_finish(o); return; }
    o->visible = 1;
    ap_play(&d->p, 0, aa_done, o);
}
static void aa_halt(Obj *o) { AnimAct *d = o->data; ap_stop(&d->p); o->visible = 0; snd_stop(d->snd); d->snd = 0; }
static void aa_tick(Obj *o, uint32_t now) { AnimAct *d = o->data; if (o->act.running) ap_tick(&d->p, now); }
static void aa_draw(Obj *o, uint8_t *fb, const Clip *clip) { ap_draw(&((AnimAct *)o->data)->p, fb, clip); }
static int aa_play(Obj *o, const char *m, int argc, const char **argv, int sync) {
    AnimAct *d = o->data; (void)sync;
    if (is(m, "addFrameSound")) { ap_add_frame_sound(&d->p, arg_int(argc, argv, 0, 0), arg_int(argc, argv, 1, 0)); return -1; }
    return 0;
}
static const ActionOps AA_OPS = { aa_start, aa_halt, NULL };
const ObjClass CLS_AnimAction = { "AnimAction", sizeof(AnimAct), aa_init, aa_fini, NULL, NULL, aa_play, aa_draw,
                                  NULL, NULL, NULL, aa_tick, &AA_OPS };

/* ================================================================ actions on a named object
 * PlayAnimAction "<anim>" <?> <?>: one play of an RAnimation. Show/HideAnimAction "<anim>", Show/HideHotSpotAction
 * "<spot>": done at once (their halt does the same, so an interrupted queue still leaves things right). */
typedef struct { int target; } Named;
static int named_init(Obj *o, int argc, const char **argv) {
    Named *d = o->data;
    Obj *t = obj_by_name(arg_str(argc, argv, 0, ""));
    if (!t) log_msg("%s: no object \"%s\"", o->clsname, arg_str(argc, argv, 0, ""));
    d->target = t ? t->id : 0;
    return 0;
}
static Obj *target(Obj *o) { return obj_find_id(((Named *)o->data)->target); }

static void pa_done(void *ctx) { action_finish((Obj *)ctx); }
static void pa_start(Obj *o) {
    Obj *t = target(o);
    if (!is_anim(t)) { action_finish(o); return; }
    anim_play_once(t, pa_done, o);
}
static void pa_halt(Obj *o) { Obj *t = target(o); if (is_anim(t)) anim_cancel(t, o); }
static void pa_fini(Obj *o) { pa_halt(o); }
static const ActionOps PA_OPS = { pa_start, pa_halt, NULL };
const ObjClass CLS_PlayAnimAction = { "PlayAnimAction", sizeof(Named), named_init, pa_fini, NULL, NULL, NULL, NULL,
                                      NULL, NULL, NULL, NULL, &PA_OPS };

static void show_target(Obj *o, int vis, int want_spot) {
    Obj *t = target(o);
    if (t && (want_spot ? t->cls == &CLS_RCHotSpot : is_anim(t))) t->visible = vis;
}
static void sa_apply(Obj *o) { show_target(o, 1, 0); }
static void ha_apply(Obj *o) { show_target(o, 0, 0); }
static void ss_apply(Obj *o) { show_target(o, 1, 1); }
static void hs_apply(Obj *o) { show_target(o, 0, 1); }
static void sa_start(Obj *o) { sa_apply(o); action_finish(o); }
static void ha_start(Obj *o) { ha_apply(o); action_finish(o); }
static void ss_start(Obj *o) { ss_apply(o); action_finish(o); }
static void hs_start(Obj *o) { hs_apply(o); action_finish(o); }
static const ActionOps SA_OPS = { sa_start, sa_apply, NULL }, HA_OPS = { ha_start, ha_apply, NULL },
                       SS_OPS = { ss_start, ss_apply, NULL }, HS_OPS = { hs_start, hs_apply, NULL };
const ObjClass CLS_ShowAnimAction = { "ShowAnimAction", sizeof(Named), named_init, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &SA_OPS };
const ObjClass CLS_HideAnimAction = { "HideAnimAction", sizeof(Named), named_init, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &HA_OPS };
const ObjClass CLS_ShowHotSpotAction = { "ShowHotSpotAction", sizeof(Named), named_init, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &SS_OPS };
const ObjClass CLS_HideHotSpotAction = { "HideHotSpotAction", sizeof(Named), named_init, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &HS_OPS };
