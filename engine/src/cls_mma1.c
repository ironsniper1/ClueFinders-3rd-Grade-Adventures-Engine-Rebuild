/* MMA1Scene <level 1..5>: the lava bridge. The Stone Guy shows a magic equation ("a ? b = ?"); the player throws
 * berries at the number table, at the tile with the answer. The right tile turns over and shows a letter; when
 * every equation is solved the bridge rises and a click crosses it (goForward). Berries come from the toolkit
 * (drag the level's berries out of it). Rebuilt from 3rdadv32.exe.c: uses_MMA1MagicEquation (the scene's
 * constructor), uses_vtable_Action_35 .. 48 (a tile clicked, the throw's outcome, the next equation, out of
 * berries, the bridge, crossing), MMA1Scene::vf15 (a tool dropped), vf20 (the radio), the destructor (saving),
 * MMA1Table, MMA1MagicEquation, MMA1StoneGuy, MMA1BerryFlight, MMA1Bridge, part_of_vtable_Action_13.
 *
 * Saved per level in the player record (not in practice), at 0xCC + level * 0x32:
 *   i32 bridge up | i32 level completed | i16 berries left | i16 tiles[20] (turned or burned, 0-terminated)
 * and at 0xC4: i16 equation set variant (1..5, picked once) | i32 the intro has been heard. */
#include "mg.h"
#include "common.h"
#include "grp.h"
#include "snd.h"
#include "ttf.h"
#include "world.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int char_rect(Obj *o, int r[4]);
void scene_tool_drop_hook(int (*fn)(void *ctx, int type, int x, int y), void *ctx);
int scene_tool_count(int type);
void scene_toolkit_close(void);
void scene_toolkit_open_now(int z, int pouch);

/* per level (0..4) */
static const short BG[5] = { 9200, 9100, 9201, 9202, 9203 };
static const short TABLE_ART[5] = { 9105, 9103, 9104, 9102, 9106 };
static const short COUNTER[5] = { 9173, 9172, 9174, 9175, 9176 };
static const short LAND_RIGHT[5] = { 9126, 9128, 9132, 9181, 9182 };
static const short TURN_ANIM[5] = { 9178, 9177, 9179, 9180, 9144 };
static const short TURNED_ART[5] = { 9189, 9188, 9190, 9191, 9192 };
static const short LAND_OTHER[5] = { 9183, 9130, 9184, 9185, 9186 };
static const short FLIGHT[5] = { 9129, 9112, 9113, 9111, 9204 };
static const short RISE[5] = { 9148, 9134, 9152, 9156, 9160 };
static const short BRIDGE[5] = { 9136, 9135, 9137, 9138, 9139 };
static const short BRIDGE_SND[5] = { 9135, 9134, 9136, 9137, 9138 };
static const short INTRO[5] = { 9318, 9311, 9317, 9316, 9315 };
static const short NO_BERRIES[5] = { 9323, 9313, 9324, 9325, 9326 };
static const short FINISHED[5] = { 9353, 9411, 9412, 9413, 9414 };
static const short FINISHED2[5] = { 9419, 9420, 9421, 9422, 0 };
static const short CROSS[5] = { 9356, 9357, 9358, 9359, 9360 };
/* per math level (1..4) */
static const short EXPLAIN[4] = { 9303, 9303, 9304, 9306 };
static const short OTHER_OP[4] = { 9348, 9348, 9349, 9349 };
static const short BURNT[4] = { 9350, 9350, 9372, 9374 };
static const short RIGHT[7] = { 9347, 9369, 9370, 9371, 9452, 9453, 9454 };

enum { T_NONE, T_TURNED, T_BURNED };
enum { R_RIGHT, R_OTHER, R_LETTER, R_BURN };
enum { Z_TABLE = 6, Z_NUMBERS = 7, Z_BRIDGE = 8, Z_SG = 9, Z_DISPLAY = 11, Z_SG_FACE = 12, Z_LAND = 16,
       Z_SANTIAGO = 19, Z_JONI = 20, Z_LT = 21, Z_FLIGHT = 22, Z_KIT = 23, Z_BUTTON = 24, Z_LAPTRAP = 36 };
#define MAXEQ 32

typedef struct { short a, b, c; char op; } Eq;

typedef struct M1 {
    Obj *self;
    int lvl, practice, math, variant, was_done, was_completed, seen;
    Obj *scene;                                 /* the RScene inside: queue, toolkit, LapTrap, keys */
    Obj *santiago, *joni, *lt, *sg, *eyes, *mouth;
    Obj *table_art, *table, *eqdisp, *opsdisp, *counter, *bridge;
    Obj *land_right, *land_other, *burn, *turned, *turn, *flight;
    Obj *amb_done, *fidgets;
    Obj *spot_back, *spot_cross, *spot_lava, *spot_kit, *spot_radio, *btn_map;
    int snd_lava;
    /* the table */
    int first, x0, y0, cell, rect[4];
    char letter[100]; char comma[100]; unsigned char tile[100];
    /* the equations */
    Eq eq[MAXEQ]; int neq, cur, finished, show_answer; char op_shown;
    int eqA[4], eqB[4];
    /* play */
    int berries, state, toggle, result, target, help, bridge_up, busy, radio, thrown, sg_toggle;
    int eyes_open, mouth_open;
    Obj *eye_act, *mouth_act, *fly_act; int fly_i, fly_sx, fly_sy; uint32_t fly_due;
    void (*next)(struct M1 *d);
    Font *font;
    uint8_t ink;
} M1;

#define LBASE(d) (0xCC + (d)->lvl * 0x32)
#define GBASE 0xC4

static int rnd(int n) { return n > 0 ? rand() % n : 0; }
static void del(Obj **o) { if (*o) { obj_delete(*o); *o = NULL; } }
static void fire(M1 *d, const char *ev) { obj_fire(d->self, ev); }

/* ================================================================ the equation set (M1DS <math*10 + level*100 + variant>)
 * "//" comments; letter tiles ("T 5", or "5 T", a letter may carry a ","), "."; the tiles turned at the start, ".";
 * the equations "a b c", "." (the operation is the one that fits: part_of_AOBackground_ctor_or_dtor_script_start_11) */
