/* KY1Scene: the first key. A statue with seven parts (eye, chin, spear, knee, foot, nose, ear); a riddle on the
 * wall (K1DS<variant> in KY1P.grp) tells which to tap, in order. Tapped right to the end, the statue gives up the
 * key (the first time; later visits other treasures); dragged to the toolkit, it is kept, MVKY1.smk plays and the
 * game goes on to the hub. Rebuilt from 3rdadv32.exe.c: uses_api_hwrite_GetLastError_3 / the KY1Scene constructor,
 * K1ClickAnimation, KRClues, uses_vtable_Action_24 .. 28 (the two characters, a part tapped, the prize), KY1Scene::vf13
 * (the reminder), vf14 (the treasure taken), vf20 (the help screen's dialogue).
 *
 * Kept in the player record next to MMA1's: i16 times through at 0xC4 (which treasure: 0 the key, then 1..5 over and
 * over), i16 the riddle (1..5) at 0xC6 (0: pick one), i32 the prize is out at 0x1C6. */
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

enum { ST_PLAY, ST_SOLVED, ST_PRIZE, ST_LEAVING };
enum { R_CYCLE = 0xC4, R_VARIANT = 0xC6, R_PRIZE = 0x1C6 };
static const char *const PART[7] = { "eye", "chin", "spear", "knee", "foot", "nose", "ear" };

typedef struct K1 {
    Obj *self, *scene, *a, *b, *lt, *part[7], *amb[3], *prize, *clues, *spot_kit, *spot_help, *spot_bottom, *alarm;
    int d6, variant, state, wrong, ta, tb, ea, busy;
    int ans[16], nans, pos;
    char clue[12][64]; int nclue, show_clues;
    Font *font;
    void (*next)(struct K1 *);
} K1;
static K1 *g_k1;

static void del(Obj **o) { if (*o) { obj_delete(*o); *o = NULL; } }
static void say_to(Obj *seq, Obj *who, int wave) { if (wave > 0) mg_seq_add(seq, mg_speech(who, wave)); }
static void run(K1 *d, Obj *a) {
    if (!a) return;
    char r[16]; snprintf(r, sizeof r, "#%d", a->id);
    const char *argv[1] = { r };
    obj_play(d->scene, "addToQueueBack", 1, argv, 0);
    obj_delete(a);
    obj_play(d->scene, "startQueue", 0, NULL, 0);
}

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
static int load_riddle(K1 *d) {
    const Res *r = grp_find(FOURCC('K', '1', 'D', 'S'), (uint32_t)d->variant);
    if (!r) { log_msg("KY1: riddle K1DS %d not found", d->variant); return 0; }
    const char *p = (const char *)r->data, *end = p + r->size;
    char ln[64]; int sec = 0;
    while (sec < 2 && next_line(&p, end, ln, sizeof ln)) {
        if (!strcmp(ln, ".")) { sec++; continue; }
        if (sec == 0) { if (d->nclue < 12) snprintf(d->clue[d->nclue++], sizeof d->clue[0], "%s", ln); continue; }
        for (char *c = ln; *c; c++) *c = (char)tolower((unsigned char)*c);
        for (int i = 0; i < 7; i++)
            if (!strcmp(ln, PART[i]) && d->nans < 16) d->ans[d->nans++] = i;
    }
    if (!d->nans) log_msg("%s: riddle %d has no answers", "KY", d->variant);
    return d->nans > 0;
}
#define PX 14   /* KRClues::ctor_or_dtor: OldStyleSeven, SetSize(0xe) at 0x4480cf */
static void clues_draw(void *ctx, Obj *o, uint8_t *fb, const Clip *clip) {
    K1 *d = ctx; (void)o;
    if (!d->font || !d->show_clues) return;
    int y = 0xd0 + ttf_ascent(d->font, PX), lh = ttf_line_height(d->font, PX) + 4;
    for (int i = 0; i < d->nclue; i++, y += lh) ttf_draw(d->font, PX, fb, SCREEN_W, clip, 0x8c, y, d->clue[i], -1, 0x3b);
}

