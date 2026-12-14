/* KY2Scene: the second key. Five stones in the wall (star, triangle, square, trapezoid, octagon); the riddle at the
 * top (K2DS<variant> in KY2P.grp) tells the order to push them in. A stone pushed in the right turn stays in; a wrong
 * one pops them all out again. With all five in, the pool drains and shows the key (the first time; later visits
 * other treasures); dragged to the toolkit it is kept, MVKY2.smk plays and the game goes on to the hub.
 * Rebuilt from 3rdadv32.exe.c: the KY2Scene constructor, KY2Stone (OMLink_48 / 49: in, out), DrainPoolAction,
 * uses_vtable_Action_29 .. 32 (a stone, the next turn, the two characters), uses_vtable_OMLink_127 (the prize),
 * KY2Scene::vf13 (the reminder), vf14 (the treasure taken), vf20 (the help screen's dialogue).
 *
 * Kept in the player record next to MMA2's: i16 times through at 0xCE (which treasure: 0 the key, then 1..5),
 * i16 the riddle (1..5) at 0xD0 (shared with MMA2's equation set; 0: pick one), i32 each stone in at 0x6D2 + 4 * i. */
#include "mg.h"
#include "common.h"
#include "grp.h"
#include "snd.h"
#include "ttf.h"
#include "world.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void scene_toolkit_close(void);
void scene_drop_treasure(int aseq, int type, int x, int y, int z, int count, int sfx);
int scene_treasures_showing(void);

enum { R_INTRO = 0x1CA, R_CYCLE = 0x1CE, R_VARIANT = 0x1D0, R_STONES = 0x6D2 };
enum { ST_PLAY, ST_DRAINING, ST_PRIZE, ST_LEAVING };
static const char *const SHAPE[5] = { "star", "triangle", "square", "trapezoid", "octagon" };   /* 0x511618 */
static const short A_OUT[5] = { 13026, 13027, 13028, 13029, 13030 };    /* 0x50d68c: a stone out */
static const short A_IN[5] = { 13031, 13032, 13033, 13034, 13035 };     /* 0x50d696: pushed in */
static const short A_POP[5] = { 13051, 13052, 13053, 13054, 13055 };    /* 0x50d6a0: popping out */
static const short A_GLOW[5] = { 13005, 13004, 13006, 13002, 13003 };   /* 0x50d6aa */
static const short A_DRAIN[6] = { 13036, 13056, 13057, 13058, 13059, 13060 };   /* 0x50cb6c */
static const short A_PRIZE[6] = { 13038, 13040, 13042, 13044, 13046, 13048 };   /* 0x51160c */

typedef struct K2 {
    Obj *self, *scene, *a, *b, *lt, *stone[5], *glow[5], *pool[2], *drain, *amb, *clues, *spot_kit, *spot_help, *spot_bottom, *alarm;
    int cyc, variant, state, drained, in[5], wrong, toggle, help_i;
    int ans[8], nans, pos;
    char clue[10][64]; int nclue, show_clues;
    Font *font;
    void (*next)(struct K2 *);
} K2;
static K2 *g_k2;

static void del(Obj **o) { if (*o) { obj_delete(*o); *o = NULL; } }
static void say_to(Obj *seq, Obj *who, int wave) { if (wave > 0) mg_seq_add(seq, mg_speech(who, wave)); }
static void run(K2 *d, Obj *a) {
    if (!a) return;
    char r[16]; snprintf(r, sizeof r, "#%d", a->id);
    const char *argv[1] = { r };
    obj_play(d->scene, "addToQueueBack", 1, argv, 0);
    obj_delete(a);
    obj_play(d->scene, "startQueue", 0, NULL, 0);
}
static int all_in(K2 *d) { for (int i = 0; i < 5; i++) if (!d->in[i]) return 0; return 1; }
static int count_in(K2 *d) { int n = 0; for (int i = 0; i < 5; i++) n += d->in[i] != 0; return n; }