static int next_tok(const char **p, const char *end, char *out, int n) {
    const char *s = *p;
    for (;;) {
        while (s < end && (unsigned char)*s <= ' ') s++;
        if (s + 1 < end && s[0] == '/' && s[1] == '/') { while (s < end && *s != '\r' && *s != '\n') s++; continue; }
        break;
    }
    int k = 0;
    while (s < end && (unsigned char)*s > ' ') { if (k < n - 1) out[k++] = *s; s++; }
    out[k] = 0; *p = s;
    return k > 0;
}
static char op_of(int a, int b, int c) {
    if (a + b == c) return '+';
    if (a - b == c) return '-';
    if (a * b == c) return '*';
    if (c * b == a) return '/';
    return 0;
}
static int tile_of(M1 *d, int n) { int i = n - d->first; return i >= 0 && i < 100 ? i : -1; }
static int load_set(M1 *d) {
    int id = d->math * 10 + (d->lvl + 1) * 100 + d->variant;
    const Res *r = grp_find(FOURCC('M', '1', 'D', 'S'), (uint32_t)id);
    if (!r) { log_msg("MMA1: equation set M1DS %d not found", id); return 0; }
    const char *p = (const char *)r->data, *end = p + r->size;
    char a[32], b[32], c[32];
    struct { short n; char l, comma; } let[100]; int nlet = 0;
    short start[100]; int nstart = 0;
    while (next_tok(&p, end, a, sizeof a) && a[0] != '.') {
        if (!next_tok(&p, end, b, sizeof b)) break;
        const char *num = atoi(a) >= 1 ? a : b, *l = atoi(a) >= 1 ? b : a;
        char ch = l[0]; if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
        if (nlet < 100) { let[nlet].n = (short)atoi(num); let[nlet].l = ch; let[nlet].comma = l[1] == ','; nlet++; }
    }
    while (next_tok(&p, end, a, sizeof a) && a[0] != '.') if (nstart < 100) start[nstart++] = (short)atoi(a);
    d->neq = 0;
    while (next_tok(&p, end, a, sizeof a) && a[0] != '.') {
        if (!next_tok(&p, end, b, sizeof b) || !next_tok(&p, end, c, sizeof c)) break;
        if (d->neq < MAXEQ) { Eq *e = &d->eq[d->neq++]; e->a = (short)atoi(a); e->b = (short)atoi(b); e->c = (short)atoi(c); e->op = op_of(e->a, e->b, e->c); }
    }
    if (!d->neq) { log_msg("MMA1: M1DS %d has no equations", id); return 0; }
    d->first = (d->eq[0].a / 100) * 100 + 1;   /* helper_transitionFinished_MMA1MagicEquation_4 */
    for (int i = 0; i < nlet; i++) { int t = tile_of(d, (let[i].n - 1) % 100 + d->first); if (t >= 0) { d->letter[t] = let[i].l; d->comma[t] = let[i].comma; } }
    for (int i = 0; i < nstart; i++) { int t = tile_of(d, (start[i] - 1) % 100 + d->first); if (t >= 0) d->tile[t] = T_TURNED; }
    log_msg("MMA1: level %d, equation set %d (%d equations, tiles from %d)", d->lvl + 1, id, d->neq, d->first);
    return 1;
}
static int solved(M1 *d, int i) { int t = tile_of(d, d->eq[i].c); return t >= 0 && d->tile[t] == T_TURNED; }
static int next_unsolved(M1 *d, int from) { for (int i = from; i < d->neq; i++) if (!solved(d, i)) return i; return -1; }
/* part_of_vtable_Action_13: the answer to the equation with another operation */
static int other_answer(M1 *d, int n) {
    int a = d->eq[d->cur].a, b = d->eq[d->cur].b;
    return a + b == n || a - b == n || (a * b == n && (d->math == 3 || d->math == 5)) || (n * b == a && d->math > 3);
}

/* ================================================================ drawing */
static int centered(Obj *s, int pic, int cx, int cy, int *ox, int *oy) {   /* the origin centring picture `pic` */
    AnimPlayer *p = mg_ap(s);
    if (!p || !p->r.ok || !p->r.a.nseqs) return 0;
    AseqSeq *q = &p->r.a.seqs[0];
    int k = 0, last = -1;
    for (int i = 0; i < q->nsteps; i++) {
        if (q->steps[i].cel < 0) continue;
        last = i;
        if (pic >= 0 && k++ == pic) break;
    }
    if (last < 0) return 0;
    int r[4];
    if (!anim_res_step_rect(&p->r, 0, last, 0, 0, r)) return 0;
    *ox = cx - (r[0] + r[2]) / 2; *oy = cy - (r[1] + r[3]) / 2;
    return last + 1;
}
static void draw_centered(Obj *s, int pic, int cx, int cy, uint8_t *fb, const Clip *clip) {
    int ox, oy, step = centered(s, pic, cx, cy, &ox, &oy);
    if (step) anim_res_draw_step(&mg_ap(s)->r, fb, clip, 0, step - 1, ox, oy);
}
static void text_c(M1 *d, int px, const char *t, int cx, int base, uint8_t *fb, const Clip *clip) {
    if (!d->font) return;
    ttf_draw(d->font, px, fb, SCREEN_W, clip, cx - ttf_text_width(d->font, px, t, -1) / 2, base, t, -1, d->ink);
}
static void tile_center(M1 *d, int t, int *cx, int *cy) {
    *cx = d->x0 + (t % 10) * d->cell + d->cell / 2;
    *cy = d->y0 + (t / 10) * d->cell + d->cell / 2;
}
/* MMA1Table: the numbers first .. first + 99 in a 10 x 10 grid; a turned tile shows its letter, a burnt one the burn */
static void table_draw(void *ctx, Obj *o, uint8_t *fb, const Clip *clip) {
    M1 *d = ctx; (void)o;
    int px = 14, asc = d->font ? ttf_ascent(d->font, px) : 10;
    for (int t = 0; t < 100; t++) {
        int cx, cy; tile_center(d, t, &cx, &cy);
        char s[12];
        if (d->tile[t] == T_TURNED) {
            draw_centered(d->turned, 0, cx, cy, fb, clip);
            if (d->letter[t]) { snprintf(s, sizeof s, "%c%s", d->letter[t], d->comma[t] ? "," : ""); text_c(d, px + 2, s, cx, cy + asc / 2, fb, clip); }
            continue;
        }
        if (d->tile[t] == T_BURNED) { draw_centered(d->burn, -1, cx, cy, fb, clip); continue; }
        snprintf(s, sizeof s, "%d", d->first + t);
        text_c(d, px, s, cx, cy + asc / 2 - 1, fb, clip);
    }
}
static const char *op_text(char op) { return op == '*' ? "x" : op == '/' ? "\xF7" : op == '-' ? "-" : op == '+' ? "+" : ""; }
/* MMA1MagicEquation: "a op b = c" in five columns; the operation once picked (or shown), the answer once found */
static void eq_draw(void *ctx, Obj *o, uint8_t *fb, const Clip *clip) {
    M1 *d = ctx; (void)o;
    if (d->finished || d->cur < 0 || d->cur >= d->neq) return;
    Eq *e = &d->eq[d->cur];
    int px = 18, w = (d->eqA[2] - d->eqA[0]) / 5, base = (d->eqA[1] + d->eqA[3]) / 2 + (d->font ? ttf_ascent(d->font, px) / 2 : 6);
    char a[12], b[12], c[12];
    snprintf(a, sizeof a, "%d", e->a); snprintf(b, sizeof b, "%d", e->b); snprintf(c, sizeof c, "%d", e->c);
    const char *col[5] = { a, op_text(d->show_answer ? e->op : d->op_shown), b, "=", d->show_answer ? c : "" };
    for (int i = 0; i < 5; i++) text_c(d, px, col[i], d->eqA[0] + w * i + w / 2, base, fb, clip);
}
static int nops(M1 *d) { return d->math >= 4 ? 4 : d->math >= 3 ? 3 : 2; }
static void ops_draw(void *ctx, Obj *o, uint8_t *fb, const Clip *clip) {
    M1 *d = ctx; (void)o;
    if (d->finished || d->show_answer) return;
    int px = 24, n = nops(d), w = (d->eqB[2] - d->eqB[0]) / n, base = (d->eqB[1] + d->eqB[3]) / 2 + (d->font ? ttf_ascent(d->font, px) / 2 : 8);
    for (int i = 0; i < n; i++) text_c(d, px, op_text("+-*/"[i]), d->eqB[0] + w * i + w / 2, base, fb, clip);
}
static void ops_click(void *ctx, Obj *o, int x, int y) {
    M1 *d = ctx; (void)o; (void)y;
    if (d->finished || d->show_answer || !scene_click_allowed()) return;
    int n = nops(d), w = (d->eqB[2] - d->eqB[0]) / n, i = w > 0 ? (x - d->eqB[0]) / w : -1;
    if (i >= 0 && i < n) d->op_shown = "+-*/"[i];
}
static void show_counter(M1 *d) {
    if (d->berries > 0) mg_pic(d->counter, 10 - (d->berries > 10 ? 10 : d->berries));
    else mg_show(d->counter, 0);
}

