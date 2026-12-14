/* Building blocks for the exe-built scenes (see mg.h). */
#include "mg.h"
#include "common.h"
#include "platform.h"
#include "grp.h"
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void ref(char *buf, size_t n, Obj *o) { snprintf(buf, n, "#%d", o ? o->id : 0); }

/* ================================================================ _MGSprite */
typedef struct {
    AnimPlayer p; int ok;
    MGDraw draw; void *dctx;
    MGClick click; void *cctx; int rect[4], use_rect;
    MGClick press; void *pctx;
    MGClick drag, release; void *rctx;          /* while it has the mouse after a press */
    int (*hitfn)(void *ctx, int x, int y); void *hctx;
    uint8_t remap[256]; int has_remap;
} Sprite;

extern const ObjClass CLS_MGSprite, CLS_MGAct;
static Sprite *spr(Obj *o) { return o && o->cls == &CLS_MGSprite ? o->data : NULL; }

static void sp_fini(Obj *o) { Sprite *d = o->data; if (d->ok) ap_free(&d->p); }
static void sp_tick(Obj *o, uint32_t now) { Sprite *d = o->data; if (d->ok) ap_tick(&d->p, now); }
static void sp_draw(Obj *o, uint8_t *fb, const Clip *clip) {
    Sprite *d = o->data;
    if (d->ok) {
        const uint8_t *was = cel_remap;
        if (d->has_remap) cel_remap = d->remap;
        ap_draw(&d->p, fb, clip);
        cel_remap = was;
    }
    if (d->draw) d->draw(d->dctx, o, fb, clip);
}
static int sp_hit(Obj *o, int x, int y) {
    Sprite *d = o->data;
    if (!d->click && !d->press) return 0;
    if (d->hitfn) return d->hitfn(d->hctx, x, y);
    if (d->use_rect) return x >= d->rect[0] && x < d->rect[2] && y >= d->rect[1] && y < d->rect[3];
    return d->ok && ap_hit(&d->p, x, y);
}
static void sp_mouse(Obj *o, int type, int x, int y) {
    Sprite *d = o->data;
    if (type == EV_MOUSE_UP && d->click && sp_hit(o, x, y)) d->click(d->cctx, o, x, y);
    if (type == EV_MOUSE_DOWN && d->press && sp_hit(o, x, y)) d->press(d->pctx, o, x, y);
    if (type == EV_MOUSE_MOVE && d->drag) d->drag(d->rctx, o, x, y);
    if (type == EV_MOUSE_UP && d->release) d->release(d->rctx, o, x, y);
}
const ObjClass CLS_MGSprite = { "_MGSprite", sizeof(Sprite), NULL, sp_fini, NULL, NULL, NULL, sp_draw, sp_hit, sp_mouse, NULL, sp_tick };

