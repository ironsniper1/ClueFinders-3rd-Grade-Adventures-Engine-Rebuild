/* Characters: RCharacter and the actions that drive one (CharacterAction, SpeechAction, SettledPoseAction,
 * SetHidePoseAction), and FidgetManager.
 * Rebuilt from 3rdadv32.exe.c (rchar.cpp): RCharacter's layer slots (uses_vtable_OMLink_94: 7 head, 8 body, 9 arms,
 * head and arms one z-step up), script_setHead / setBody / setArms / setAnim / hideSettled / animateSettled /
 * showPose / hidePose, the play state at +0x205 (0 settled, 3 fidget, 4 animation, 5 hidden: uses_Anim_name_not_found_2
 * refuses a fidget unless settled, an animation unhides), uses_finished_7 (end the activity, tell the waiting action),
 * script_CharacterAction / CharacterAction::vf6 / vf5, script_SpeechAction / SpeechAction::vf6 / vf5 (the speech's
 * LIPS, LIP3 and WAVE resources), Settled/SetHidePoseAction, script_FidgetManager / script_add / pause / resume.
 *
 * LIPS / LIP3 (lip sync, one each per speech WAVE): u8 1 | u8 1 | u16 ? | u16 n | n x { u16 value, u32 time },
 * big-endian, the n records evenly spaced over the sound (time = k x the sound's byte count). LIPS values pick the
 * head layer's picture (the mouth), LIP3 values the arms layer's (the gesture). */
#include "animplay.h"
#include "grp.h"
#include "snd.h"
#include "platform.h"
#include "common.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int is(const char *a, const char *b) { return str_ieq(a, b); }
static void out_int(char *out, int outsz, int v) { snprintf(out, (size_t)outsz, "%d", v); }

#define T_LIPS FOURCC('L', 'I', 'P', 'S')
#define T_LIP3 FOURCC('L', 'I', 'P', '3')
enum { ST_SETTLED = 0, ST_FIDGET = 3, ST_ANIM = 4, ST_HIDDEN = 5, ST_HOLD = 6 };

/* ================================================================ RCharacter <set aseq> <x> <y> <z>
 * The pose: the set picture with the body, head and arms layers on it. An animation (setAnim, then a
 * CharacterAction) replaces the pose while it plays; afterwards the pose comes back, or stays hidden for an
 * animation marked hideSettled. A speech moves the head (and arms) by its lip sync. Coordinates -1 -1: the
 * animation's own registration point; -2 -2: the character's position. */
typedef struct { int id, x, y, hide_settled, loaded; AnimPlayer p; } CAnim;
typedef struct {
    AnimPlayer set, head, body, arms; int has_set, has_head, has_body, has_arms;
    int x, y;
    int state, animate_settled, clickable;
    CAnim anims[64]; int nanims;
    CAnim *cur;
    void (*done)(void *ctx); void *ctx;     /* the action waiting on the character */
    /* speech */
    int spk, snd; int64_t dur;
    const uint8_t *lips, *lip3;
} Char;

extern const ObjClass CLS_RCharacter;
static Char *char_of(Obj *o) { return o && o->cls == &CLS_RCharacter ? o->data : NULL; }

static int char_init(Obj *o, int argc, const char **argv) {
    Char *d = o->data;
    d->clickable = 1;
    d->state = ST_HIDDEN;                   /* until showPose */
    obj_set_z(o, arg_int(argc, argv, 3, 0));
    d->has_set = ap_load(&d->set, (uint32_t)arg_int(argc, argv, 0, 0), arg_int(argc, argv, 1, -1), arg_int(argc, argv, 2, -1)) == 0;
    d->x = d->set.x; d->y = d->set.y;
    o->visible = 1;
    return d->has_set ? 0 : -1;
}
static void char_fini(Obj *o) {
    Char *d = o->data;
    if (d->spk) snd_stop(d->snd);
    ap_free(&d->set); ap_free(&d->head); ap_free(&d->body); ap_free(&d->arms);
    for (int i = 0; i < d->nanims; i++) if (d->anims[i].loaded) ap_free(&d->anims[i].p);
}

static void coords(Char *d, int *x, int *y) { if (*x == -2 || *y == -2) { *x = d->x; *y = d->y; } }