/* ================================================================ the scene's actions */
static void say_to(Obj *seq, Obj *who, int wave) { if (wave > 0) mg_seq_add(seq, mg_speech(who, wave)); }
static Obj *queue_seq(void) { return mg_seq(NULL); }
static void run(M1 *d, Obj *a) {                /* to the back of the scene's queue, which then runs */
    if (!a) return;
    char r[16]; snprintf(r, sizeof r, "#%d", a->id);
    const char *argv[1] = { r };
    obj_play(d->scene, "addToQueueBack", 1, argv, 0);
    obj_delete(a);
    obj_play(d->scene, "startQueue", 0, NULL, 0);
}
/* "then": the next step runs on the scene's next tick (also when the queue is interrupted) */
#define THEN(name, fn) static void name(void *c) { ((M1 *)c)->next = fn; }
static void tick_next(M1 *d) { void (*f)(M1 *) = d->next; if (f) { d->next = NULL; f(d); } }

/* the Stone Guy's eyes and mouth (MMA1StoneGuy): an overlay that plays its change, then rests on the other one */
static void face_set(M1 *d, int eyes, int open) {
    if (eyes) { d->eyes_open = open; Obj *s = d->eyes; AnimPlayer *p = mg_ap(s); if (p) { p->done = NULL; ap_free(p); ap_load(p, open ? 0x2401 : 0x2400, AO_COORDS, AO_COORDS); ap_show_pic(p, 0); } mg_show(s, 1); }
    else { d->mouth_open = open; Obj *s = d->mouth; AnimPlayer *p = mg_ap(s); if (p) { p->done = NULL; ap_free(p); ap_load(p, open ? 0x240a : 0x240b, AO_COORDS, AO_COORDS); ap_show_pic(p, 0); } mg_show(s, 1); }
}
static M1 *g_m1;                                /* the one MMA1Scene (face actions need it after their start) */
static void face_done(void *ctx) {
    int which = (int)(intptr_t)ctx;             /* 0 eyes open, 1 eyes close, 2 mouth open, 3 mouth close */
    M1 *d = g_m1; if (!d) return;
    face_set(d, which < 2, which == 0 || which == 2);
    Obj **act = which < 2 ? &d->eye_act : &d->mouth_act;
    Obj *a = *act; *act = NULL;
    mg_finish(a);
}
static void face_start(M1 *d, Obj *act, int which) {
    int eyes = which < 2, open = which == 0 || which == 2;
    if ((eyes ? d->eyes_open : d->mouth_open) == open) { mg_finish(act); return; }
    if (eyes) { d->eye_act = act; if (open) snd_play(0x23b3, 0, 256); else snd_play(0x23b4, 0, 256); }
    else d->mouth_act = act;
    mg_play(eyes ? d->eyes : d->mouth, face_done, (void *)(intptr_t)which);
}
static void face_halt(M1 *d, int which) {
    Obj **act = which < 2 ? &d->eye_act : &d->mouth_act;
    *act = NULL;
    face_set(d, which < 2, which == 0 || which == 2);
}
static void eo_s(void *c, Obj *a) { face_start(c, a, 0); } static void eo_h(void *c) { face_halt(c, 0); }
static void ec_s(void *c, Obj *a) { face_start(c, a, 1); } static void ec_h(void *c) { face_halt(c, 1); }
static void mo_s(void *c, Obj *a) { face_start(c, a, 2); } static void mo_h(void *c) { face_halt(c, 2); }
static void mc_s(void *c, Obj *a) { face_start(c, a, 3); } static void mc_h(void *c) { face_halt(c, 3); }
static Obj *eyes_open(M1 *d) { return mg_call(eo_s, eo_h, d); }
static Obj *eyes_close(M1 *d) { return mg_call(ec_s, ec_h, d); }
static Obj *mouth_open(M1 *d) { return mg_call(mo_s, mo_h, d); }
static Obj *mouth_close(M1 *d) { return mg_call(mc_s, mc_h, d); }
/* SGOpenEyes, SGCloseMouth, the speeches, SGOpenMouth */
static void sg_says(M1 *d, Obj *seq, const int *waves, int n) {
    mg_seq_add(seq, eyes_open(d)); mg_seq_add(seq, mouth_close(d));
    for (int i = 0; i < n; i++) say_to(seq, d->sg, waves[i]);
    mg_seq_add(seq, mouth_open(d));
}

static void do_open_kit(void *c) { (void)c; scene_toolkit_open_now(Z_KIT, 0); }
static void do_close_kit(void *c) { (void)c; scene_toolkit_close(); }
static int have_tool(M1 *d) { return d->practice || scene_tool_count(d->lvl) > 0; }

/* out of berries: Santiago says so, the toolkit opens; Joni says what to do (uses_vtable_Action_39 / the ctor) */
static void out_of_berries(M1 *d, Obj *seq, int first, int second) {
    say_to(seq, d->santiago, first); say_to(seq, d->santiago, second);
    mg_seq_add(seq, mg_now(do_open_kit, d));
    if (!have_tool(d)) {
        say_to(seq, d->joni, 0x2471); say_to(seq, d->joni, 0x24a1); say_to(seq, d->joni, 0x24a2);
        mg_seq_add(seq, mg_now(do_close_kit, d));
    } else { say_to(seq, d->joni, 0x2470); say_to(seq, d->joni, 0x24a0); }
}