Obj *mg_sprite(int aseq, int x, int y, int z) {
    Obj *o = obj_new("_MGSprite", 0, NULL);
    if (!o) return NULL;
    Sprite *d = o->data;
    d->ok = aseq > 0 && ap_load(&d->p, (uint32_t)aseq, x, y) == 0;
    if (aseq > 0 && !d->ok) log_msg("mini-game: ASEQ %d not found", aseq);
    obj_set_z(o, z);
    o->visible = 0;
    return o;
}
Obj *mg_canvas(MGDraw draw, void *ctx, int z) {
    Obj *o = mg_sprite(0, 0, 0, z);
    if (!o) return NULL;
    Sprite *d = o->data;
    d->draw = draw; d->dctx = ctx;
    o->visible = 1;
    return o;
}
AnimPlayer *mg_ap(Obj *s) { Sprite *d = spr(s); return d && d->ok ? &d->p : NULL; }
void mg_on_click(Obj *s, MGClick fn, void *ctx, const int *rect) {
    Sprite *d = spr(s);
    if (!d) return;
    d->click = fn; d->cctx = ctx;
    d->use_rect = rect != NULL;
    if (rect) memcpy(d->rect, rect, sizeof d->rect);
}
void mg_on_press(Obj *s, MGClick fn, void *ctx) { Sprite *d = spr(s); if (d) { d->press = fn; d->pctx = ctx; } }
void mg_on_drag(Obj *s, MGClick drag, MGClick release, void *ctx) { Sprite *d = spr(s); if (d) { d->drag = drag; d->release = release; d->rctx = ctx; } }
void mg_on_hit(Obj *s, int (*fn)(void *ctx, int x, int y), void *ctx) { Sprite *d = spr(s); if (d) { d->hitfn = fn; d->hctx = ctx; } }
void mg_remap(Obj *s, const uint8_t *pairs, int n) {
    Sprite *d = spr(s);
    if (!d) return;
    for (int i = 0; i < 256; i++) d->remap[i] = (uint8_t)i;
    for (int i = n - 1; i >= 0; i--) d->remap[pairs[2 * i]] = pairs[2 * i + 1];   /* the first pair for a colour wins */
    d->has_remap = n > 0;
}
void mg_show(Obj *s, int on) { if (s) s->visible = on; }
void mg_pic(Obj *s, int n) { AnimPlayer *p = mg_ap(s); if (p) ap_show_pic(p, n); if (s) s->visible = 1; }
int mg_npics(Obj *s) { AnimPlayer *p = mg_ap(s); return p ? ap_npics(p) : 0; }
void mg_place(Obj *s, int x, int y) { AnimPlayer *p = mg_ap(s); if (p) { p->x = x; p->y = y; } }
void mg_center(Obj *s, int cx, int cy, int pic) {
    AnimPlayer *p = mg_ap(s);
    if (!p || !p->r.ok || !p->r.a.nseqs) return;
    AseqSeq *q = &p->r.a.seqs[0];
    int k = 0;
    for (int i = 0; i < q->nsteps; i++) {
        if (q->steps[i].cel < 0) continue;
        if (k++ < pic) continue;
        int r[4];
        if (!anim_res_step_rect(&p->r, 0, i, 0, 0, r)) return;
        p->x = cx - (r[0] + r[2]) / 2; p->y = cy - (r[1] + r[3]) / 2;
        return;
    }
}
void mg_play(Obj *s, void (*done)(void *), void *ctx) {
    AnimPlayer *p = mg_ap(s);
    if (!p) { if (done) done(ctx); return; }
    s->visible = 1;
    ap_play(p, 0, done, ctx);
}
int mg_rect(Obj *s, int r[4]) {
    AnimPlayer *p = mg_ap(s);
    return p && p->step >= 0 && anim_res_step_rect(&p->r, 0, p->step, p->x, p->y, r);
}

/* ================================================================ _MGAct */
typedef struct { MGStart start; MGFn halt, now; void *ctx; Obj *wrap; int noint; } Act;

static void wrap_done(void *ctx, Obj *a) { (void)a; mg_finish((Obj *)ctx); }
static void act_start(Obj *o) {
    Act *d = o->data;
    if (d->wrap) { action_start(d->wrap, o, wrap_done); return; }
    if (d->now) { MGFn f = d->now; d->now = NULL; f(d->ctx); mg_finish(o); return; }
    if (d->start) d->start(d->ctx, o);
    else mg_finish(o);
}
static void act_halt(Obj *o) {
    Act *d = o->data;
    if (d->wrap) { if (d->wrap->act.running || !d->wrap->act.finished) action_halt(d->wrap); return; }
    if (d->now) { MGFn f = d->now; d->now = NULL; f(d->ctx); return; }
    if (d->halt) d->halt(d->ctx);
}
static int act_can(Obj *o) { Act *d = o->data; return !d->noint && (!d->wrap || action_can_interrupt(d->wrap)); }
static void act_fini(Obj *o) {
    Act *d = o->data;
    if (d->wrap) { if (d->wrap->act.ctx == o) { d->wrap->act.done = NULL; d->wrap->act.ctx = NULL; } obj_delete(d->wrap); d->wrap = NULL; }
}
static const ActionOps ACT_OPS = { act_start, act_halt, act_can };
const ObjClass CLS_MGAct = { "_MGAct", sizeof(Act), NULL, act_fini, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &ACT_OPS };

static Obj *new_act(void) { return obj_new("_MGAct", 0, NULL); }
Obj *mg_call(MGStart start, MGFn halt, void *ctx) {
    Obj *o = new_act(); if (!o) return NULL;
    Act *d = o->data; d->start = start; d->halt = halt; d->ctx = ctx;
    return o;
}
Obj *mg_now(MGFn fn, void *ctx) {
    Obj *o = new_act(); if (!o) return NULL;
    Act *d = o->data; d->now = fn; d->ctx = ctx;
    return o;
}
void mg_finish(Obj *act) { if (act && act->act.running) action_finish(act); }
Obj *mg_noint(Obj *a) {
    if (!a) return NULL;
    Obj *o = new_act(); if (!o) { obj_delete(a); return NULL; }
    Act *d = o->data; d->wrap = a; d->noint = 1;
    return o;
}

