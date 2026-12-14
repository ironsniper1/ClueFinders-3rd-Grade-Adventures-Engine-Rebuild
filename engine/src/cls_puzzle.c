/* Worksheet puzzles: RPuzzle, RAnswer (draggable answers), RContainer (where they go), RPuzzleText, RPuzzleGraphic,
 * and HideAnswerAction, HideAnswerTextAction, HidePuzzleTextAction, HidePuzzleGraphicAction, HideAllPGAction.
 * Rebuilt from 3rdadv32.exe.c (rpuzzle.cpp, ranswer.cpp, rptext.cpp):
 *   RPuzzle::ctor_or_dtor      the scene's puzzle area from the table at 0x54b4b4 (scene id -> 0 math, 1 logic,
 *                              3 science, 4 geography); a new area resets the streak (player +0xb8c / +0xb8e)
 *   script_setAnswer / setContainer / setPuzzleText / setPuzzleGraphic / setRewardAnim: puzzle n's content
 *   script_play_start          the next puzzle from a shuffled deck kept per scene (part_of_script_play_start_3), then
 *                              answers (uses_vtable_OMLink_99), container letters, texts and graphics
 *   uses_OMTrinket_rect_Intersect_2   a drop: the free container overlapping the answer most takes it (snap sound),
 *                              else it goes home (go-home sound); rejectInvalidAnswers refuses containers no answer fits
 *   uses_src_rpuzzle_cpp       right when every placed answer's letter is its container's letter
 *   uses_puzzleSolved          wrong: after 1 s every answer goes home (callback_of_vtable_OMLink_36); 8 wrong in a
 *                              row lowers the area's level. Right: answers lock, hideAnswer / hide-on-solve texts and
 *                              graphics go; 6 right in a row raises the level (not in practice mode). Then the event.
 *   RAnswer: picture (ASEQ) with text in textRect (centerAnswerText centres it); a number without a textRect is
 *   the ASEQ to show instead. "animate <aseq>" shows that animation while the answer is carried. */
#include "animplay.h"
#include "world.h"
#include "snd.h"
#include "ttf.h"
#include "platform.h"
#include "common.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int is(const char *a, const char *b) { return str_ieq(a, b); }
static void out_int(char *out, int outsz, int v) { snprintf(out, (size_t)outsz, "%d", v); }

int scene_id(void);                         /* cls_action.c: the RScene's picture id (DAT_0054d17c + 0xc3) */

#define MAXA 16
#define MAXT 8
typedef struct {
    int num, reward;
    char aletter[MAXA]; char atext[MAXA][64];
    char cletter[MAXA];
    char ptext[MAXT][128];
    int pgraphic[MAXT];
} Entry;

extern const ObjClass CLS_RPuzzle, CLS_RAnswer, CLS_RContainer, CLS_RPuzzleText, CLS_RPuzzleGraphic;

/* the scene's pieces (the original's global lists DAT_0056dfb4, DAT_0056e034, DAT_0056e054, DAT_0056e074) */
static Obj *answers[MAXA], *containers[MAXA], *ptexts[MAXT], *pgraphics[MAXT];
static int nanswers, ncontainers, nptexts, npgraphics;
static Obj *g_puzzle;

static void list_add(Obj **l, int *n, int max, Obj *o) { if (*n < max) l[(*n)++] = o; }
static void list_remove(Obj **l, int *n, Obj *o) {
    for (int i = 0; i < *n; i++) if (l[i] == o) { memmove(l + i, l + i + 1, sizeof(Obj *) * (size_t)(*n - i - 1)); (*n)--; return; }
}

/* fonts (setAnswerFont / setPuzzleTextFont: 0 <face> <file> <size> <colour>, or 1 <nfnt id> <colour>) */
typedef struct { Font *f; Nfnt *nf; int size, color; } FontSet;
static FontSet answer_font = { NULL, NULL, 15, 1 }, ptext_font = { NULL, NULL, 15, 1 };
static int center_answers, center_ptexts;

static void set_font(FontSet *fs, int argc, const char **argv) {
    int type = arg_int(argc, argv, 0, 0);
    if (type == 0) {
        Font *f = ttf_get(arg_str(argc, argv, 2, ""));
        if (!f) f = ttf_get(arg_str(argc, argv, 1, ""));
        if (f) fs->f = f;
        fs->nf = NULL;
        fs->size = arg_int(argc, argv, 3, 15);
        fs->color = arg_int(argc, argv, 4, 1);
    } else {                                    /* a bitmap font from Font.dll (part_of_script_setAnswerFont_2): its id and colour */
        Nfnt *nf = nfnt_get(arg_int(argc, argv, 1, 0));
        if (nf) fs->nf = nf;
        else obj_count("font", "NFNT", NULL);
        fs->color = arg_int(argc, argv, 2, 1);
    }
}
static Font *font_of(FontSet *fs) { if (!fs->f) fs->f = ttf_get("Jackie__"); return fs->f; }