/* ---- the berry flight (MMA1BerryFlight): ten steps from the thrower to the tile, the berry getting smaller */
static void fly_place(M1 *d) {
    int tx, ty; tile_center(d, d->target, &tx, &ty);
    int n = mg_npics(d->flight); if (n < 1) n = 1;
    int i = d->fly_i, pic = n - n * i / 10; if (pic < 1) pic = 1;
    int ox, oy;
    if (centered(d->flight, pic - 1, d->fly_sx + (tx - d->fly_sx) * i / 10, d->fly_sy + (ty - d->fly_sy) * i / 10, &ox, &oy)) mg_place(d->flight, ox, oy);
    mg_pic(d->flight, pic - 1);
}
static void fly_start(void *c, Obj *a) {
    M1 *d = c;
    d->fly_act = a; d->fly_i = 0; d->fly_due = obj_now + 40;
    fly_place(d);
}
static void fly_halt(void *c) { M1 *d = c; d->fly_act = NULL; mg_show(d->flight, 0); }
static void fly_tick(M1 *d, uint32_t now) {
    if (!d->fly_act || (int32_t)(now - d->fly_due) < 0) return;
    d->fly_due = now + 40;
    if (++d->fly_i >= 10) { Obj *a = d->fly_act; d->fly_act = NULL; mg_show(d->flight, 0); mg_finish(a); return; }
    fly_place(d);
}
/* ---- the landing, centred on the tile, then the tile turns or burns */
static Obj *landing_sprite(M1 *d) { return d->result == R_OTHER ? d->land_other : d->result == R_BURN ? d->burn : d->land_right; }
static void land_done(void *ctx) { Obj *a = ctx; M1 *d = g_m1; if (d && d->result != R_BURN) mg_show(landing_sprite(d), 0); mg_finish(a); }
static void land_start(void *c, Obj *a) {
    M1 *d = c; Obj *s = landing_sprite(d);
    int cx, cy, ox, oy; tile_center(d, d->target, &cx, &cy);
    if (centered(s, 0, cx, cy, &ox, &oy)) mg_place(s, ox, oy);
    mg_play(s, land_done, a);
}
static void land_halt(void *c) { M1 *d = c; Obj *s = landing_sprite(d); AnimPlayer *p = mg_ap(s); if (p) { p->done = NULL; ap_stop(p); } mg_show(s, 0); }
static void turn_done(void *ctx) { Obj *a = ctx; M1 *d = g_m1; if (d) { d->tile[d->target] = T_TURNED; mg_show(d->turn, 0); } mg_finish(a); }
static void turn_start(void *c, Obj *a) {
    M1 *d = c;
    int cx, cy, ox, oy; tile_center(d, d->target, &cx, &cy);
    if (!mg_ap(d->turn)) { turn_done(a); return; }
    if (centered(d->turn, 0, cx, cy, &ox, &oy)) mg_place(d->turn, ox, oy);
    mg_play(d->turn, turn_done, a);
}
static void turn_halt(void *c) { M1 *d = c; AnimPlayer *p = mg_ap(d->turn); if (p) { p->done = NULL; ap_stop(p); } mg_show(d->turn, 0); d->tile[d->target] = T_TURNED; }
static void do_burn(void *c) { M1 *d = c; mg_show(d->burn, 0); d->tile[d->target] = T_BURNED; }

static void step37(M1 *d); static void step38(M1 *d); static void step39(M1 *d); static void step40(M1 *d); static void step42(M1 *d);
THEN(then37, step37) THEN(then38, step38) THEN(then39, step39) THEN(then40, step40) THEN(then42, step42)

/* uses_vtable_Action_35: a tile clicked */
static void tile_click(void *ctx, Obj *o, int x, int y) {
    M1 *d = ctx; (void)o;
    if (d->state != 1 || d->finished || d->busy || !scene_click_allowed()) return;
    if (x < d->x0 || y < d->y0 || x > d->rect[2] - 4 || y > d->rect[3] - 7) return;
    int col = (x - d->x0) / d->cell, row = (y - d->y0) / d->cell;
    if (col > 9 || row > 9) return;
    int t = row * 10 + col;
    if (d->tile[t] == T_TURNED) return;
    Obj *seq = queue_seq();
    if (d->berries < 1) {                       /* no berries: they say so, by turns */
        if (!d->toggle) say_to(seq, d->joni, have_tool(d) ? 0x2462 : 0x24ba);
        else { say_to(seq, d->santiago, 0x246f); say_to(seq, d->santiago, have_tool(d) ? 0x24a3 : 0x24bb); }
        d->toggle = !d->toggle;
        run(d, seq);
        return;
    }
    snd_play(0x23a5, 0, 256);
    d->thrown = 1;
    d->busy = 1;                                /* until the Stone Guy has had his say (step39) */
    d->berries--; show_counter(d);
    d->target = t;
    int n = d->first + t;
    d->result = n == d->eq[d->cur].c ? R_RIGHT : other_answer(d, n) ? R_OTHER : d->letter[t] ? R_LETTER : R_BURN;
    log_msg("MMA1: berry at %d (%s), %d left", n, (const char *[]){ "right", "another operation", "a letter", "burnt" }[d->result], d->berries);
    int joni = rnd(2), r[4] = { 0 };
    Obj *who = joni ? d->joni : d->santiago;
    char_rect(who, r);
    d->fly_sx = joni ? r[0] + 8 : r[0] + 0x13; d->fly_sy = joni ? r[1] - 5 : r[1] - 0xc;
    Obj *throw = mg_par(mg_char_anim(who, joni ? 0x23c9 : 0x23a7),
                        mg_seq(mg_delay_ms(300), mg_sound(0x23a6), mg_call(fly_start, fly_halt, d), NULL), NULL);
    mg_seq_add(seq, throw);
    mg_seq_add(seq, mg_call(land_start, land_halt, d));
    if (d->result == R_RIGHT || d->result == R_LETTER) mg_seq_add(seq, mg_call(turn_start, turn_halt, d));
    else if (d->result == R_BURN) mg_seq_add(seq, mg_now(do_burn, d));
    Obj *all = queue_seq();
    mg_seq_add(all, mg_noint(seq));
    mg_seq_add(all, mg_now(then37, d));
    run(d, all);
}