/* ---- the prize and the treasure (uses_vtable_Action_28) */
static void prize_drop(K1 *d) {
    int aseq = d->d6 ? 9643 + d->d6 : 0x25ab, type = d->d6 ? d->d6 + 0x10 : 0xf;
    scene_drop_treasure(aseq, type, -1, -1, 7, 1, 0);
    d->state = ST_PRIZE;
    if (d->alarm) obj_play(d->alarm, "start", 0, NULL, 0);
    run(d, mg_seq(mg_speech(d->a, d->d6 ? 0x264f : 0x264d), NULL));
}
static void prize_last(K1 *d) { int n = mg_npics(d->prize); if (n > 0) mg_pic(d->prize, n - 1); }
static Obj *g_prize_act;
static void prize_done(void *c) { (void)c; Obj *a = g_prize_act; g_prize_act = NULL; if (g_k1) prize_last(g_k1); mg_finish(a); }
static void prize_s(void *c, Obj *act) {   /* ShowPrize: the clues go, the prize comes out */
    K1 *d = c;
    d->show_clues = 0;
    rec_set_i32(R_PRIZE, 1); world_write();
    snd_play(0x2596, 0, 256);
    g_prize_act = act;
    mg_play(d->prize, prize_done, NULL);
}
static void prize_h(void *c) { K1 *d = c; g_prize_act = NULL; AnimPlayer *p = mg_ap(d->prize); if (p) { p->done = NULL; ap_stop(p); } prize_last(d); }
static void then_drop(void *c) { ((K1 *)c)->next = prize_drop; }

/* ---- a part tapped (uses_vtable_Action_26 / 27) */
static void tapped(K1 *d, int i) {
    if (d->state != ST_PLAY) return;
    if (d->pos < d->nans && d->ans[d->pos] == i) {
        if (++d->pos < d->nans) return;
        d->state = ST_SOLVED;
        for (int k = 0; k < 7; k++) mg_cursor(d->part[k], 0);
        Obj *seq = mg_seq(NULL);
        say_to(seq, d->b, 0x264c);
        mg_seq_add(seq, mg_call(prize_s, prize_h, d));
        mg_seq_add(seq, mg_now(then_drop, d));
        run(d, mg_noint(seq));
        return;
    }
    d->pos = 0;
    Obj *seq = mg_seq(NULL);
    if (d->wrong == 0) say_to(seq, d->a, 0x2663);
    else if (d->wrong == 1) say_to(seq, d->b, 0x2664);
    else mg_seq_add(seq, mg_sound(0x2665));
    d->wrong = (d->wrong + 1) % 3;
    run(d, seq);
}
static int g_tap = -1;
static void tap_done(void *c) { (void)c; K1 *d = g_k1; int i = g_tap; g_tap = -1; if (!d) return; d->busy = 0; mg_pic(d->part[i], 0); tapped(d, i); }
static void part_click(void *ctx, Obj *o, int x, int y) {
    K1 *d = ctx; (void)x; (void)y;
    if (d->state != ST_PLAY || d->busy || !scene_click_allowed()) return;
    for (int i = 0; i < 7; i++) {
        if (d->part[i] != o) continue;
        d->busy = 1; g_tap = i;
        snd_play(0x2595, 0, 256);
        mg_play(o, tap_done, NULL);
        return;
    }
}

/* ---- the characters, the help screen, the bottom of the screen */
static void do_laptrap(void *c) { K1 *d = c; const char *argv[1] = { "19" }; obj_play(d->scene, "openLaptrap", 1, argv, 0); }
static void on_char(void *ctx, Obj *o, const char *ev) {
    K1 *d = ctx;
    if (strcmp(ev, "clicked") || d->state == ST_LEAVING || !scene_click_allowed()) return;
    Obj *seq = mg_seq(NULL);
    if (o == d->lt) { mg_seq_add(seq, mg_char_anim(d->lt, 0x2593)); mg_seq_add(seq, mg_now(do_laptrap, d)); }
    else if (d->state != ST_PLAY && d->state != ST_PRIZE) { obj_delete(seq); return; }
    else if (o == d->a) {
        static const short W[2][2][2] = { { { 9813, 9815 }, { 9813, 9821 } }, { { 9817, 9819 }, { 9823, 9825 } } };
        say_to(seq, o, W[d->state == ST_PRIZE][d->d6 != 0][d->ta]); d->ta = !d->ta;
    } else if (o == d->b) {
        static const short W[2][2][2] = { { { 9814, 9816 }, { 9814, 9822 } }, { { 9818, 9820 }, { 9824, 9826 } } };
        say_to(seq, o, W[d->state == ST_PRIZE][d->d6 != 0][d->tb]); d->tb = !d->tb;
    }
    run(d, seq);
}
static void help_hit(void *ctx, Obj *o, const char *ev) {   /* KY1Scene::vf20 */
    K1 *d = ctx; (void)o;
    if (strcmp(ev, "hit") || (d->state != ST_PLAY && d->state != ST_PRIZE) || !scene_click_allowed()) return;
    Obj *l, *r;
    Obj *seq = mg_help_open(d->b, 0x2594, &l, &r);
    if (d->state == ST_PLAY) {
        if (!d->ea) { say_to(seq, r, 0x2651); say_to(seq, r, 0x2652); }
        else { say_to(seq, l, 0x2653); say_to(seq, l, 0x2654); }
    } else if (!d->d6) say_to(seq, d->ea ? l : r, d->ea ? 0x2667 : 0x2666);
    else say_to(seq, d->ea ? r : l, d->ea ? 0x2669 : 0x2668);
    d->ea = !d->ea;
    mg_help_close(seq);
    run(d, mg_noint(seq));
}
static void kit_hit(void *ctx, Obj *o, const char *ev) { K1 *d = ctx; (void)o; if (!strcmp(ev, "hit") && d->state != ST_LEAVING) { const char *kv[2] = { "10", "3" }; obj_play(d->scene, "toggleToolkit", 2, kv, 0); }; }
static void bottom_hit(void *ctx, Obj *o, const char *ev) {
    K1 *d = ctx; (void)o;
    if (strcmp(ev, "hit") || d->state == ST_LEAVING || !scene_click_allowed()) return;
    int w = d->state == ST_PRIZE ? (d->d6 ? 0x264f : 0x264d) : (d->d6 ? 0x264b : 0x264a);
    run(d, mg_noint(mg_seq(mg_speech(d->a, w), NULL)));
}