/* text in a box: centred, or from its top-left */
static void draw_text(FontSet *fs, int center, uint8_t *fb, const Clip *clip, int x1, int y1, int x2, int y2, const char *t) {
    if (fs->nf && t[0]) {
        int asc = nfnt_ascent(fs->nf), h = asc + nfnt_descent(fs->nf), x = x1, y = y1;
        if (center) { x = x1 + (x2 - x1 - nfnt_text_width(fs->nf, t, -1)) / 2; y = y1 + (y2 - y1 - h) / 2; }
        nfnt_draw(fs->nf, fb, SCREEN_W, clip, x, y + asc, t, -1, (uint8_t)fs->color);
        return;
    }
    Font *f = font_of(fs);
    if (!f || !t[0]) return;
    int asc = ttf_ascent(f, fs->size), h = asc + ttf_descent(f, fs->size);
    int x = x1, y = y1;
    if (center) { x = x1 + (x2 - x1 - ttf_text_width(f, fs->size, t, -1)) / 2; y = y1 + (y2 - y1 - h) / 2; }
    ttf_draw(f, fs->size, fb, SCREEN_W, clip, x, y + asc, t, -1, (uint8_t)fs->color);
}

/* ================================================================ RContainer <n> <x1> <y1> <x2> <y2> */
typedef struct { int index, x1, y1, x2, y2; char letter; int occupied, dx, dy, dz; } Cont;
static int cont_init(Obj *o, int argc, const char **argv) {
    Cont *d = o->data;
    d->index = arg_int(argc, argv, 0, 0);
    d->x1 = arg_int(argc, argv, 1, 0); d->y1 = arg_int(argc, argv, 2, 0);
    d->x2 = arg_int(argc, argv, 3, 0); d->y2 = arg_int(argc, argv, 4, 0);
    d->dx = d->dy = d->dz = -1;
    list_add(containers, &ncontainers, MAXA, o);
    return 0;
}
static void cont_fini(Obj *o) { list_remove(containers, &ncontainers, o); }
static int cont_play(Obj *o, const char *m, int argc, const char **argv, int sync) {
    Cont *d = o->data; (void)sync;
    if (is(m, "setDropCoords")) { d->dx = arg_int(argc, argv, 0, -1); d->dy = arg_int(argc, argv, 1, -1); d->dz = arg_int(argc, argv, 2, -1); return -1; }
    return 0;
}
const ObjClass CLS_RContainer = { "RContainer", sizeof(Cont), cont_init, cont_fini, NULL, NULL, cont_play, NULL, NULL, NULL, NULL, NULL };

static Cont *cont_by_index(int index) {
    for (int i = 0; i < ncontainers; i++) { Cont *c = containers[i]->data; if (c->index == index) return c; }
    return NULL;
}

/* ================================================================ RAnswer <n> <aseq> <x> <y> <z> */
typedef struct {
    int index, aseq, hx, hy, hz;            /* home */
    AnimPlayer p; int has_p;
    AnimPlayer carry; int has_carry;        /* "animate" */
    int x, y;                               /* where it is now (the picture's origin) */
    int has_rect, tx1, ty1, tx2, ty2;       /* textRect, relative to the origin */
    char text[64]; int text_hidden;
    char letter; int placed;                /* the container index it sits in, 0 = none */
    int locked, dragging, gx, gy;
    int showing; int waiting;            /* AnimateAnswerAction: the "animate" animation plays once; the action's id */
} Ans;

static void ans_load(Ans *d, int aseq) {
    if (d->has_p && aseq == d->aseq) return;
    if (d->has_p) ap_free(&d->p);
    d->aseq = aseq;
    d->has_p = aseq > 0 && ap_load(&d->p, (uint32_t)aseq, d->x, d->y) == 0;
}
static void ans_move(Obj *o, int x, int y) {
    Ans *d = o->data;
    d->x = x; d->y = y;
    if (d->has_p) { d->p.x = x; d->p.y = y; }
    if (d->has_carry) { d->carry.x = x; d->carry.y = y; }
}
static void ans_home(Obj *o) { Ans *d = o->data; d->placed = 0; ans_move(o, d->hx, d->hy); obj_set_z(o, d->hz); }