static void do_reveal(void *c) { ((M1 *)c)->show_answer = 1; }
/* uses_vtable_Action_37: what the Stone Guy says to the throw */
static void step37(M1 *d) {
    Obj *seq = queue_seq();
    if (d->result == R_RIGHT) {
        int nx = next_unsolved(d, 0);
        if (nx < 0) d->finished = 1;            /* every equation solved (0x111) */
        mg_seq_add(seq, mg_now(do_reveal, d));
        int w = RIGHT[rnd(7)];
        sg_says(d, seq, &w, 1);
        mg_seq_add(seq, mg_now(then38, d));
    } else {
        int w = d->result == R_OTHER ? OTHER_OP[d->math - 1] : d->result == R_LETTER ? 0x2487 : BURNT[d->math - 1];
        sg_says(d, seq, &w, 1);
        mg_seq_add(seq, mg_now(then39, d));
    }
    run(d, seq);
}
static void do_next_eq(void *c) {
    M1 *d = c;
    int nx = next_unsolved(d, 0);
    if (nx >= 0) d->cur = nx;
    d->show_answer = 0; d->op_shown = 0;
}
/* uses_vtable_Action_38: the next equation, or the end */
static void step38(M1 *d) {
    Obj *seq = queue_seq();
    if (!d->finished) {
        Obj *t = mg_seq(eyes_close(d), mg_par(mg_sound(0x23ac), mg_anim_act(0x23ad, Z_SG_FACE + 1, 0), NULL),
                        mg_now(do_next_eq, d), eyes_open(d), NULL);
        mg_seq_add(seq, mg_noint(t));
        mg_seq_add(seq, mg_now(then39, d));
    } else {
        if (!d->practice) {
            int w[2] = { FINISHED[d->lvl], d->lvl < 4 ? FINISHED2[d->lvl] : 0 };
            sg_says(d, seq, w, 2);
        }
        mg_seq_add(seq, mg_now(then40, d));
    }
    run(d, seq);
}
/* uses_vtable_Action_39: out of berries? */
static void step39(M1 *d) {
    d->busy = 0;
    if (d->berries >= 1) return;
    Obj *seq = queue_seq();
    out_of_berries(d, seq, 0x2488, 0x2467);
    if (!have_tool(d)) { int w = 0x24c2; sg_says(d, seq, &w, 1); }
    run(d, seq);
}
/* uses_vtable_Action_40: the bridge rises */
static void do_hide_table(void *c) { M1 *d = c; mg_show(d->table, 0); mg_show(d->table_art, 0); mg_show(d->eqdisp, 0); mg_show(d->opsdisp, 0); mg_show(d->spot_lava, 0); }
static void bridge_done(void *ctx) { Obj *a = ctx; mg_finish(a); }
static void bridge_start(void *c, Obj *a) { M1 *d = c; snd_play((uint32_t)BRIDGE_SND[d->lvl], 0, 256); mg_play(d->bridge, bridge_done, a); }
static void bridge_halt(void *c) { M1 *d = c; AnimPlayer *p = mg_ap(d->bridge); if (p) { p->done = NULL; ap_show_pic(p, 999); } mg_show(d->bridge, 1); }
static void do_bridge_up(void *c) {
    M1 *d = c;
    d->bridge_up = 1; d->state = 2;
    mg_show(d->spot_cross, 1);
    if (d->amb_done) obj_play(d->amb_done, "start", 0, NULL, 0);
}
static void step40(M1 *d) {
    int w = 0x248a;
    Obj *t = mg_seq(mg_now(do_hide_table, d), mg_anim_act(RISE[d->lvl], Z_BRIDGE, 0x23ad), mg_call(bridge_start, bridge_halt, d), NULL);
    sg_says(d, t, &w, 1);
    mg_seq_add(t, eyes_close(d));
    say_to(t, d->santiago, 0x248b);
    Obj *seq = queue_seq();
    mg_seq_add(seq, mg_noint(t));
    mg_seq_add(seq, mg_now(do_bridge_up, d));
    run(d, seq);
}
/* uses_vtable_Action_41: the bridge clicked: one of them says something, then they cross */
static void cross_click(void *ctx, Obj *o, const char *ev) {
    M1 *d = ctx; (void)o;
    if (strcmp(ev, "hit") || d->state < 2 || d->state == 4 || !scene_click_allowed()) return;
    d->state = 4;
    int i = rnd(5);
    Obj *who = i == 0 || i == 2 ? d->joni : i == 3 ? d->lt : d->santiago;
    Obj *seq = queue_seq();
    mg_seq_add(seq, mg_noint(mg_seq(mg_speech(who, CROSS[i]), NULL)));
    mg_seq_add(seq, mg_now(then42, d));
    run(d, seq);
}
static void do_forward(void *c) { M1 *d = c; if (d->practice) g_world.prior_scene = 0x238c + d->lvl; fire(d, d->practice ? "gotoPracticeMap" : "goForward"); }
/* uses_vtable_Action_42: across; the next interlude movie the first time (not after the last level) */
static void step42(M1 *d) {
    Obj *seq = queue_seq();
    mg_seq_add(seq, mg_noint(mg_par(mg_char_anim(d->santiago, 0x2407), mg_char_anim(d->joni, 0x2408), mg_char_anim(d->lt, 0x2409), NULL)));
    if (!d->practice && d->lvl != 4 && !d->was_completed) {
        int n = rec_i32(0x95A) + 1;
        if (n < 9) {
            char f[32]; snprintf(f, sizeof f, "MVInt%02d.smk", n);
            mg_seq_add(seq, mg_movie(f));
            rec_set_i32(0x95A, n);
        }
    }
    mg_seq_add(seq, mg_now(do_forward, d));
    run(d, seq);
}
/* uses_vtable_Action_43: back the way they came */
static void do_back(void *c) { M1 *d = c; g_world.prior_scene = 0x238c + d->lvl; fire(d, "goBack"); }
static void back_click(void *ctx, Obj *o, const char *ev) {
    M1 *d = ctx; (void)o;
    if (strcmp(ev, "hit") || d->state == 4 || !scene_click_allowed()) return;
    d->state = 4;
    Obj *seq = queue_seq();
    mg_seq_add(seq, mg_noint(mg_par(mg_char_anim(d->santiago, 0x239a), mg_char_anim(d->joni, 0x239b), mg_char_anim(d->lt, 0x239c), NULL)));
    mg_seq_add(seq, mg_now(do_back, d));
    run(d, seq);
}
/* uses_vtable_Action_44: the lava clicked */
static void lava_click(void *ctx, Obj *o, const char *ev) {
    M1 *d = ctx; (void)o;
    if (strcmp(ev, "hit") || d->state == 4 || !scene_click_allowed()) return;
    Obj *seq = queue_seq(); say_to(seq, d->santiago, 0x2498); run(d, seq);
}
static void map_click(void *ctx, Obj *o, int x, int y) {
    M1 *d = ctx; (void)o; (void)x; (void)y;
    if (d->state == 4 || !scene_click_allowed()) return;
    g_world.prior_scene = 0x238c + d->lvl;   /* uses_gotoPracticeMap */
    fire(d, "gotoPracticeMap");
}
static void kit_hit(void *ctx, Obj *o, const char *ev) {
    M1 *d = ctx; (void)o;
    if (!strcmp(ev, "hit") && d->state != 4) obj_play(d->scene, "toggleToolkit", 0, NULL, 0);
}
static void do_laptrap(void *c) { M1 *d = c; const char *argv[1] = { "36" }; obj_play(d->scene, "openLaptrap", 1, argv, 0); }
static void lt_click(void *ctx, Obj *o, const char *ev) {
    M1 *d = ctx; (void)o;
    if (strcmp(ev, "clicked") || d->state == 4 || d->practice) return;
    run(d, mg_seq(mg_char_anim(d->lt, 0x239d), mg_now(do_laptrap, d), NULL));
}
/* MMA1Scene::vf20: the radio opens the help screen (RadioHelpScene: Help.grp's two helpers, l and r) and they give a
 * hint for where things stand; radio (field_0x11d) steps through each set of hints */