/* ---- the riddle */
static int next_line(const char **p, const char *end, char *out, int n) {
    while (*p < end) {
        const char *s = *p;
        while (*p < end && **p != '\n' && **p != '\r') (*p)++;
        const char *e = *p;
        if (*p < end) (*p)++;
        while (s < e && isspace((unsigned char)*s)) s++;
        while (e > s && isspace((unsigned char)e[-1])) e--;
        if (e == s || (e - s >= 2 && s[0] == '/' && s[1] == '/')) continue;
        int k = (int)(e - s); if (k >= n) k = n - 1;
        memcpy(out, s, (size_t)k); out[k] = 0;
        return 1;
    }
    return 0;
}
static int load_riddle(K2 *d) {
    const Res *r = grp_find(FOURCC('K', '2', 'D', 'S'), (uint32_t)d->variant);
    if (!r) { log_msg("KY2: riddle K2DS %d not found", d->variant); return 0; }
    const char *p = (const char *)r->data, *end = p + r->size;
    char ln[64]; int sec = 0;
    while (sec < 2 && next_line(&p, end, ln, sizeof ln)) {
        if (!strcmp(ln, ".")) { sec++; continue; }
        if (sec == 0) { if (d->nclue < 10) snprintf(d->clue[d->nclue++], sizeof d->clue[0], "%s", ln); continue; }
        for (char *c = ln; *c; c++) *c = (char)tolower((unsigned char)*c);
        for (int i = 0; i < 5; i++)
            if (!strcmp(ln, SHAPE[i]) && d->nans < 8) d->ans[d->nans++] = i;
    }
    if (!d->nans) log_msg("%s: riddle %d has no answers", "KY", d->variant);
    return d->nans > 0;
}
#define PX 14   /* KRClues::ctor_or_dtor: OldStyleSeven, SetSize(0xe) at 0x4480cf */
static void clues_draw(void *ctx, Obj *o, uint8_t *fb, const Clip *clip) {
    K2 *d = ctx; (void)o;
    if (!d->font || !d->show_clues) return;
    int y = 2 + ttf_ascent(d->font, PX), lh = ttf_line_height(d->font, PX) + 4;
    for (int i = 0; i < d->nclue; i++, y += lh) ttf_draw(d->font, PX, fb, SCREEN_W, clip, 0xef, y, d->clue[i], -1, 0x3b);
}

/* ---- the stones (KY2Stone) */
static void glow_on(K2 *d, int i, int on) { if (d->glow[i]) obj_play(d->glow[i], on ? "start" : "stop", 0, NULL, 0); }
static void stone_load(K2 *d, int i, int aseq) {
    AnimPlayer *p = mg_ap(d->stone[i]);
    if (!p) return;
    p->done = NULL; ap_free(p);
    if (ap_load(p, (uint32_t)aseq, AO_COORDS, AO_COORDS) != 0) log_msg("KY2: ASEQ %d not found", aseq);
}
static void stone_rest(K2 *d, int i) {   /* on its last picture */
    int n = mg_npics(d->stone[i]);
    mg_pic(d->stone[i], n > 0 ? n - 1 : 0);
    mg_cursor(d->stone[i], d->in[i] ? 0x784 : 0x785);
}
static Obj *g_seal_act; static int g_seal_i;
static void seal_done(void *c) { (void)c; Obj *a = g_seal_act; g_seal_act = NULL; if (g_k2) stone_rest(g_k2, g_seal_i); mg_finish(a); }
static void seal_s(void *c, Obj *act) {   /* uses_vtable_OMLink_48: pushed in */
    K2 *d = c; int i = g_seal_i;
    d->in[i] = 1;
    stone_load(d, i, A_IN[i]);
    mg_cursor(d->stone[i], 0x784);
    glow_on(d, i, 0);
    snd_play(0x32d5, 0, 256);
    g_seal_act = act;
    mg_play(d->stone[i], seal_done, NULL);
}
static void seal_h(void *c) { K2 *d = c; g_seal_act = NULL; AnimPlayer *p = mg_ap(d->stone[g_seal_i]); if (p) { p->done = NULL; ap_stop(p); } stone_rest(d, g_seal_i); }
static void pop_done(void *c) { int i = (int)(intptr_t)c; if (g_k2) { stone_rest(g_k2, i); glow_on(g_k2, i, 1); } }
static void pop_all(void *c) {   /* uses_vtable_OMLink_49 for each stone in: out again */
    K2 *d = c;
    snd_play(0x32d8, 0, 256);
    for (int i = 0; i < 5; i++) {
        if (!d->in[i]) continue;
        d->in[i] = 0;
        stone_load(d, i, A_POP[i]);
        mg_cursor(d->stone[i], 0x784);
        mg_play(d->stone[i], pop_done, (void *)(intptr_t)i);
    }
}