static int ans_init(Obj *o, int argc, const char **argv) {
    Ans *d = o->data;
    d->index = arg_int(argc, argv, 0, 0);
    d->hx = d->x = arg_int(argc, argv, 2, 0); d->hy = d->y = arg_int(argc, argv, 3, 0); d->hz = arg_int(argc, argv, 4, 0);
    ans_load(d, arg_int(argc, argv, 1, 0));
    obj_set_z(o, d->hz);
    o->visible = 1;
    list_add(answers, &nanswers, MAXA, o);
    return 0;
}
static void ans_fini(Obj *o) {
    Ans *d = o->data;
    if (d->has_p) ap_free(&d->p);
    if (d->has_carry) ap_free(&d->carry);
    list_remove(answers, &nanswers, o);
}
static void ans_draw(Obj *o, uint8_t *fb, const Clip *clip) {
    Ans *d = o->data;
    if ((d->dragging || d->showing) && d->has_carry) { ap_draw(&d->carry, fb, clip); return; }
    if (d->has_p) ap_draw(&d->p, fb, clip);
    if (d->has_rect && !d->text_hidden)
        draw_text(&answer_font, center_answers, fb, clip, d->x + d->tx1, d->y + d->ty1, d->x + d->tx2, d->y + d->ty2, d->text);
}
static int ans_rect(Ans *d, int r[4]) { return d->has_p && d->p.step >= 0 && anim_res_step_rect(&d->p.r, 0, d->p.step, d->p.x, d->p.y, r); }
static int ans_hit(Obj *o, int x, int y) {
    Ans *d = o->data; int r[4];
    if (d->locked || !ans_rect(d, r)) return 0;
    return x >= r[0] && x < r[2] && y >= r[1] && y < r[3];
}
static void ans_tick(Obj *o, uint32_t now) { Ans *d = o->data; if ((d->dragging || d->showing) && d->has_carry) ap_tick(&d->carry, now); }

static void puzzle_drop(Obj *a);
static void puzzle_sound(int which);
static void ans_mouse(Obj *o, int type, int x, int y) {
    Ans *d = o->data;
    if (type == EV_MOUSE_DOWN) {
        if (d->locked) return;
        scene_click_allowed();
        d->dragging = 1; d->gx = x - d->x; d->gy = y - d->y;
        obj_set_z(o, 1000);
        if (d->has_carry) { ans_move(o, d->x, d->y); ap_play(&d->carry, 1, NULL, NULL); }
        puzzle_sound(2);
    } else if (type == EV_MOUSE_MOVE && d->dragging) {
        ans_move(o, x - d->gx, y - d->gy);
    } else if (type == EV_MOUSE_UP && d->dragging) {
        ans_move(o, x - d->gx, y - d->gy);
        d->dragging = 0;
        if (d->has_carry) ap_stop(&d->carry);
        obj_set_z(o, d->hz);
        puzzle_drop(o);
    }
}
static int ans_set(Obj *o, const char *p, int argc, const char **argv, const char *v) {
    Ans *d = o->data;
    if (is(p, "textRect")) {                /* x1 y1 x2 = y2 (absolute; kept relative to the answer) */
        d->has_rect = 1;
        d->tx1 = arg_int(argc, argv, 0, 0) - d->hx; d->ty1 = arg_int(argc, argv, 1, 0) - d->hy;
        d->tx2 = arg_int(argc, argv, 2, 0) - d->hx; d->ty2 = atoi(v) - d->hy;
        return 1;
    }
    if (is(p, "animate")) {
        int id = atoi(v);
        if (d->has_carry) { ap_free(&d->carry); d->has_carry = 0; }
        if (id > 1) d->has_carry = ap_load(&d->carry, (uint32_t)id, d->x, d->y) == 0;
        return 1;
    }
    return 0;
}
static int ans_get(Obj *o, const char *p, int argc, const char **argv, char *out, int outsz) {
    Ans *d = o->data; (void)argc; (void)argv;
    if (is(p, "xCoord")) { out_int(out, outsz, d->x); return 1; }
    if (is(p, "yCoord")) { out_int(out, outsz, d->y); return 1; }
    return 0;
}
const ObjClass CLS_RAnswer = { "RAnswer", sizeof(Ans), ans_init, ans_fini, ans_set, ans_get, NULL, ans_draw,
                               ans_hit, ans_mouse, NULL, ans_tick };