static void radio_hit(void *ctx, Obj *o, const char *ev) {
    M1 *d = ctx; (void)o;
    if (strcmp(ev, "hit") || d->state < 1 || d->state > 3 || !scene_click_allowed()) return;
    Obj *l, *r, *seq = mg_help_open(d->joni, 0x239e, &l, &r);
#define SAY(who, ...) do { static const int w_[] = { __VA_ARGS__ }; for (size_t i_ = 0; i_ < sizeof w_ / sizeof w_[0]; i_++) say_to(seq, who, w_[i_]); } while (0)
    if (d->state == 2) { if (!d->radio) SAY(l, 0x24c8); else SAY(r, 0x24c9); d->radio = !d->radio; }
    else if (d->state == 3) SAY(r, 0x24d1);
    else if (d->berries < 1) {
        if (!have_tool(d)) SAY(l, 0x24d0);
        else if (d->lvl == 0 && !d->thrown) {           /* the first time: how the tool and the berries work */
            if (d->math <= 2) {
                if (d->radio == 0) SAY(l, 0x24d3, 0x24d4, 0x24d5);
                else if (d->radio == 1) SAY(r, 0x24a4, 0x24a5, 0x24a6, 0x2473);
                else SAY(l, 0x2474, 0x24a7, 0x24a8, 0x2475);
            } else {
                if (d->radio == 0) { SAY(l, 0x24d6); say_to(seq, l, d->math == 3 ? 0x24d7 : 0x24d8); SAY(l, 0x24d5); }
                else if (d->radio == 1) SAY(r, 0x24a9, 0x24aa, 0x24ab, 0x2477);
                else SAY(l, 0x2478, 0x24ac, 0x24ad, 0x2479);
            }
            d->radio = (d->radio + 1) % 3;
        } else SAY(l, 0x24ca);
    } else {                                            /* how to find the answers, by math level */
        if (d->math < 3) {
            if (d->radio == 0) SAY(r, 0x2491, 0x24ae, 0x24af, 0x24b0);
            else if (d->radio == 1) SAY(l, 0x2492, 0x24b1, 0x24b2);
            else SAY(r, 0x2493, 0x24b3, 0x24b4, 0x2494);
        } else {
            if (d->radio == 0) SAY(r, 0x24b5, 0x24b6, 0x24b7);
            else if (d->radio == 1) SAY(l, 0x2496, 0x24b8, 0x24b9);
            else SAY(r, 0x2493, 0x24b3, 0x24b4, 0x2494);
        }
        d->radio = (d->radio + 1) % 3;
    }
#undef SAY
    mg_help_close(seq);
    run(d, mg_noint(seq));
}/* MMA1Scene::vf15: a tool dragged out of the toolkit */
static int tool_drop(void *ctx, int type, int x, int y) {
    M1 *d = ctx; (void)x; (void)y;
    snd_play(0x23a4, 0, 256);
    Obj *seq = queue_seq(); int ok = 0;
    if (type == d->lvl && d->berries < 1 && d->state == 1) {
        d->berries = 10; show_counter(d);
        scene_toolkit_close();
        int left = 0; for (int i = 0; i < d->neq; i++) left += !solved(d, i);
        say_to(seq, d->joni, left == d->neq ? 0x247b : left == 1 ? 0x24da : 0x24d9);
        d->toggle = 0; ok = 1;
        log_msg("MMA1: 10 berries");
    } else if (type == d->lvl) say_to(seq, d->santiago, 0x247c);
    else say_to(seq, d->santiago, type >= 0 && type <= 4 ? 0x247a : 0x24f3);
    run(d, seq);
    return ok;
}

/* ================================================================ making the scene (uses_MMA1MagicEquation) */
static void on_scene(void *ctx, Obj *o, const char *ev) {   /* the RScene's events */
    M1 *d = ctx; (void)o;
    if (!strcmp(ev, "goToSignin")) fire(d, "gotoSignIn");
    else if (!strcmp(ev, "goToMapScene")) fire(d, "gotoMapScene");
}
static Obj *spot(int x1, int y1, int x2, int y2, int z, int cursor, void (*fn)(void *, Obj *, const char *), M1 *d) {
    char a[64]; snprintf(a, sizeof a, "%d %d %d %d %d", x1, y1, x2, y2, z);
    Obj *s = obj_new_args("RCHotSpot", a);
    if (s) { s->cursor = cursor; s->on_event = fn; s->event_ctx = d; }
    return s;
}
/* uses_vtable_Action_48: the Stone Guy clicked; sg_toggle is the original's byte at 0x11c */
static void sg_click(M1 *d) {
    if (d->state < 1 || d->state > 3 || !scene_click_allowed()) return;
    static const short BY_LVL[3][5] = { { 9318, 9311, 9317, 9316, 9315 }, { 9435, 9436, 9437, 9438, 9439 }, { 9441, 9442, 9443, 9444, 9445 } };
    static const short BY_LVL2[3] = { 0x2460, 0x24e0, 0x24e6 };                 /* DAT_0052baf6 / bb00 / bb0a, then these */
    static const short HOW_A[4] = { 9447, 9447, 9448, 9449 }, HOW_B[4] = { 9303, 9303, 9304, 9306 };   /* DAT_0052bb1c / bb14 */
    Obj *seq = queue_seq();
    mg_seq_add(seq, eyes_open(d)); mg_seq_add(seq, mouth_close(d));
    if (d->state == 1) {
        if (d->berries < 1) {
            if (!d->sg_toggle) { int k = rnd(3); say_to(seq, d->sg, BY_LVL[k][d->lvl]); say_to(seq, d->sg, BY_LVL2[k]); }
            else say_to(seq, d->sg, 0x2468);
        } else if (!d->sg_toggle) { say_to(seq, d->sg, HOW_A[d->math - 1]); say_to(seq, d->sg, 0x24ea); say_to(seq, d->sg, 0x24eb); }
        else say_to(seq, d->sg, HOW_B[d->math - 1]);
        mg_seq_add(seq, mouth_open(d));
    } else {
        say_to(seq, d->sg, d->state == 3 ? 0x24bd : d->sg_toggle ? 0x246a : 0x248a);
        mg_seq_add(seq, mouth_open(d)); mg_seq_add(seq, eyes_close(d));
    }
    if (d->state != 3) d->sg_toggle = !d->sg_toggle;
    run(d, seq);
}
static void on_char(void *ctx, Obj *o, const char *ev) {
    M1 *d = ctx;
    if (o == d->lt) lt_click(ctx, o, ev);
    else if (o == d->sg && !strcmp(ev, "clicked") && !d->busy) sg_click(d);
}
static Obj *character(M1 *d, int set, int z, int head, const int *anims, int n, int cursor) {
    Obj *c = mg_char(set, z);
    if (!c) return NULL;
    mg_char_layer(c, "setHead", head);
    for (int i = 0; i < n; i++) mg_char_add_anim(c, anims[i]);
    c->cursor = cursor; c->on_event = on_char; c->event_ctx = d;
    return c;
}
static Obj *ambient(int aseq, int z, int interval, int sfx) {
    char a[64]; snprintf(a, sizeof a, "%d %d %d %d %d %d", aseq, AO_COORDS, AO_COORDS, z, interval, sfx);
    Obj *o = obj_new_args("RAmbientAnim", a);
    if (o) { obj_set(o, "clickable", 0, NULL, "0"); }
    return o;
}