static Obj *build(const char *cls, const char *method, Obj *first, va_list ap) {
    Obj *c = obj_new(cls, 0, NULL);
    for (Obj *a = first; ; a = va_arg(ap, Obj *)) {
        if (a == NULL) break;
        if (c) { char r[16]; const char *argv[1] = { r }; ref(r, sizeof r, a); obj_play(c, method, 1, argv, 0); }
        obj_delete(a);
    }
    return c;
}
/* NULL items are allowed inside the list only through mg_seq_add; the varargs list ends at the first NULL */
Obj *mg_seq(Obj *first, ...) { va_list ap; va_start(ap, first); Obj *c = build("ActionQueue", "addToBack", first, ap); va_end(ap); return c; }
Obj *mg_par(Obj *first, ...) { va_list ap; va_start(ap, first); Obj *c = build("CompositeAction", "add", first, ap); va_end(ap); return c; }
void mg_seq_add(Obj *seq, Obj *a) {
    if (!a) return;
    if (seq) {
        char r[16]; const char *argv[1] = { r }; ref(r, sizeof r, a);
        obj_play(seq, seq->cls && !strcmp(seq->cls->name, "CompositeAction") ? "add" : "addToBack", 1, argv, 0);
    }
    obj_delete(a);
}

Obj *mg_speech(Obj *ch, int wave) { char a[48]; snprintf(a, sizeof a, "#%d %d", ch ? ch->id : 0, wave); return obj_new_args("SpeechAction", a); }
Obj *mg_char_anim(Obj *ch, int anim) { char a[48]; snprintf(a, sizeof a, "#%d 8 %d", ch ? ch->id : 0, anim); return obj_new_args("CharacterAction", a); }
Obj *mg_settle(Obj *ch) { char a[24]; ref(a, sizeof a, ch); return obj_new_args("SettledPoseAction", a); }
Obj *mg_delay_ms(int ms) { char a[24]; snprintf(a, sizeof a, "%g", ms / 1000.0); return obj_new_args("DelayAction", a); }
Obj *mg_sound(int wave) { char a[24]; snprintf(a, sizeof a, "%d", wave); return obj_new_args("SoundAction", a); }
Obj *mg_anim_act(int aseq, int z, int wave) { char a[64]; snprintf(a, sizeof a, "%d %d %d %d %d", aseq, AO_COORDS, AO_COORDS, z, wave); return obj_new_args("AnimAction", a); }
Obj *mg_movie(const char *file) { char a[96]; snprintf(a, sizeof a, "%s 0 0 0 1", file); return obj_new_args("MovieAction", a); }

static void spa_done(void *ctx) { mg_finish((Obj *)ctx); }
static void spa_start(void *ctx, Obj *act) {
    Obj *s = obj_find_id((int)(intptr_t)ctx);
    if (!s) { mg_finish(act); return; }
    mg_play(s, spa_done, act);
}
static void spa_halt(void *ctx) {
    Obj *s = obj_find_id((int)(intptr_t)ctx);
    AnimPlayer *p = mg_ap(s);
    if (p) { p->done = NULL; p->ctx = NULL; ap_stop(p); }
}
Obj *mg_sprite_play(Obj *s) { return mg_call(spa_start, spa_halt, (void *)(intptr_t)(s ? s->id : 0)); }

/* ================================================================ characters */
Obj *mg_char(int set, int z) {
    char a[64]; snprintf(a, sizeof a, "%d %d %d %d", set, AO_COORDS, AO_COORDS, z);
    Obj *c = obj_new_args("RCharacter", a);
    if (c) obj_play(c, "showPose", 0, NULL, 0);
    return c;
}
void mg_char_layer(Obj *ch, const char *which, int aseq) {
    char a[16], x[16]; snprintf(a, sizeof a, "%d", aseq); snprintf(x, sizeof x, "%d", AO_COORDS);
    const char *argv[3] = { a, x, x };
    if (ch) obj_play(ch, which, 3, argv, 0);
}
void mg_char_add_anim(Obj *ch, int anim) {
    char a[16], x[16]; snprintf(a, sizeof a, "%d", anim); snprintf(x, sizeof x, "%d", AO_COORDS);
    const char *argv[3] = { a, x, x };
    if (ch) obj_play(ch, "setAnim", 3, argv, 0);
}
void mg_char_hide_settled(Obj *ch, int anim) {
    char a[16]; snprintf(a, sizeof a, "%d", anim);
    const char *argv[2] = { a, "1" };
    if (ch) obj_play(ch, "hideSettled", 2, argv, 0);
}
void mg_cursor(Obj *o, int cursor) { if (o) o->cursor = cursor; }