static Obj *answer_by_index(int index) {
    for (int i = 0; i < nanswers; i++) if (((Ans *)answers[i]->data)->index == index) return answers[i];
    return NULL;
}

/* ================================================================ RPuzzleText <n> <x1> <y1> <x2> <y2> <z> <hideOnSolve> */
typedef struct { int index, x1, y1, x2, y2, hide_on_solve; char text[128]; } PText;
static int pt_init(Obj *o, int argc, const char **argv) {
    PText *d = o->data;
    d->index = arg_int(argc, argv, 0, 0);
    d->x1 = arg_int(argc, argv, 1, 0); d->y1 = arg_int(argc, argv, 2, 0);
    d->x2 = arg_int(argc, argv, 3, 0); d->y2 = arg_int(argc, argv, 4, 0);
    obj_set_z(o, arg_int(argc, argv, 5, 0));
    d->hide_on_solve = arg_int(argc, argv, 6, 0);
    list_add(ptexts, &nptexts, MAXT, o);
    return 0;
}
static void pt_fini(Obj *o) { list_remove(ptexts, &nptexts, o); }
static void pt_draw(Obj *o, uint8_t *fb, const Clip *clip) {
    PText *d = o->data;
    draw_text(&ptext_font, center_ptexts, fb, clip, d->x1, d->y1, d->x2, d->y2, d->text);
}
static int vis_play(Obj *o, const char *m, int argc, const char **argv, int sync) {
    (void)argc; (void)argv; (void)sync;
    if (is(m, "show")) { o->visible = 1; return -1; }
    if (is(m, "hide")) { o->visible = 0; return -1; }
    return 0;
}
const ObjClass CLS_RPuzzleText = { "RPuzzleText", sizeof(PText), pt_init, pt_fini, NULL, NULL, vis_play, pt_draw, NULL, NULL, NULL, NULL };

/* ================================================================ RPuzzleGraphic <n> <x> <y> <z> <hideOnSolve> */
typedef struct { int index, x, y, hide_on_solve; AnimPlayer p; int has_p; } PGfx;
static int pg_init(Obj *o, int argc, const char **argv) {
    PGfx *d = o->data;
    d->index = arg_int(argc, argv, 0, 0);
    d->x = arg_int(argc, argv, 1, 0); d->y = arg_int(argc, argv, 2, 0);
    obj_set_z(o, arg_int(argc, argv, 3, 0));
    d->hide_on_solve = arg_int(argc, argv, 4, 0);
    list_add(pgraphics, &npgraphics, MAXT, o);
    return 0;
}
static void pg_fini(Obj *o) { PGfx *d = o->data; if (d->has_p) ap_free(&d->p); list_remove(pgraphics, &npgraphics, o); }
static void pg_set_graphic(Obj *o, int id) {
    PGfx *d = o->data;
    if (d->has_p) ap_free(&d->p);
    d->has_p = id > 0 && ap_load(&d->p, (uint32_t)id, d->x, d->y) == 0;
    if (d->has_p && ap_npics(&d->p) > 1) ap_play(&d->p, 1, NULL, NULL);
    o->visible = d->has_p;
}
static void pg_draw(Obj *o, uint8_t *fb, const Clip *clip) { PGfx *d = o->data; if (d->has_p) ap_draw(&d->p, fb, clip); }
static void pg_tick(Obj *o, uint32_t now) { PGfx *d = o->data; if (d->has_p) ap_tick(&d->p, now); }
const ObjClass CLS_RPuzzleGraphic = { "RPuzzleGraphic", sizeof(PGfx), pg_init, pg_fini, NULL, NULL, vis_play, pg_draw, NULL, NULL, NULL, pg_tick };

/* ================================================================ RPuzzle */
typedef struct {
    Entry *e; int ne, cap;
    Entry *cur;
    int snd_snap, snd_home, snd_pickup;
    int hide_answer, solve_on_answer, reject, scramble;
    int perm[MAXA];                         /* scrambleAnswers: answer i shows entry slot perm[i] */
    int area;
    int wrong_pending; uint32_t wrong_due;
} Puzzle;

/* the shuffled decks, kept for the session per scene (DAT_0056e0d4) */
typedef struct { int scene, n, pos; int order[64]; } Deck;
static Deck decks[64]; static int ndecks;