static CAnim *find_anim(Char *d, int id, int add) {
    for (int i = 0; i < d->nanims; i++) if (d->anims[i].id == id) return &d->anims[i];
    if (!add) return NULL;
    if (d->nanims == 64) { log_msg("RCharacter: too many animations"); return NULL; }
    CAnim *a = &d->anims[d->nanims++];
    memset(a, 0, sizeof *a);
    a->id = id; a->x = a->y = -1;
    return a;
}

static void stop_speech(Char *d) {
    if (!d->spk) return;
    snd_stop(d->snd);
    d->spk = 0; d->snd = 0; d->lips = d->lip3 = NULL;
    if (d->has_head) ap_show_pic(&d->head, 0);
    if (d->has_arms) ap_show_pic(&d->arms, 0);
}

static void show_settled(Char *d) {
    d->state = ST_SETTLED;
    if (d->animate_settled && d->has_set) ap_play(&d->set, 1, NULL, NULL);
}

/* ends what the character is doing: hide = stay hidden afterwards; the waiting action is told when tell */
static void char_settle(Char *d, int hide, int tell) {
    if (d->cur) { ap_stop(&d->cur->p); d->cur = NULL; }
    stop_speech(d);
    if (hide) { d->state = ST_HIDDEN; if (d->has_set) ap_stop(&d->set); }
    else show_settled(d);
    void (*done)(void *) = d->done; void *ctx = d->ctx;
    d->done = NULL; d->ctx = NULL;
    if (tell && done) done(ctx);            /* last: it may start the next thing on this character */
}
static void char_unlink(Char *d, void *ctx) { if (d->ctx == ctx) { d->done = NULL; d->ctx = NULL; } }

static void char_anim_done(void *ctx) {
    Obj *o = ctx; Char *d = o->data;
    int hide = d->cur && d->cur->hide_settled;
    d->cur = NULL;
    char_settle(d, hide, 1);
}

/* CharacterAction's start; returns 0 if nothing plays (the action is done at once) */
static int char_play_anim(Obj *o, int type, int id, const FrameSound *fs, int nfs, void (*done)(void *), void *ctx) {
    Char *d = o->data;
    if (type == 7) { if (d->state != ST_SETTLED || d->spk) return 0; }   /* fidgets only when idle */
    else if (d->state == ST_HIDDEN) d->state = ST_SETTLED;
    if (d->state != ST_SETTLED || d->spk) char_settle(d, 0, 1);
    CAnim *a = find_anim(d, id, 1);
    if (!a) return 0;
    if (!a->loaded) {
        int x = a->x, y = a->y; coords(d, &x, &y);
        if (ap_load(&a->p, (uint32_t)id, x, y) != 0) return 0;
        a->loaded = 1;
    }
    a->p.nfs = 0;
    for (int i = 0; i < nfs; i++) ap_add_frame_sound(&a->p, fs[i].step, fs[i].wave);
    if (d->has_set) ap_stop(&d->set);
    d->state = type == 7 ? ST_FIDGET : ST_ANIM;
    d->cur = a;
    d->done = done; d->ctx = ctx;
    ap_play(&a->p, 0, char_anim_done, o);
    return 1;
}

static int lips_value(const uint8_t *r, int64_t pos, int64_t dur) {
    if (!r || dur <= 0) return 0;
    int n = r[4] << 8 | r[5];
    if (n <= 0) return 0;
    int64_t k = pos * n / dur;
    if (k < 0) k = 0;
    if (k >= n) k = n - 1;
    const uint8_t *e = r + 6 + 6 * k;
    return e[0] << 8 | e[1];
}

/* SpeechAction's start; returns 0 if there's no sound */
static int char_speak(Obj *o, int id, void (*done)(void *), void *ctx) {
    Char *d = o->data;
    if (d->state == ST_FIDGET || d->state == ST_ANIM || d->spk) char_settle(d, d->state == ST_HIDDEN, 1);
    int h = snd_play((uint32_t)id, 0, 256);
    if (!h) return 0;
    const Res *l = grp_find(T_LIPS, (uint32_t)id), *l3 = grp_find(T_LIP3, (uint32_t)id);
    d->lips = l && l->size >= 6 && l->size >= 6u + 6u * (uint32_t)(l->data[4] << 8 | l->data[5]) ? l->data : NULL;
    d->lip3 = l3 && l3->size >= 6 && l3->size >= 6u + 6u * (uint32_t)(l3->data[4] << 8 | l3->data[5]) ? l3->data : NULL;
    d->dur = snd_length_ms((uint32_t)id);
    d->spk = 1; d->snd = h;
    log_msg("speech: %s says %d (%d ms%s)", o->clsname, id, (int)d->dur, d->lips ? ", lip sync" : "");
    d->done = done; d->ctx = ctx;
    return 1;
}