static void m1_tick(Obj *o, uint32_t now) { M1 *d = o->data; fly_tick(d, now); tick_next(d); }

static int m1_init(Obj *o, int argc, const char **argv) {
    M1 *d = o->data;
    d->self = o; g_m1 = d;
    d->lvl = arg_int(argc, argv, 0, 1) - 1;
    if (d->lvl < 0 || d->lvl > 4) d->lvl = 0;
    d->practice = g_world.in_practice;
    d->math = rec_i16(d->practice ? 0x32 : 0x28);
    if (d->math < 1) d->math = 1;
    if (d->math > 4) d->math = 4;
    d->cur = -1;
    char g[24]; snprintf(g, sizeof g, "MMA1-%dP.grp", d->lvl + 1);
    grp_open(g); grp_open("MMA1.grp");
    d->font = ttf_get("CaslTMS_");
    if (!d->practice) { g_world.current_scene = 0x23f0; rec_set_i16(0x960 + 2 * 0x65, 1); }
    int L = LBASE(d);
    d->was_done = !d->practice && rec_i32(L) != 0;
    d->was_completed = !d->practice && rec_i32(L + 4) != 0;
    if (d->practice) d->variant = rnd(5) + 1;
    else { d->variant = rec_i16(GBASE + 2); if (d->variant < 1 || d->variant > 5) { d->variant = rnd(5) + 1; rec_set_i16(GBASE + 2, d->variant); } }

    /* the scene picture, its queue, toolkit and LapTrap */
    char a[32]; snprintf(a, sizeof a, "%d", BG[d->lvl]);
    d->scene = obj_new_args("RScene", a);
    if (!d->scene) return -1;
    d->scene->on_event = on_scene; d->scene->event_ctx = d;
    obj_play(d->scene, "start", 0, NULL, 0);
    d->snd_lava = snd_play(0x23a0, 1, 256);
    if (!load_set(d)) return -1;

    /* the background animations */
    Obj *amb[5] = { ambient(0x2393, 3, 0, 0), ambient(0x23fc, 3, 0, 0), ambient(0x23e3, 2, 0, 0), ambient(0x23fd, 2, 0, 0), ambient(0x2402, 0xe, 0, 0) };
    for (int i = 0; i < 5; i++) if (amb[i]) { obj_play(amb[i], "start", 0, NULL, 0); obj_delete(amb[i]); }
    d->amb_done = ambient(0x2403, 4, 0x3c, 0x23b5);

    /* the table */
    d->table_art = mg_sprite(TABLE_ART[d->lvl], AO_COORDS, AO_COORDS, Z_TABLE);
    mg_pic(d->table_art, 0);
    if (!mg_rect(d->table_art, d->rect)) { d->rect[0] = 179; d->rect[1] = 68; d->rect[2] = 458; d->rect[3] = 350; }
    d->x0 = d->rect[0] + 5; d->y0 = d->rect[1] + 5; d->cell = (d->rect[2] - d->rect[0] - 9) / 10;
    d->turned = mg_sprite(TURNED_ART[d->lvl], 0, 0, Z_NUMBERS);
    d->burn = mg_sprite(0x23ab, 0, 0, Z_LAND);
    d->land_right = mg_sprite(LAND_RIGHT[d->lvl], 0, 0, Z_LAND);
    d->land_other = mg_sprite(LAND_OTHER[d->lvl], 0, 0, Z_LAND);
    d->turn = mg_sprite(TURN_ANIM[d->lvl], 0, 0, Z_LAND);
    d->flight = mg_sprite(FLIGHT[d->lvl], 0, 0, Z_FLIGHT);
    d->table = mg_canvas(table_draw, d, Z_NUMBERS);
    mg_on_click(d->table, tile_click, d, d->rect);

    /* what was done here before */
    if (!d->practice) {
        for (int i = 0; i < 20; i++) {
            int n = rec_i16(L + 0xA + 2 * i);
            if (!n) break;
            int t = tile_of(d, (n - 1) % 100 + d->first);
            if (t >= 0) { d->tile[t] = d->letter[t] ? T_TURNED : T_BURNED; d->seen = 1; }
        }
        d->berries = rec_i16(L + 8);
        if (d->berries) d->seen = 1;
    }
    d->cur = next_unsolved(d, 0);
    if (d->cur < 0) { d->cur = 0; d->finished = 1; }

    /* the Stone Guy and his equation */
    d->sg = mg_char(0x23fe, Z_SG);
    if (d->sg) { mg_char_layer(d->sg, "setHead", 0x23ff); mg_char_layer(d->sg, "setBody", 0x23fe); d->sg->cursor = 0x785; d->sg->on_event = on_char; d->sg->event_ctx = d; }
    d->eyes = mg_sprite(0x2400, AO_COORDS, AO_COORDS, Z_SG_FACE);
    d->mouth = mg_sprite(0x240a, AO_COORDS, AO_COORDS, Z_SG_FACE);
    face_set(d, 1, 0); face_set(d, 0, 1);
    int r[4] = { 400, 100, 600, 300 };
    if (d->sg) char_rect(d->sg, r);
    d->eqA[0] = r[0] + 0x18; d->eqA[1] = r[1] + 0x11; d->eqA[2] = r[0] + 0x8c; d->eqA[3] = r[1] + 0x23;
    d->eqB[0] = r[0] + 0x27; d->eqB[1] = r[1] + 0x6e; d->eqB[2] = r[0] + 0x78; d->eqB[3] = r[1] + 0x80;
    d->eqdisp = mg_canvas(eq_draw, d, Z_DISPLAY);
    d->opsdisp = mg_canvas(ops_draw, d, Z_DISPLAY);
    mg_on_click(d->opsdisp, ops_click, d, d->eqB);

    /* the berries left, the bridge */
    d->counter = mg_sprite(COUNTER[d->lvl], AO_COORDS, AO_COORDS, 0x10);
    show_counter(d);
    d->bridge = mg_sprite(BRIDGE[d->lvl], AO_COORDS, AO_COORDS, Z_BRIDGE);
    int bridge_r[4] = { 0, 0, 640, 350 };
    if (mg_ap(d->bridge)) { ap_show_pic(mg_ap(d->bridge), 0); mg_rect(d->bridge, bridge_r); }

    /* the three of them */
    static const int SA[] = { 0x23a7, 0x239a, 0x2407, 0x2404, 0x23ea, 0x23eb };
    static const int JA[] = { 0x23c9, 0x239b, 0x2408, 0x2405, 0x23ec, 0x23ed, 0x239e };
    static const int LA[] = { 0x239c, 0x2409, 0x2406, 0x239d, 0x23ee, 0x23ef };
    d->santiago = character(d, 0x2394, Z_SANTIAGO, 0x23a0, SA, 6, 0x785);
    d->joni = character(d, 0x2395, Z_JONI, 0x23a1, JA, 7, 0);
    d->lt = character(d, 0x23e9, Z_LT, 0x23b4, LA, 6, 0x786);
    d->fidgets = obj_new("FidgetManager", 0, NULL);
    const int FID[6] = { 0x23ea, 0x23eb, 0x23ec, 0x23ed, 0x23ee, 0x23ef };
    for (int i = 0; d->fidgets && i < 6; i++) {
        char fa[48]; Obj *ch = i < 2 ? d->santiago : i < 4 ? d->joni : d->lt;
        snprintf(fa, sizeof fa, "#%d 7 %d", ch ? ch->id : 0, FID[i]);
        Obj *act = obj_new_args("CharacterAction", fa);
        if (!act) continue;
        char ref[16]; snprintf(ref, sizeof ref, "#%d", act->id);
        const char *fv[2] = { ref, "10" };
        obj_play(d->fidgets, "add", 2, fv, 0);
        obj_delete(act);
    }
    if (d->fidgets) obj_play(d->fidgets, "start", 0, NULL, 0);

    /* the toolkit on Santiago, the radio on Joni */
    int sr[4] = { 0 }, jr[4] = { 0 };
    char_rect(d->santiago, sr); char_rect(d->joni, jr);
    d->spot_kit = spot(sr[0], sr[1] + 0x1d, sr[0] + 0x1e, sr[1] + 0x30, 0x19, 0, kit_hit, d);
    char ref[16];
    snprintf(ref, sizeof ref, "#%d", d->santiago ? d->santiago->id : 0);
    { const char *v[1] = { ref }; obj_play(d->scene, "setToolkitCharacter", 1, v, 0); }
    { const char *v[1] = { "9119" }; obj_play(d->scene, "setToolkitLightAnim", 1, v, 0); }   /* 0x239f */
    snprintf(ref, sizeof ref, "#%d", d->spot_kit ? d->spot_kit->id : 0);
    { const char *v[1] = { ref }; obj_play(d->scene, "setToolkitHotspot", 1, v, 0); }
    { const char *v[1] = { "23" }; obj_play(d->scene, "setToolkitZ", 1, v, 0); }
    scene_tool_drop_hook(tool_drop, d);
    d->spot_radio = spot(jr[0] + 0x27, jr[1], jr[0] + 0x47, jr[1] + 0x15, 0x17, 0, radio_hit, d);

    /* ways out */
    if (d->practice) {
        d->btn_map = mg_sprite(0x2415, 10, 10, Z_BUTTON);
        mg_pic(d->btn_map, 0);
        mg_on_click(d->btn_map, map_click, d, NULL);
    } else {
        d->spot_back = spot(0, 404, 639, 479, 1, 0x78d, back_click, d);   /* the strip along the bottom */
    }
    d->spot_cross = spot(0, 0, 639, 403, 1, 0x789, cross_click, d);
    mg_show(d->spot_cross, 0);
    d->spot_lava = spot(0, 0, 639, bridge_r[3], 0, 0x785, lava_click, d);

    if (d->finished && d->was_done) {           /* the bridge is up already */
        do_hide_table(d);
        bridge_halt(d);
        d->bridge_up = 1; d->state = 3;
        mg_show(d->spot_cross, 1);
        if (d->amb_done) obj_play(d->amb_done, "start", 0, NULL, 0);
        int prior = g_world.prior_scene - 0x238c;
        if (g_world.prior_scene == 0x2580 || (prior >= 0 && prior <= 4 && d->lvl < prior))   /* part_of_MMA1MagicEquation_4 */
            run(d, mg_par(mg_char_anim(d->santiago, 0x2404), mg_char_anim(d->joni, 0x2405), mg_char_anim(d->lt, 0x2406), NULL));
    } else {
        if (d->finished) d->finished = 0;       /* solved but the bridge never rose: start over on the last one */
        d->state = 1;
        Obj *seq = queue_seq();
        int intro = rec_i32(GBASE + 4);
        if (!d->seen || d->practice) {
            if (!intro || d->practice) say_to(seq, d->joni, 0x2455);
            mg_seq_add(seq, eyes_open(d)); mg_seq_add(seq, mouth_close(d));
            if (!d->practice) say_to(seq, d->sg, 0x2456);
            say_to(seq, d->sg, EXPLAIN[d->math - 1]); say_to(seq, d->sg, 0x245b); say_to(seq, d->sg, 0x245c);
            if (!d->practice) { say_to(seq, d->sg, 0x245d); say_to(seq, d->sg, 0x245e); }
            say_to(seq, d->sg, INTRO[d->lvl]); say_to(seq, d->sg, 0x2460);
            mg_seq_add(seq, mouth_open(d));
            if (d->berries > 0) say_to(seq, d->santiago, 0x24c7);
        } else if (d->berries < 1) {
            int w[2] = { INTRO[d->lvl], 0x2460 };
            sg_says(d, seq, w, 2);
        } else say_to(seq, d->joni, 0x247b);
        if (d->berries < 1) out_of_berries(d, seq, NO_BERRIES[d->lvl], 0x249f);
        run(d, seq);
        if (!d->practice) rec_set_i32(GBASE + 4, 1);
    }
    o->visible = 1;
    return 0;
}