static const short AREA_TABLE[][2] = {      /* 0x54b4b4 */
    { 3700, 0 }, { 4900, 0 }, { 5600, 0 }, { 6100, 0 }, { 7100, 0 }, { 8100, 0 }, { 6600, 0 },
    { 11800, 1 }, { 12000, 1 }, { 11200, 1 }, { 11400, 1 }, { 10800, 1 }, { 11000, 1 }, { 12600, 1 },
    { 16070, 4 }, { 16270, 4 }, { 14350, 3 }, { 16670, 3 }, { 14550, 3 }, { 16870, 3 }, { 16470, 3 } };
#define STREAK_AREA 0xb58                   /* PlayerDB +0xb8c, in the record */
#define STREAK 0xb5a

static void shuffle(int *a, int n) { for (int i = n - 1; i > 0; i--) { int j = rand() % (i + 1), t = a[i]; a[i] = a[j]; a[j] = t; } }

static int pz_init(Obj *o, int argc, const char **argv) {
    (void)argc; (void)argv;
    Puzzle *d = o->data;
    int sc = scene_id(), i;
    for (i = 0; i < (int)(sizeof AREA_TABLE / sizeof *AREA_TABLE) && AREA_TABLE[i][0] != sc; i++) {}
    if (i == (int)(sizeof AREA_TABLE / sizeof *AREA_TABLE)) { log_msg("RPuzzle: scene %d isn't in the puzzle table", sc); d->area = 0; }
    else d->area = AREA_TABLE[i][1];
    if (rec_i16(STREAK_AREA) != d->area) { rec_set_i16(STREAK_AREA, d->area); rec_set_i16(STREAK, 0); }
    for (int k = 0; k < MAXA; k++) d->perm[k] = k;
    g_puzzle = o;
    return 0;
}
static void pz_fini(Obj *o) { Puzzle *d = o->data; free(d->e); if (g_puzzle == o) g_puzzle = NULL; }

static Entry *entry(Puzzle *d, int num) {
    for (int i = 0; i < d->ne; i++) if (d->e[i].num == num) return &d->e[i];
    if (d->ne == d->cap) { d->cap = d->cap ? d->cap * 2 : 16; d->e = realloc(d->e, sizeof(Entry) * (size_t)d->cap); d->cur = NULL; }
    Entry *e = &d->e[d->ne++];
    memset(e, 0, sizeof *e);
    e->num = num;
    return e;
}

static void puzzle_sound(int which) {
    if (!g_puzzle) return;
    Puzzle *d = g_puzzle->data;
    int id = which == 0 ? d->snd_snap : which == 1 ? d->snd_home : d->snd_pickup;
    if (id > 0) snd_play((uint32_t)id, 0, 256);
}

static void pz_start(Obj *o) {
    Puzzle *d = o->data;
    if (!d->ne) { log_msg("RPuzzle: no puzzles"); return; }
    /* the next puzzle from the scene's deck */
    int sc = scene_id(); Deck *k = NULL;
    for (int i = 0; i < ndecks; i++) if (decks[i].scene == sc) k = &decks[i];
    if (!k && ndecks < 64) { k = &decks[ndecks++]; k->scene = sc; k->n = 0; }
    if (!k) k = &decks[0];
    if (k->n != d->ne || k->pos >= k->n) {
        k->n = d->ne < 64 ? d->ne : 64; k->pos = 0;
        for (int i = 0; i < k->n; i++) k->order[i] = i;
        shuffle(k->order, k->n);
    }
    d->cur = &d->e[k->order[k->pos++]];
    Entry *e = d->cur;
    log_msg("RPuzzle: puzzle %d of %d (area %d, level %d)", e->num, d->ne, d->area, rec_i16(0x28 + d->area * 2));
    d->wrong_pending = 0;
    /* answers: letter and text (or picture) */
    for (int idx = 1; idx <= MAXA; idx++) {
        Obj *a = answer_by_index(idx); if (!a) continue;
        Ans *ad = a->data;
        int slot = d->perm[idx - 1];
        if (slot >= MAXA) slot = idx - 1;
        ad->letter = e->aletter[slot];
        snprintf(ad->text, sizeof ad->text, "%s", e->atext[slot]);
        if (!ad->has_rect && atoi(ad->text) > 0) ans_load(ad, atoi(ad->text));
        ad->locked = 0; ad->text_hidden = 0; ad->dragging = 0;
        a->visible = ad->letter != 0 || ad->text[0];
        ans_home(a);
    }
    for (int i = 0; i < ncontainers; i++) {
        Cont *c = containers[i]->data;
        c->letter = c->index >= 1 && c->index <= MAXA ? e->cletter[c->index - 1] : 0;
        c->occupied = 0;
    }
    for (int i = 0; i < nptexts; i++) {
        PText *t = ptexts[i]->data;
        snprintf(t->text, sizeof t->text, "%s", t->index >= 1 && t->index <= MAXT ? e->ptext[t->index - 1] : "");
        ptexts[i]->visible = 1;
    }
    for (int i = 0; i < npgraphics; i++) {
        PGfx *g = pgraphics[i]->data;
        pg_set_graphic(pgraphics[i], g->index >= 1 && g->index <= MAXT ? e->pgraphic[g->index - 1] : 0);
    }
}