/* ---- the pool and the prize */
static Obj *g_drain_act;
static void drain_done(void *c) { (void)c; Obj *a = g_drain_act; g_drain_act = NULL; mg_finish(a); }
static void drain_s(void *c, Obj *act) {   /* DrainPoolAction */
    K2 *d = c;
    del(&d->pool[0]); del(&d->pool[1]);
    d->show_clues = 0;
    snd_play(0x32d7, 0, 256);
    d->drained = 1;
    g_drain_act = act;
    mg_play(d->drain, drain_done, NULL);
}
static void drain_h(void *c) { K2 *d = c; g_drain_act = NULL; AnimPlayer *p = mg_ap(d->drain); if (p) { p->done = NULL; ap_stop(p); } int n = mg_npics(d->drain); mg_pic(d->drain, n > 0 ? n - 1 : 0); }
static void prize_drop(void *c) {   /* uses_vtable_OMLink_127 */
    K2 *d = c;
    scene_drop_treasure(A_PRIZE[d->cyc], d->cyc ? d->cyc + 0x10 : 0x10, -1, -1, 4, 1, 0);
    d->state = ST_PRIZE;
    if (d->alarm) obj_play(d->alarm, "start", 0, NULL, 0);
}

/* ---- a stone pushed (uses_vtable_Action_29 / 30) */
static void next_turn(K2 *d) {
    if (++d->pos < d->nans && !all_in(d)) { d->state = ST_PLAY; return; }
    Obj *seq = mg_seq(NULL);
    say_to(seq, d->b, 0x32f7);
    mg_seq_add(seq, mg_call(drain_s, drain_h, d));
    mg_seq_add(seq, mg_now(prize_drop, d));
    Obj *all = mg_seq(mg_noint(seq), NULL);
    say_to(all, d->b, d->cyc ? 0x32fa : 0x32f8);
    run(d, all);
}
static void then_next(void *c) { ((K2 *)c)->next = next_turn; }
static void stone_click(void *ctx, Obj *o, int x, int y) {
    K2 *d = ctx; (void)x; (void)y;
    if (d->state != ST_PLAY || !scene_click_allowed()) return;
    int i = 0;
    while (i < 5 && d->stone[i] != o) i++;
    if (i == 5 || d->in[i]) return;
    if (d->pos < d->nans && d->ans[d->pos] == i) {
        d->state = ST_DRAINING;   /* no clicks till the stone is in */
        g_seal_i = i;
        run(d, mg_noint(mg_seq(mg_call(seal_s, seal_h, d), mg_now(then_next, d), NULL)));
        return;
    }
    d->pos = 0;
    Obj *seq = mg_seq(mg_now(pop_all, d), NULL);
    if (d->wrong == 0) say_to(seq, d->a, 0x32f4);
    else if (d->wrong == 1) say_to(seq, d->b, 0x32f5);
    else mg_seq_add(seq, mg_sound(0x32f6));
    d->wrong = (d->wrong + 1) % 3;
    run(d, seq);
}