static void char_tick(Obj *o, uint32_t now) {
    Char *d = o->data;
    if (d->spk) {
        int64_t pos = snd_pos_ms(d->snd);
        if (pos < 0) {                      /* the speech has ended */
            stop_speech(d);
            void (*done)(void *) = d->done; void *ctx = d->ctx;
            d->done = NULL; d->ctx = NULL;
            if (done) done(ctx);
        } else {
            if (d->has_head) ap_show_pic(&d->head, lips_value(d->lips, pos, d->dur));
            if (d->has_arms && d->lip3) ap_show_pic(&d->arms, lips_value(d->lip3, pos, d->dur));
        }
    }
    if (d->cur) ap_tick(&d->cur->p, now);
    else if (d->state == ST_SETTLED && d->has_set) ap_tick(&d->set, now);
}

static void char_draw(Obj *o, uint8_t *fb, const Clip *clip) {
    Char *d = o->data;
    if (d->cur) { ap_draw(&d->cur->p, fb, clip); return; }
    if (d->state != ST_SETTLED) return;
    if (d->has_set) ap_draw(&d->set, fb, clip);
    if (d->has_body) ap_draw(&d->body, fb, clip);
    if (d->has_head) ap_draw(&d->head, fb, clip);
    if (d->has_arms) ap_draw(&d->arms, fb, clip);
}
static int char_hit(Obj *o, int x, int y) {
    Char *d = o->data;
    if (!d->clickable) return 0;
    if (d->cur) return ap_hit(&d->cur->p, x, y);
    if (d->state != ST_SETTLED) return 0;
    return (d->has_set && ap_hit(&d->set, x, y)) || (d->has_body && ap_hit(&d->body, x, y)) ||
           (d->has_head && ap_hit(&d->head, x, y)) || (d->has_arms && ap_hit(&d->arms, x, y));
}
/* The toolkit light (the original's play state 6, uses_Anim_name_not_found_3 / uses_vtable_OMLink_96): while a
 * treasure is carried, the character shows the light animation in place of the pose; afterwards the pose returns. */
void char_hold_anim(Obj *o, int id, int on) {
    Char *d = char_of(o);
    if (!d) return;
    if (!on) {
        if (d->state != ST_HOLD) return;
        if (d->cur) { ap_stop(&d->cur->p); d->cur = NULL; }
        show_settled(d);
        return;
    }
    if (d->state == ST_HOLD) return;
    if (d->state == ST_FIDGET) char_settle(d, 0, 1);
    else if (d->state != ST_SETTLED) return;
    CAnim *a = find_anim(d, id, 1);
    if (!a) return;
    if (!a->loaded) {
        int x = a->x, y = a->y; coords(d, &x, &y);
        if (ap_load(&a->p, (uint32_t)id, x, y) != 0) return;
        a->loaded = 1;
    }
    if (d->has_set) ap_stop(&d->set);
    d->state = ST_HOLD;
    d->cur = a;
    ap_play(&a->p, 1, NULL, NULL);
}
/* the same hold, but standing still on one picture (MMA3's head turned toward a carried tile: uses_rtl_matherr_2 shows
 * picture n with RAnimation vf150); id 0 ends the hold */