static int any_answer_fits(char letter) {
    for (int i = 0; i < nanswers; i++) if (((Ans *)answers[i]->data)->letter == letter) return 1;
    return 0;
}

static void level_change(Puzzle *d, int delta) {
    int off = (g_world.in_practice ? 0x32 : 0x28) + d->area * 2;
    int lv = rec_i16(off);
    if ((delta > 0 && lv < 4) || (delta < 0 && lv > 1)) {
        rec_set_i16(off, lv + delta);
        rec_set_i16(STREAK, 0);
        log_msg("RPuzzle: area %d level %d -> %d", d->area, lv, lv + delta);
    }
}

static void pz_result(Obj *o, int right) {
    Puzzle *d = o->data;
    scene_click_allowed();
    int streak = rec_i16(STREAK);
    if (!right) {
        d->wrong_pending = 1; d->wrong_due = obj_now + 1000;
        if (streak > 0) streak = 0;
        streak--;
        if (!g_world.in_practice && streak < -7) level_change(d, -1);
        else rec_set_i16(STREAK, streak);
        log_msg("RPuzzle: wrong");
        obj_fire(o, "puzzleWrong");
        return;
    }
    for (int i = 0; i < nanswers; i++) {
        Ans *a = answers[i]->data;
        a->locked = 1;
        if (d->hide_answer && a->placed) answers[i]->visible = 0;
    }
    for (int i = 0; i < nptexts; i++) if (((PText *)ptexts[i]->data)->hide_on_solve) ptexts[i]->visible = 0;
    for (int i = 0; i < npgraphics; i++) if (((PGfx *)pgraphics[i]->data)->hide_on_solve) pgraphics[i]->visible = 0;
    if (streak < 0) streak = 0;
    streak++;
    if (!g_world.in_practice && streak >= 6) level_change(d, +1);
    else rec_set_i16(STREAK, streak);
    log_msg("RPuzzle: solved");
    obj_fire(o, "puzzleSolved");
}

static void pz_check(Obj *o) {
    Puzzle *d = o->data;
    int ready = 1;
    if (!d->solve_on_answer) { for (int i = 0; i < ncontainers; i++) if (!((Cont *)containers[i]->data)->occupied) ready = 0; }
    else { for (int i = 0; i < nanswers; i++) if (!((Ans *)answers[i]->data)->placed) ready = 0; }
    if (!ready) return;
    int right = 1;
    for (int i = 0; i < nanswers; i++) {
        Ans *a = answers[i]->data;
        if (!a->placed) continue;
        Cont *c = cont_by_index(a->placed);
        if (!c || c->letter != a->letter) { right = 0; break; }
    }
    pz_result(o, right);
}

static void puzzle_drop(Obj *ao) {
    Ans *a = ao->data;
    if (!g_puzzle) { ans_home(ao); return; }
    Puzzle *d = g_puzzle->data;
    if (a->placed) { Cont *c = cont_by_index(a->placed); if (c) c->occupied = 0; a->placed = 0; }
    int r[4], best_area = 0; Cont *best = NULL;
    if (ans_rect(a, r))
        for (int i = 0; i < ncontainers; i++) {
            Cont *c = containers[i]->data;
            if (c->occupied) continue;
            int x0 = r[0] > c->x1 ? r[0] : c->x1, y0 = r[1] > c->y1 ? r[1] : c->y1;
            int x1 = r[2] < c->x2 ? r[2] : c->x2, y1 = r[3] < c->y2 ? r[3] : c->y2;
            int area = x1 > x0 && y1 > y0 ? (x1 - x0) * (y1 - y0) : 0;
            if (area > best_area) { best_area = area; best = c; }
        }
    if (!best || (d->reject && !any_answer_fits(best->letter))) {
        ans_home(ao);
        puzzle_sound(1);
    } else {
        best->occupied = 1;
        a->placed = best->index;
        ans_move(ao, best->dx >= 0 ? best->dx : best->x1, best->dy >= 0 ? best->dy : best->y1);
        if (best->dz >= 0) obj_set_z(ao, best->dz);
        puzzle_sound(0);
    }
    pz_check(g_puzzle);
}