/* ---- the characters, the help screen, the bottom of the screen */
static void do_laptrap(void *c) { K2 *d = c; const char *argv[1] = { "20" }; obj_play(d->scene, "openLaptrap", 1, argv, 0); }
static void on_char(void *ctx, Obj *o, const char *ev) {
    K2 *d = ctx;
    if (strcmp(ev, "clicked") || d->state == ST_LEAVING || !scene_click_allowed()) return;
    Obj *seq = mg_seq(NULL);
    static const short WA[8] = { 13052, 13054, 13056, 13058, 13052, 13060, 13062, 13064 };
    static const short WB[8] = { 13053, 13055, 13057, 13059, 13053, 13061, 13063, 13065 };
    int k = d->toggle + 2 * d->drained + 4 * (d->cyc != 0);
    if (o == d->lt) { mg_seq_add(seq, mg_char_anim(d->lt, 0x32df)); mg_seq_add(seq, mg_now(do_laptrap, d)); }
    else if (o == d->a) { say_to(seq, o, WA[k]); d->toggle = !d->toggle; }
    else if (o == d->b) { say_to(seq, o, WB[k]); d->toggle = !d->toggle; }
    run(d, seq);
}
static void help_hit(void *ctx, Obj *o, const char *ev) {   /* KY2Scene::vf20 */
    K2 *d = ctx; (void)o;
    if (strcmp(ev, "hit") || d->state == ST_LEAVING || d->state == ST_DRAINING || !scene_click_allowed()) return;
    Obj *l, *r;
    Obj *seq = mg_help_open(d->b, 0x32e0, &l, &r);
    if (!d->drained) {
        if (!d->help_i) { say_to(seq, r, 0x330a); say_to(seq, r, 0x330b); }
        else { say_to(seq, l, 0x330c); say_to(seq, l, 0x330d); }
    } else if (!d->cyc) {
        if (!d->help_i) say_to(seq, r, 0x330e);
        else { say_to(seq, l, 0x330f); say_to(seq, l, 0x3310); }
    } else say_to(seq, d->help_i ? r : l, d->help_i ? 0x3312 : 0x3311);
    d->help_i = !d->help_i;
    mg_help_close(seq);
    run(d, mg_noint(seq));
}
static void kit_hit(void *ctx, Obj *o, const char *ev) { K2 *d = ctx; (void)o; if (!strcmp(ev, "hit") && d->state != ST_LEAVING) { const char *kv[2] = { "10", "3" }; obj_play(d->scene, "toggleToolkit", 2, kv, 0); }; }
static void do_back(void *c) { K2 *d = c; g_world.prior_scene = 13000; obj_fire(d->self, "goBack"); }
static void bottom_hit(void *ctx, Obj *o, const char *ev) {
    K2 *d = ctx; (void)o;
    if (strcmp(ev, "hit") || d->state == ST_LEAVING || d->state == ST_DRAINING || !scene_click_allowed()) return;
    if (d->drained) { run(d, mg_noint(mg_seq(mg_speech(d->b, d->cyc ? 0x32fa : 0x32f8), NULL))); return; }
    d->state = ST_LEAVING;
    run(d, mg_noint(mg_seq(mg_speech(d->a, d->cyc ? 0x32f3 : 0x32f2), mg_now(do_back, d), NULL)));
}

/* ---- the treasure taken (KY2Scene::vf14) */
static void save_stones(K2 *d) { for (int i = 0; i < 5; i++) rec_set_i32(R_STONES + 4 * i, d->in[i]); }
static void do_close_kit(void *c) { (void)c; scene_toolkit_close(); }
static void do_forward(void *c) { K2 *d = c; g_world.prior_scene = 13000; obj_fire(d->self, "goForward"); }
static void taken(K2 *d) {
    if (d->state != ST_PRIZE) return;
    rec_set_i32(R_INTRO, 0);
    rec_set_i16(R_CYCLE, rec_i16(R_CYCLE) + 1);
    rec_set_i16(R_VARIANT, 0);
    for (int i = 0; i < 5; i++) {   /* part_of_KY2Scene_vf14: MMA2's levels start over */
        int B = 0x1D2 + i * 0x100;
        rec_set_i32(B, 0); rec_set_i32(B + 8, 0);
        for (int k = 0; k < 3; k++) rec_set_i32(B + 0xEC + 4 * k, 0);
        g_world.rec[B + 0xF8] = 0; g_world.rec[B + 0xF9] = 0;
    }
    for (int i = 0; i < 5; i++) d->in[i] = 0;
    save_stones(d);
    snprintf((char *)g_world.rec + 0x14, 20, "%s", "hub.mps");
    world_write();
    if (d->alarm) obj_play(d->alarm, "stop", 0, NULL, 0);
    d->state = ST_LEAVING;
    run(d, mg_noint(mg_seq(mg_now(do_close_kit, d), mg_movie("MVKY2.smk"), mg_now(do_forward, d), NULL)));
}
static void on_scene(void *ctx, Obj *o, const char *ev) {
    K2 *d = ctx; (void)o;
    if (!strcmp(ev, "goToSignin")) obj_fire(d->self, "gotoSignIn");
    else if (!strcmp(ev, "goToMapScene")) obj_fire(d->self, "gotoMapScene");
    else if (!strcmp(ev, "toolTaken")) taken(d);
}
static void on_alarm(void *ctx, Obj *o, const char *ev) {   /* KY2Scene::vf13 */
    K2 *d = ctx; (void)o;
    if (strcmp(ev, "finished") || d->state != ST_PRIZE) return;
    run(d, mg_seq(mg_speech(d->b, d->cyc ? 0x32fb : 0x32f9), NULL));
}