void char_hold_pic(Obj *o, int id, int pic) {
    Char *d = char_of(o);
    if (!d) return;
    if (!id) { char_hold_anim(o, 0, 0); return; }
    if (d->state != ST_HOLD) {
        if (d->state == ST_FIDGET) char_settle(d, 0, 1);
        else if (d->state != ST_SETTLED || d->spk) return;
        CAnim *a = find_anim(d, id, 1);
        if (!a) return;
        if (!a->loaded) {
            int x = a->x, y = a->y; coords(d, &x, &y);
            if (ap_load(&a->p, (uint32_t)id, x, y) != 0) return;
            a->loaded = 1;
        }
        if (d->has_set) ap_stop(&d->set);
        d->state = ST_HOLD;
        d->cur = a;
    }
    if (d->cur) ap_show_pic(&d->cur->p, pic);
}
static void rect_join(int r[4], int *have, AnimPlayer *p) {
    int q[4];
    if (p->step < 0 || !anim_res_step_rect(&p->r, 0, p->step, p->x, p->y, q)) return;
    if (!*have) { memcpy(r, q, sizeof q); *have = 1; return; }
    if (q[0] < r[0]) r[0] = q[0];
    if (q[1] < r[1]) r[1] = q[1];
    if (q[2] > r[2]) r[2] = q[2];
    if (q[3] > r[3]) r[3] = q[3];
}
/* the bounding box of what is drawn; 0 if nothing is */
int char_rect(Obj *o, int r[4]) {
    Char *d = char_of(o); int have = 0;
    if (!d) return 0;
    if (d->cur) { rect_join(r, &have, &d->cur->p); return have; }
    if (d->state != ST_SETTLED) return 0;
    if (d->has_set) rect_join(r, &have, &d->set);
    if (d->has_body) rect_join(r, &have, &d->body);
    if (d->has_head) rect_join(r, &have, &d->head);
    if (d->has_arms) rect_join(r, &have, &d->arms);
    return have;
}

static void char_mouse(Obj *o, int type, int x, int y) {
    if (type == EV_MOUSE_UP && char_hit(o, x, y) && scene_click_allowed()) obj_fire(o, "clicked");
}

static int set_layer(Char *d, AnimPlayer *p, int *has, int argc, const char **argv) {
    int x = arg_int(argc, argv, 1, -1), y = arg_int(argc, argv, 2, -1);
    coords(d, &x, &y);
    if (*has) ap_free(p);
    int id = arg_int(argc, argv, 0, 0);
    *has = id > 0 && ap_load(p, (uint32_t)id, x, y) == 0;   /* 0: no layer (the engine's own use, e.g. a mouth hidden) */
    return -1;
}
static int char_play(Obj *o, const char *m, int argc, const char **argv, int sync) {
    Char *d = o->data; (void)sync;
    if (is(m, "setHead")) return set_layer(d, &d->head, &d->has_head, argc, argv);
    if (is(m, "setBody")) return set_layer(d, &d->body, &d->has_body, argc, argv);
    if (is(m, "setArms")) return set_layer(d, &d->arms, &d->has_arms, argc, argv);
    if (is(m, "setAnim")) {
        CAnim *a = find_anim(d, arg_int(argc, argv, 0, 0), 1);
        int x = arg_int(argc, argv, 1, -1), y = arg_int(argc, argv, 2, -1);
        if (!a || a == d->cur) return -1;
        if (a->loaded && (a->x != x || a->y != y)) { ap_free(&a->p); a->loaded = 0; }
        a->x = x; a->y = y;
        return -1;
    }
    if (is(m, "hideSettled")) {
        CAnim *a = find_anim(d, arg_int(argc, argv, 0, 0), 1);
        if (a) a->hide_settled = arg_int(argc, argv, 1, 1) != 0;
        return -1;
    }
    if (is(m, "showPose")) {
        if (d->state != ST_SETTLED && d->state != ST_HIDDEN) char_settle(d, 0, 1);
        else if (d->state == ST_HIDDEN) show_settled(d);
        return -1;
    }
    if (is(m, "hidePose")) {
        if (d->state != ST_HIDDEN) char_settle(d, 1, 1);
        return -1;
    }
    return 0;
}
static int char_set(Obj *o, const char *p, int argc, const char **argv, const char *v) {
    Char *d = o->data; (void)argc; (void)argv;
    if (is(p, "clickable")) { d->clickable = atoi(v) != 0; return 1; }
    if (is(p, "cursor")) { o->cursor = atoi(v); return 1; }
    if (is(p, "zOrder")) { obj_set_z(o, atoi(v)); return 1; }
    if (is(p, "animateSettled")) {
        d->animate_settled = atoi(v) != 0;
        if (d->has_set && d->state == ST_SETTLED && !d->cur) { if (d->animate_settled) ap_play(&d->set, 1, NULL, NULL); else ap_show_pic(&d->set, 0); }
        return 1;
    }
    return 0;
}
static int char_get(Obj *o, const char *p, int argc, const char **argv, char *out, int outsz) {
    Char *d = o->data; (void)argc; (void)argv;
    if (is(p, "clickable")) { out_int(out, outsz, d->clickable); return 1; }
    if (is(p, "zOrder")) { out_int(out, outsz, o->z); return 1; }
    if (is(p, "animateSettled")) { out_int(out, outsz, d->animate_settled); return 1; }
    return 0;
}
const ObjClass CLS_RCharacter = { "RCharacter", sizeof(Char), char_init, char_fini, char_set, char_get, char_play, char_draw,
                                  char_hit, char_mouse, NULL, char_tick };