/* the destructor: what is left for next time */
static void m1_fini(Obj *o) {
    M1 *d = o->data;
    mg_help_kill();
    if (!d->practice && d->neq) {
        int L = LBASE(d);
        rec_set_i32(L, d->bridge_up);
        if (d->bridge_up) rec_set_i32(L + 4, 1);
        rec_set_i16(L + 8, d->berries);
        int k = 0;
        for (int pass = 0; pass < 2; pass++)       /* turned tiles first, then burnt ones while there is room */
            for (int t = 0; t < 100 && k < 20; t++)
                if (d->tile[t] == (pass ? T_BURNED : T_TURNED)) rec_set_i16(L + 0xA + 2 * k++, d->first + t);
        if (k < 20) rec_set_i16(L + 0xA + 2 * k, 0);
        world_write();
    }
    scene_tool_drop_hook(NULL, NULL);
    snd_stop(d->snd_lava);
    if (g_m1 == d) g_m1 = NULL;
    Obj **all[] = { &d->santiago, &d->joni, &d->lt, &d->sg, &d->eyes, &d->mouth, &d->table_art, &d->table, &d->eqdisp,
                    &d->opsdisp, &d->counter, &d->bridge, &d->land_right, &d->land_other, &d->burn, &d->turned, &d->turn,
                    &d->flight, &d->amb_done, &d->fidgets, &d->spot_back, &d->spot_cross, &d->spot_lava, &d->spot_kit,
                    &d->spot_radio, &d->btn_map, &d->scene };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) del(all[i]);
}
static int m1_get(Obj *o, const char *p, int argc, const char **argv, char *out, int outsz) {
    M1 *d = o->data;
    if (d->scene) return obj_get(d->scene, p, argc, argv, out, outsz);   /* mapScene, actionQInterrupt ... */
    return 0;
}
const ObjClass CLS_MMA1Scene = { "MMA1Scene", sizeof(M1), m1_init, m1_fini, NULL, m1_get, NULL, NULL, NULL, NULL, NULL, m1_tick };