/* ---- the treasure taken (KY1Scene::vf14): round again next time, and on to the hub */
static void do_close_kit(void *c) { (void)c; scene_toolkit_close(); }
static void do_forward(void *c) { K1 *d = c; g_world.prior_scene = 0x2580; obj_fire(d->self, "goForward"); }
static void taken(K1 *d) {
    if (d->state != ST_PRIZE) return;
    rec_set_i16(R_CYCLE, rec_i16(R_CYCLE) + 1);
    for (int i = 0; i < 5; i++) memset(g_world.rec + 0xCC + i * 0x32, 0, 0x32);   /* MMA1's levels start over */
    rec_set_i32(R_PRIZE, 0);
    rec_set_i16(R_VARIANT, 0);
    snprintf((char *)g_world.rec + 0x14, 20, "%s", "hub.mps");
    world_write();
    if (d->alarm) obj_play(d->alarm, "stop", 0, NULL, 0);
    d->state = ST_LEAVING;
    run(d, mg_noint(mg_seq(mg_now(do_close_kit, d), mg_movie("MVKY1.smk"), mg_now(do_forward, d), NULL)));
}
static void on_scene(void *ctx, Obj *o, const char *ev) {
    K1 *d = ctx; (void)o;
    if (!strcmp(ev, "goToSignin")) obj_fire(d->self, "gotoSignIn");
    else if (!strcmp(ev, "goToMapScene")) obj_fire(d->self, "gotoMapScene");
    else if (!strcmp(ev, "toolTaken")) taken(d);
}
static void on_alarm(void *ctx, Obj *o, const char *ev) {   /* KY1Scene::vf13: a reminder */
    K1 *d = ctx; (void)o;
    if (strcmp(ev, "finished") || d->state != ST_PRIZE) return;
    run(d, mg_seq(mg_speech(d->a, d->d6 ? 0x2650 : 0x264e), NULL));
}

/* ---- making the scene */
static Obj *spot(int x1, int y1, int x2, int y2, int z, int cursor, void (*fn)(void *, Obj *, const char *), K1 *d) {
    char a[64]; snprintf(a, sizeof a, "%d %d %d %d %d", x1, y1, x2, y2, z);
    Obj *s = obj_new_args("RCHotSpot", a);
    if (s) { s->cursor = cursor; s->on_event = fn; s->event_ctx = d; }
    return s;
}
static Obj *character(K1 *d, int set, int z, int head, int body, int arms, int cursor) {
    Obj *c = mg_char(set, z);
    if (!c) return NULL;
    if (head) mg_char_layer(c, "setHead", head);
    if (body) mg_char_layer(c, "setBody", body);
    if (arms) mg_char_layer(c, "setArms", arms);
    c->cursor = cursor; c->on_event = on_char; c->event_ctx = d;
    return c;
}
static Obj *ambient(int aseq, int z) {
    char a[64]; snprintf(a, sizeof a, "%d %d %d %d 0 0", aseq, AO_COORDS, AO_COORDS, z);
    Obj *o = obj_new_args("RAmbientAnim", a);
    if (o) { obj_set(o, "clickable", 0, NULL, "0"); obj_play(o, "start", 0, NULL, 0); }
    return o;
}
static void k1_tick(Obj *o, uint32_t now) { K1 *d = o->data; (void)now; void (*f)(K1 *) = d->next; if (f) { d->next = NULL; f(d); } }