/* ================================================================ CharacterAction "<character>" <type> <anim id>
 * type 7 (fidgetAnim) or 8 (characterAnim): one play of an animation given to the character with setAnim.
 * Halting it (or never getting to run it) leaves the character settled. */
typedef struct { int ch, type, anim; FrameSound fs[8]; int nfs; int hide_on_halt; } CharAct;

static int ca_init(Obj *o, int argc, const char **argv) {
    CharAct *d = o->data;
    Obj *c = obj_by_name(arg_str(argc, argv, 0, ""));
    if (!char_of(c)) log_msg("%s: no character \"%s\"", o->clsname, arg_str(argc, argv, 0, ""));
    d->ch = c ? c->id : 0;
    d->type = arg_int(argc, argv, 1, 8);
    d->anim = arg_int(argc, argv, 2, 0);
    return 0;
}
static void ca_done(void *ctx) { action_finish((Obj *)ctx); }
static void ca_start(Obj *o) {
    CharAct *d = o->data;
    Obj *c = obj_find_id(d->ch);
    if (!char_of(c) || !char_play_anim(c, d->type, d->anim, d->fs, d->nfs, ca_done, o)) action_finish(o);
}
static void ca_halt(Obj *o) {
    CharAct *d = o->data;
    Obj *c = obj_find_id(d->ch); Char *cd = char_of(c);
    if (!cd) return;
    char_unlink(cd, o);
    if (d->type == 7 && cd->cur && cd->cur->id != d->anim) return;      /* someone else's fidget */
    CAnim *a = find_anim(cd, d->anim, 0);
    char_settle(cd, a && a->hide_settled, 0);
}
static void ca_fini(Obj *o) { CharAct *d = o->data; Char *cd = char_of(obj_find_id(d->ch)); if (cd) char_unlink(cd, o); }
static int ca_play(Obj *o, const char *m, int argc, const char **argv, int sync) {
    CharAct *d = o->data; (void)sync;
    if (is(m, "addFrameSound")) {
        if (d->nfs < 8) { d->fs[d->nfs].step = arg_int(argc, argv, 0, 0); d->fs[d->nfs].wave = arg_int(argc, argv, 1, 0); d->nfs++; }
        return -1;
    }
    return 0;
}
static const ActionOps CA_OPS = { ca_start, ca_halt, NULL };
const ObjClass CLS_CharacterAction = { "CharacterAction", sizeof(CharAct), ca_init, ca_fini, NULL, NULL, ca_play, NULL,
                                       NULL, NULL, NULL, NULL, &CA_OPS };

/* ================================================================ SpeechAction "<character>" <wave id> */
typedef struct { int ch, id, snd; } Speech;
static int sp_init(Obj *o, int argc, const char **argv) {
    Speech *d = o->data;
    Obj *c = obj_by_name(arg_str(argc, argv, 0, ""));
    if (!char_of(c) && strcmp(arg_str(argc, argv, 0, ""), "#0")) log_msg("SpeechAction: no character \"%s\"", arg_str(argc, argv, 0, ""));   /* #0: the radio' voice, on purpose */
    d->ch = c ? c->id : 0;
    d->id = arg_int(argc, argv, 1, 0);
    return 0;
}
static void sp_done(void *ctx) { action_finish((Obj *)ctx); }
static void sp_start(Obj *o) {
    Speech *d = o->data;
    Obj *c = obj_find_id(d->ch);
    if (char_of(c)) { if (!char_speak(c, d->id, sp_done, o)) action_finish(o); return; }
    d->snd = snd_play((uint32_t)d->id, 0, 256);         /* no character: just the voice */
    if (!d->snd) action_finish(o);
}
static void sp_tick(Obj *o, uint32_t now) { (void)now; Speech *d = o->data; if (d->snd && o->act.running && !snd_playing(d->snd)) { d->snd = 0; action_finish(o); } }
static void sp_halt(Obj *o) {
    Speech *d = o->data;
    if (d->snd) { snd_stop(d->snd); d->snd = 0; }
    Char *cd = char_of(obj_find_id(d->ch));
    if (cd && cd->ctx == o) { char_unlink(cd, o); stop_speech(cd); }
}
static void sp_fini(Obj *o) { sp_halt(o); }
static const ActionOps SP_OPS = { sp_start, sp_halt, NULL };
const ObjClass CLS_SpeechAction = { "SpeechAction", sizeof(Speech), sp_init, sp_fini, NULL, NULL, NULL, NULL,
                                    NULL, NULL, NULL, sp_tick, &SP_OPS };