static void pz_tick(Obj *o, uint32_t now) {
    Puzzle *d = o->data;
    if (!d->wrong_pending || (int32_t)(now - d->wrong_due) < 0) return;
    d->wrong_pending = 0;                   /* everything goes home */
    for (int i = 0; i < nanswers; i++) { Ans *a = answers[i]->data; if (!a->dragging) ans_home(answers[i]); else a->placed = 0; }
    for (int i = 0; i < ncontainers; i++) ((Cont *)containers[i]->data)->occupied = 0;
    puzzle_sound(1);
}

static int pz_play(Obj *o, const char *m, int argc, const char **argv, int sync) {
    Puzzle *d = o->data; (void)sync;
    if (is(m, "setAnswer")) {               /* n  { letter "text" } per answer */
        Entry *e = entry(d, arg_int(argc, argv, 0, 0));
        for (int i = 0; i < MAXA && 1 + 2 * i + 1 < argc; i++) {
            e->aletter[i] = argv[1 + 2 * i][0];
            snprintf(e->atext[i], sizeof e->atext[i], "%s", argv[2 + 2 * i]);
        }
        return -1;
    }
    if (is(m, "setContainer")) {            /* n  letter per container */
        Entry *e = entry(d, arg_int(argc, argv, 0, 0));
        for (int i = 0; i < MAXA && 1 + i < argc; i++) e->cletter[i] = argv[1 + i][0];
        return -1;
    }
    if (is(m, "setPuzzleText")) {           /* n  index "text" */
        Entry *e = entry(d, arg_int(argc, argv, 0, 0));
        int k = arg_int(argc, argv, 1, 1);
        if (k >= 1 && k <= MAXT) snprintf(e->ptext[k - 1], sizeof e->ptext[0], "%s", arg_str(argc, argv, 2, ""));
        return -1;
    }
    if (is(m, "setPuzzleGraphic")) {        /* n  aseq per graphic */
        Entry *e = entry(d, arg_int(argc, argv, 0, 0));
        for (int i = 0; i < MAXT && 1 + i < argc; i++) e->pgraphic[i] = atoi(argv[1 + i]);
        return -1;
    }
    if (is(m, "setAnswerFont")) { set_font(&answer_font, argc, argv); return -1; }
    if (is(m, "setPuzzleTextFont")) { set_font(&ptext_font, argc, argv); return -1; }
    if (is(m, "start")) { pz_start(o); return -1; }
    if (is(m, "hideAllPuzzleGraphics")) { for (int i = 0; i < npgraphics; i++) pgraphics[i]->visible = 0; return -1; }
    return 0;
}
static int pz_set(Obj *o, const char *p, int argc, const char **argv, const char *v) {
    Puzzle *d = o->data;
    int n = atoi(v);
    if (is(p, "snapSound")) { d->snd_snap = n; return 1; }
    if (is(p, "goHomeSound")) { d->snd_home = n; return 1; }
    if (is(p, "pickupSound")) { d->snd_pickup = n; return 1; }
    if (is(p, "hideAnswer")) { d->hide_answer = n; return 1; }
    if (is(p, "solveOnAnswer")) { d->solve_on_answer = n; return 1; }
    if (is(p, "rejectInvalidAnswers")) { d->reject = n; return 1; }
    if (is(p, "centerAnswerText")) { center_answers = n; return 1; }
    if (is(p, "centerPuzzleText")) { center_ptexts = n; return 1; }
    if (is(p, "answerGrabCursor") || is(p, "answerOverCursor")) return 1;
    if (is(p, "scrambleAnswers")) {
        d->scramble = n;
        if (n) { int c = nanswers < MAXA ? nanswers : MAXA; for (int i = 0; i < MAXA; i++) d->perm[i] = i; shuffle(d->perm, c); }
        return 1;
    }
    if (is(p, "rewardAnim")) { entry(d, arg_int(argc, argv, 0, 0))->reward = n; return 1; }
    return 0;
}
static int pz_get(Obj *o, const char *p, int argc, const char **argv, char *out, int outsz) {
    Puzzle *d = o->data;
    if (is(p, "rewardAnim")) { out_int(out, outsz, d->cur ? d->cur->reward : 0); return 1; }
    if (is(p, "hasAnswer")) {
        Obj *c = obj_by_name(arg_str(argc, argv, 0, ""));
        out_int(out, outsz, c && c->cls == &CLS_RContainer && any_answer_fits(((Cont *)c->data)->letter));
        return 1;
    }
    return 0;
}
const ObjClass CLS_RPuzzle = { "RPuzzle", sizeof(Puzzle), pz_init, pz_fini, pz_set, pz_get, pz_play, NULL, NULL, NULL, NULL, pz_tick };