/* ---- making the scene */
static Obj *spot(int x1, int y1, int x2, int y2, int z, int cursor, void (*fn)(void *, Obj *, const char *), K2 *d) {
    char a[64]; snprintf(a, sizeof a, "%d %d %d %d %d", x1, y1, x2, y2, z);
    Obj *s = obj_new_args("RCHotSpot", a);
    if (s) { s->cursor = cursor; s->on_event = fn; s->event_ctx = d; }
    return s;
}
static Obj *character(K2 *d, int set, int z, int head, int body, int arms, int cursor) {
    Obj *c = mg_char(set, z);
    if (!c) return NULL;
    if (head) mg_char_layer(c, "setHead", head);
    if (body) mg_char_layer(c, "setBody", body);
    if (arms) mg_char_layer(c, "setArms", arms);
    c->cursor = cursor; c->on_event = on_char; c->event_ctx = d;
    return c;
}
static Obj *ambient(int aseq, int z, int interval) {
    char a[64]; snprintf(a, sizeof a, "%d %d %d %d %d 0", aseq, AO_COORDS, AO_COORDS, z, interval);
    Obj *o = obj_new_args("RAmbientAnim", a);
    if (o) { obj_set(o, "clickable", 0, NULL, "0"); obj_play(o, "start", 0, NULL, 0); }
    return o;
}
static void k2_tick(Obj *o, uint32_t now) { K2 *d = o->data; (void)now; void (*f)(K2 *) = d->next; if (f) { d->next = NULL; f(d); } }