/* ================================================================ SettledPoseAction / SetHidePoseAction "<character>" */
typedef struct { int ch; } Pose;
static int pose_init(Obj *o, int argc, const char **argv) {
    Obj *c = obj_by_name(arg_str(argc, argv, 0, ""));
    ((Pose *)o->data)->ch = c ? c->id : 0;
    return 0;
}
static void settled_apply(Obj *o) { Char *cd = char_of(obj_find_id(((Pose *)o->data)->ch)); if (cd) char_settle(cd, 0, 1); }
static void hide_apply(Obj *o) { Char *cd = char_of(obj_find_id(((Pose *)o->data)->ch)); if (cd) char_settle(cd, 1, 1); }
static void settled_start(Obj *o) { settled_apply(o); action_finish(o); }
static void hide_start(Obj *o) { hide_apply(o); action_finish(o); }
static const ActionOps SETTLED_OPS = { settled_start, settled_apply, NULL }, HIDE_OPS = { hide_start, hide_apply, NULL };
const ObjClass CLS_SettledPoseAction = { "SettledPoseAction", sizeof(Pose), pose_init, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &SETTLED_OPS };
const ObjClass CLS_SetHidePoseAction = { "SetHidePoseAction", sizeof(Pose), pose_init, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &HIDE_OPS };

/* ================================================================ FidgetManager
 * add "<action>" <seconds>; start; pause; resume. While running it starts its actions in turn, the order they were added,
 * each after its own <seconds> (an RAlarm: uses_vtable_OMLink_44, the index at +0x4c going round). They are fidget
 * CharacterActions, which do nothing unless the character is idle. */
typedef struct { Obj *a; int secs; } Fid;
typedef struct { Fid f[16]; int n, started, paused, next, turn; Obj *cur; uint32_t due; } Fidg;

static void fid_schedule(Fidg *d) {
    if (!d->n) return;
    d->next = d->turn++ % d->n;
    int ms = d->f[d->next].secs * 1000;
    if (ms <= 0) ms = 1000;
    d->due = obj_now + (uint32_t)ms;
}
static void fid_done(void *ctx, Obj *a) {
    (void)a; Obj *o = ctx; Fidg *d = o->data;
    d->cur = NULL;
    fid_schedule(d);
}
static void fid_tick(Obj *o, uint32_t now) {
    Fidg *d = o->data;
    if (!d->started || d->paused || d->cur || !d->n || (int32_t)(now - d->due) < 0) return;
    Obj *a = d->f[d->next].a;
    if (a->act.running) { fid_schedule(d); return; }
    d->cur = a;
    action_start(a, o, fid_done);
}
static int fid_play(Obj *o, const char *m, int argc, const char **argv, int sync) {
    Fidg *d = o->data; (void)sync;
    if (is(m, "add")) {
        Obj *a = obj_by_name(arg_str(argc, argv, 0, ""));
        if (a && d->n < 16) { d->f[d->n].a = obj_clone(a); d->f[d->n].secs = arg_int(argc, argv, 1, 10); d->n++; }
        return -1;
    }
    if (is(m, "start")) { d->started = 1; d->paused = 0; if (!d->cur) fid_schedule(d); return -1; }
    if (is(m, "pause")) { d->paused = 1; return -1; }
    if (is(m, "resume")) { if (d->paused) { d->paused = 0; if (!d->cur) fid_schedule(d); } return -1; }
    return 0;
}
static void fid_fini(Obj *o) {
    Fidg *d = o->data;
    if (d->cur) { Obj *a = d->cur; d->cur = NULL; if (a->act.ctx == o) action_halt(a); }
    for (int i = 0; i < d->n; i++) obj_delete(d->f[i].a);
    d->n = 0;
}
const ObjClass CLS_FidgetManager = { "FidgetManager", sizeof(Fidg), NULL, fid_fini, NULL, NULL, fid_play, NULL,
                                     NULL, NULL, NULL, fid_tick };