/* ================================================================ the help screen */
static struct { Obj *bg, *ch[2], *fid[2]; } H;
static void help_del(Obj **o) { if (*o) { obj_delete(*o); *o = NULL; } }
void mg_help_kill(void) { help_del(&H.fid[0]); help_del(&H.fid[1]); help_del(&H.ch[0]); help_del(&H.ch[1]); help_del(&H.bg); }
static void help_show(void *c) {
    (void)c;
    mg_pic(H.bg, 0);
    for (int i = 0; i < 2; i++) {
        if (H.ch[i]) obj_play(H.ch[i], "showPose", 0, NULL, 0);
        if (H.fid[i]) obj_play(H.fid[i], "start", 0, NULL, 0);
    }
}
static void help_hide(void *c) { (void)c; mg_help_kill(); }
Obj *mg_help_open(Obj *holder, int holder_anim, Obj **left, Obj **right) {
    static const int SET[2] = { 0x28a2, 0x28a1 }, HEAD[2] = { 0x28a3, 0x28a4 }, Z[2] = { 0x2712, 0x2713 };
    static const int ANIM[2][3] = { { 10405, 10406, 10407 }, { 10408, 10409, 10410 } };
    static const int ORDER[6][3] = { { 0, 1, 2 }, { 0, 2, 1 }, { 1, 0, 2 }, { 1, 2, 0 }, { 2, 0, 1 }, { 2, 1, 0 } };   /* DAT_00509f28 */
    int order = rand() % 6;                     /* one order for both of them */
    mg_help_kill();
    grp_open("Help.grp");
    H.bg = mg_sprite(0x28a0, AO_COORDS, AO_COORDS, 0x2711);
    for (int i = 0; i < 2; i++) {
        Obj *c = mg_char(SET[i], Z[i]);
        H.ch[i] = c;
        if (!c) continue;
        mg_char_layer(c, "setHead", HEAD[i]);
        for (int k = 0; k < 3; k++) mg_char_add_anim(c, ANIM[i][k]);
        obj_play(c, "hidePose", 0, NULL, 0);
        H.fid[i] = obj_new("FidgetManager", 0, NULL);
        for (int k = 0; H.fid[i] && k < 3; k++) {
            char fa[48]; snprintf(fa, sizeof fa, "#%d 7 %d", c->id, ANIM[i][ORDER[order][k]]);
            Obj *act = obj_new_args("CharacterAction", fa);
            if (!act) continue;
            char rf[16]; snprintf(rf, sizeof rf, "#%d", act->id);
            const char *fv[2] = { rf, "5" };
            obj_play(H.fid[i], "add", 2, fv, 0);
            obj_delete(act);
        }
    }
    if (left) *left = H.ch[0];
    if (right) *right = H.ch[1];
    Obj *seq = mg_seq(NULL);
    if (holder && holder_anim) mg_seq_add(seq, mg_par(mg_char_anim(holder, holder_anim), mg_sound(0x2850), NULL));
    mg_seq_add(seq, mg_anim_act(0x28ac, 0x2711, 0x2851));
    mg_seq_add(seq, mg_now(help_show, NULL));
    return seq;
}
void mg_help_close(Obj *seq) {
    mg_seq_add(seq, mg_now(help_hide, NULL));
    mg_seq_add(seq, mg_anim_act(0x28ae, 0x2711, 0x2853));
}

uint8_t mg_colour(int r, int g, int b) {
    const uint8_t *pal = obj_palette();
    if (!pal) return 0;
    int best = 1 << 30, bi = 0;
    for (int i = 0; i < 256; i++) {
        int dr = pal[3 * i] - r, dg = pal[3 * i + 1] - g, db = pal[3 * i + 2] - b;
        int s = dr * dr + dg * dg + db * db;
        if (s < best) { best = s; bi = i; }
    }
    return (uint8_t)bi;
}