/* ================================================================ the hide actions (halt does the same) */
static void hide_answers(Obj *o) { (void)o; for (int i = 0; i < nanswers; i++) if (((Ans *)answers[i]->data)->placed) answers[i]->visible = 0; }
static void hide_answer_texts(Obj *o) { (void)o; for (int i = 0; i < nanswers; i++) ((Ans *)answers[i]->data)->text_hidden = 1; }
static void hide_ptexts(Obj *o) { (void)o; for (int i = 0; i < nptexts; i++) ptexts[i]->visible = 0; }
static void hide_all_pg(Obj *o) { (void)o; for (int i = 0; i < npgraphics; i++) pgraphics[i]->visible = 0; }
typedef struct { int target; } HideNamed;
static int hpg_init(Obj *o, int argc, const char **argv) {
    Obj *t = obj_by_name(arg_str(argc, argv, 0, ""));
    ((HideNamed *)o->data)->target = t ? t->id : 0;
    return 0;
}
static void hide_pg(Obj *o) { Obj *t = obj_find_id(((HideNamed *)o->data)->target); if (t && t->cls == &CLS_RPuzzleGraphic) t->visible = 0; }

#define HIDE_ACTION(NAME, FN, SIZE, INIT) \
    static void FN##_start(Obj *o) { FN(o); action_finish(o); } \
    static const ActionOps FN##_OPS = { FN##_start, FN, NULL }; \
    const ObjClass CLS_##NAME = { #NAME, SIZE, INIT, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &FN##_OPS };
HIDE_ACTION(HideAnswerAction, hide_answers, 0, NULL)
HIDE_ACTION(HideAnswerTextAction, hide_answer_texts, 0, NULL)
HIDE_ACTION(HidePuzzleTextAction, hide_ptexts, 0, NULL)
HIDE_ACTION(HideAllPGAction, hide_all_pg, 0, NULL)
HIDE_ACTION(HidePuzzleGraphicAction, hide_pg, sizeof(HideNamed), hpg_init)

/* AnimateAnswerAction <answer> (uses_vtable_Action_21, AnimateAnswerAction::vf6): the answer's "animate" animation plays
 * once where the answer is; the action finishes when it ends (callback_of_AnimateAnswerAction_vf6) */
static void aaa_done(void *ctx) {
    Obj *a = obj_find_id((int)(intptr_t)ctx);
    if (!a) return;
    Ans *d = a->data;
    d->showing = 0;
    Obj *act = obj_find_id(d->waiting); d->waiting = 0;
    if (act && act->act.running) action_finish(act);
}
static void aaa_start(Obj *o) {
    Obj *a = obj_find_id(((HideNamed *)o->data)->target);
    Ans *d = a && a->cls == &CLS_RAnswer ? a->data : NULL;
    if (!d || !d->has_carry) { action_finish(o); return; }
    d->carry.x = d->x; d->carry.y = d->y;
    d->showing = 1; d->waiting = o->id;
    ap_play(&d->carry, 0, aaa_done, (void *)(intptr_t)a->id);
}
static void aaa_halt(Obj *o) {
    Obj *a = obj_find_id(((HideNamed *)o->data)->target);
    Ans *d = a && a->cls == &CLS_RAnswer ? a->data : NULL;
    if (!d || d->waiting != o->id) return;
    d->waiting = 0; d->showing = 0;
    d->carry.done = NULL; ap_stop(&d->carry);
}
static int aaa_init(Obj *o, int argc, const char **argv) {
    Obj *t = obj_by_name(arg_str(argc, argv, 0, ""));
    ((HideNamed *)o->data)->target = t ? t->id : 0;
    return 0;
}
static const ActionOps AAA_OPS = { aaa_start, aaa_halt, NULL };
const ObjClass CLS_AnimateAnswerAction = { "AnimateAnswerAction", sizeof(HideNamed), aaa_init, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &AAA_OPS };