static int k1_init(Obj *o, int argc, const char **argv) {
    K1 *d = o->data; (void)argc; (void)argv;
    d->self = o; g_k1 = d;
    grp_open("KY1P.grp"); grp_open("KY1.grp");
    g_world.current_scene = 0x2580;
    rec_set_i16(0x960 + 2 * 0x66, 1);
    int n = rec_i16(R_CYCLE);
    d->d6 = n > 0 ? (n - 1) % 5 + 1 : 0;
    d->variant = rec_i16(R_VARIANT);
    if (d->variant < 1 || d->variant > 5) { d->variant = rand() % 5 + 1; rec_set_i16(R_VARIANT, d->variant); }
    int prize_out = rec_i32(R_PRIZE) != 0;

    d->scene = obj_new_args("RScene", "9600");
    if (!d->scene) { log_msg("%s: no RScene", o->cls->name); return -1; }
    d->scene->on_event = on_scene; d->scene->event_ctx = d;
    obj_play(d->scene, "start", 0, NULL, 0);
    if (!load_riddle(d)) return -1;
    d->font = ttf_get("Oldsss__");
    if (!d->font) d->font = ttf_get("CaslTMS_");
    d->show_clues = !prize_out;
    d->clues = mg_canvas(clues_draw, d, 1);

    for (int i = 0; i < 7; i++) {
        d->part[i] = mg_sprite(9622 + i, AO_COORDS, AO_COORDS, 2);
        mg_pic(d->part[i], 0);
        mg_on_click(d->part[i], part_click, d, NULL);
        mg_cursor(d->part[i], prize_out ? 0 : 0x785);
    }
    static const int AMB[3] = { 0x2588, 0x2582, 0x25a4 };
    for (int i = 0; i < 3; i++) d->amb[i] = ambient(AMB[i], 1);
    d->prize = mg_sprite(d->d6 ? 9637 + d->d6 : 0x259d, AO_COORDS, AO_COORDS, 3);
    if (prize_out) prize_last(d);

    d->a = character(d, 0x2583, 4, 0x2587, 0x258d, 0x2591, 0x785);
    d->b = character(d, 0x2584, 4, 0x2586, 0x258e, 0x2592, 0x785);
    mg_char_add_anim(d->b, 0x2594);
    d->lt = character(d, 0x25a5, 4, 0, 0, 0, 0x786);
    mg_char_add_anim(d->lt, 0x2593);

    d->spot_bottom = spot(0, 0x14d, 0x280, 0x1e0, 1, 0x78d, bottom_hit, d);
    d->spot_kit = spot(0xe7, 0x19f, 0x123, 0x1e0, 6, 0, kit_hit, d);
    char rf[16];
    snprintf(rf, sizeof rf, "#%d", d->a ? d->a->id : 0);
    { const char *v[1] = { rf }; obj_play(d->scene, "setToolkitCharacter", 1, v, 0); }
    { const char *v[1] = { "9621" }; obj_play(d->scene, "setToolkitLightAnim", 1, v, 0); }
    snprintf(rf, sizeof rf, "#%d", d->spot_kit ? d->spot_kit->id : 0);
    { const char *v[1] = { rf }; obj_play(d->scene, "setToolkitHotspot", 1, v, 0); }
    { const char *v[1] = { "10" }; obj_play(d->scene, "setToolkitZ", 1, v, 0); }
    d->spot_help = spot(0x1b7, 0x165, 0x1e7, 0x1b9, 6, 0, help_hit, d);
    d->alarm = obj_new_args("RAlarm", "10");
    if (d->alarm) { d->alarm->on_event = on_alarm; d->alarm->event_ctx = d; }
    snd_play(0x2594, 0, 256);

    if (prize_out) { d->state = ST_SOLVED; d->next = prize_drop; }
    else {
        Obj *seq = mg_seq(NULL);
        say_to(seq, d->a, 0x2648);
        say_to(seq, d->b, 0x2649);
        if (!d->d6) say_to(seq, d->b, 0x2658);
        run(d, seq);
    }
    o->visible = 1;
    return 0;
}
static void k1_fini(Obj *o) {
    K1 *d = o->data;
    mg_help_kill();
    if (g_k1 == d) g_k1 = NULL;
    g_tap = -1; g_prize_act = NULL;
    Obj **all[] = { &d->a, &d->b, &d->lt, &d->part[0], &d->part[1], &d->part[2], &d->part[3], &d->part[4], &d->part[5], &d->part[6],
                    &d->amb[0], &d->amb[1], &d->amb[2], &d->prize, &d->clues, &d->spot_kit, &d->spot_help, &d->spot_bottom, &d->alarm, &d->scene };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) del(all[i]);
}
static int k1_get(Obj *o, const char *p, int argc, const char **argv, char *out, int outsz) {
    K1 *d = o->data;
    return d->scene ? obj_get(d->scene, p, argc, argv, out, outsz) : 0;
}
const ObjClass CLS_KY1Scene = { "KY1Scene", sizeof(K1), k1_init, k1_fini, NULL, k1_get, NULL, NULL, NULL, NULL, NULL, k1_tick };