static int k2_init(Obj *o, int argc, const char **argv) {
    K2 *d = o->data; (void)argc; (void)argv;
    d->self = o; g_k2 = d;
    grp_open("KY2.grp"); grp_open("KY2P.grp");
    g_world.current_scene = 13000;
    rec_set_i16(0x960 + 2 * 0x68, 1);
    int n = rec_i16(R_CYCLE);
    d->cyc = n > 0 ? (n - 1) % 5 + 1 : 0;
    d->variant = rec_i16(R_VARIANT);
    if (d->variant < 1 || d->variant > 5) { d->variant = rand() % 5 + 1; rec_set_i16(R_VARIANT, d->variant); }
    for (int i = 0; i < 5; i++) d->in[i] = rec_i32(R_STONES + 4 * i) != 0;

    d->scene = obj_new_args("RScene", "13000");
    if (!d->scene) { log_msg("%s: no RScene", o->cls->name); return -1; }
    d->scene->on_event = on_scene; d->scene->event_ctx = d;
    obj_play(d->scene, "start", 0, NULL, 0);
    if (!load_riddle(d)) return -1;
    d->pos = count_in(d);
    d->font = ttf_get("Oldsss__");
    if (!d->font) d->font = ttf_get("CaslTMS_");
    d->clues = mg_canvas(clues_draw, d, 5);
    d->amb = ambient(0x32f9, 2, 0);

    for (int i = 0; i < 5; i++) {
        d->stone[i] = mg_sprite(d->in[i] ? A_IN[i] : A_OUT[i], AO_COORDS, AO_COORDS, 3);
        mg_on_click(d->stone[i], stone_click, d, NULL);
        stone_rest(d, i);
        d->glow[i] = ambient(A_GLOW[i], 4, 4);
        if (d->in[i]) glow_on(d, i, 0);
    }
    d->drain = mg_sprite(A_DRAIN[d->cyc], AO_COORDS, AO_COORDS, 2);
    int drained = all_in(d);
    if (drained) { d->drained = 1; int k = mg_npics(d->drain); mg_pic(d->drain, k > 0 ? k - 1 : 0); }
    else { d->pool[0] = ambient(0x3305, 2, 0); d->pool[1] = ambient(0x32fa, 2, 0); }
    d->show_clues = !drained;

    d->a = character(d, 0x32cf, 7, 0x32d4, 0x32d9, 0x32dd, 0x785);
    d->b = character(d, 0x32d0, 7, 0x32d3, 0x32da, 0x32de, 0x785);
    mg_char_add_anim(d->b, 0x32e0);
    d->lt = character(d, 0x32d2, 7, 0, 0, 0, 0x786);
    mg_char_add_anim(d->lt, 0x32df);

    d->spot_bottom = spot(0, 0x18c, 0x280, 0x1e0, 1, 0x78d, bottom_hit, d);
    d->spot_kit = spot(0xaf, 0x19e, 0xf9, 0x1df, 9, 0, kit_hit, d);
    char rf[16];
    snprintf(rf, sizeof rf, "#%d", d->a ? d->a->id : 0);
    { const char *v[1] = { rf }; obj_play(d->scene, "setToolkitCharacter", 1, v, 0); }
    { const char *v[1] = { "13025" }; obj_play(d->scene, "setToolkitLightAnim", 1, v, 0); }
    snprintf(rf, sizeof rf, "#%d", d->spot_kit ? d->spot_kit->id : 0);
    { const char *v[1] = { rf }; obj_play(d->scene, "setToolkitHotspot", 1, v, 0); }
    { const char *v[1] = { "10" }; obj_play(d->scene, "setToolkitZ", 1, v, 0); }
    d->spot_help = spot(0x196, 0x167, 0x1cb, 0x1b6, 9, 0, help_hit, d);
    d->alarm = obj_new_args("RAlarm", "10");
    if (d->alarm) { d->alarm->on_event = on_alarm; d->alarm->event_ctx = d; }
    snd_play(0x32d2, 0, 256);

    Obj *seq = mg_seq(NULL);
    if (!drained) { say_to(seq, d->a, 0x32f0); say_to(seq, d->b, d->cyc ? 0x3313 : 0x32f1); }
    else {
        d->state = ST_DRAINING;
        mg_seq_add(seq, mg_now(prize_drop, d));
        say_to(seq, d->b, d->cyc ? 0x32fa : 0x32f8);
    }
    run(d, seq);
    o->visible = 1;
    return 0;
}
static void k2_fini(Obj *o) {
    K2 *d = o->data;
    mg_help_kill();
    save_stones(d); world_write();
    if (g_k2 == d) g_k2 = NULL;
    g_seal_act = g_drain_act = NULL;
    Obj **all[] = { &d->a, &d->b, &d->lt, &d->stone[0], &d->stone[1], &d->stone[2], &d->stone[3], &d->stone[4],
                    &d->glow[0], &d->glow[1], &d->glow[2], &d->glow[3], &d->glow[4], &d->pool[0], &d->pool[1], &d->drain, &d->amb,
                    &d->clues, &d->spot_kit, &d->spot_help, &d->spot_bottom, &d->alarm, &d->scene };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) del(all[i]);
}
static int k2_get(Obj *o, const char *p, int argc, const char **argv, char *out, int outsz) {
    K2 *d = o->data;
    return d->scene ? obj_get(d->scene, p, argc, argv, out, outsz) : 0;
}
const ObjClass CLS_KY2Scene = { "KY2Scene", sizeof(K2), k2_init, k2_fini, NULL, k2_get, NULL, NULL, NULL, NULL, NULL, k2_tick };
