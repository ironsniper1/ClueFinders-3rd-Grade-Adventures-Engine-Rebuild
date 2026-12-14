/* MMA2Scene <level 1..5>: the beetle wall. The Oomla's face sits on top of a wall of tiles, each with a colour and
 * a number of spots; beetles (from the level's jar in the toolkit) climb it. A beetle goes onto the bottom row,
 * then moves one tile at a time (up, down, left, right) onto a tile that shares its colour or its spots (at logic
 * level 3: neither). A wrong move and the beetle flies off; a beetle at the top walks to a flower and eats it;
 * when the flowers are gone the stairs come down and a click on them climbs to the next wall (goForward).
 * Rebuilt from 3rdadv32.exe.c: uses_OldStyleSeven (the constructor), MMA2Scene::vf15 (a tool dropped), vf20
 * (the radio), uses_vtable_Action_52 .. 67 (a tile clicked, the move rule, the intro, after a move, a flower
 * eaten, out of beetles, the stairs), MMA2Tiles (the wall: its shape, the random fill, the cascade, drawing),
 * uses_beetles (the M2DS file), uses_vtable_OMLink_62 .. 66 / 131 .. 135 (the beetles, flowers and stairs),
 * MMA2Oomla (eyes), uses_vtable_OMLink_143 / uses_Unable_open_player_data_file_4 (restoring / saving).
 *
 * Saved per level in the player record (not in practice), at R = 0x1D2 + level * 0x100:
 *   R+0 i32 stairs down | R+4 i32 completed | R+8 i32 a wall is saved | R+0xC u8 tiles[cols * rows]
 *   (dots << 4 | colour << 1 | hidden) | R+0xD8 beetles[5] {x, y, dots, colour} (x -2 gone, -1 waiting)
 *   | R+0xEC i32 flower eaten[3] | R+0xF8 i8 previous x, y | R+0xFA u8 order[5] | R+0xFF i8 logic level
 * and i16 the equation set variant at 0x1D0, i32 the intro has been heard at 0x1CA. */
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

int char_rect(Obj *o, int r[4]);
void scene_tool_drop_hook(int (*fn)(void *ctx, int type, int x, int y), void *ctx);
int scene_tool_count(int type);
void scene_toolkit_close(void);
void scene_toolkit_open_now(int z, int pouch);

/* ---------------------------------------------------------------- tables (per level 0..4 unless noted) */
static const short GRID[5][4] = { { 13, 12, 93, 100 }, { 11, 12, 129, 100 }, { 13, 12, 93, 100 }, { 15, 12, 57, 100 }, { 17, 12, 21, 100 } };
#define CW 36
#define CH 29
typedef struct { signed char row, from, to; } Gap;   /* PTR_DAT_0051cd70: the cells that are not part of the wall */
static const Gap GAP0[] = { {0,0,4},{0,8,12},{1,0,2},{1,10,12},{2,0,0},{2,12,12},{3,0,0},{3,12,12},{4,0,0},{4,3,4},{4,6,6},{4,8,10},{4,12,12},{8,0,1},{8,4,4},{8,7,8},{8,11,12},{9,0,1},{9,11,12},{10,0,3},{10,9,12},{11,0,3},{11,9,12},{-1,0,0} };
static const Gap GAP1[] = { {0,0,0},{0,4,6},{0,10,10},{4,8,8},{5,8,8},{6,0,0},{6,3,4},{6,10,10},{7,0,0},{7,4,4},{7,10,10},{8,7,7},{11,0,0},{11,5,5},{11,10,10},{-1,0,0} };
static const Gap GAP2[] = { {0,0,1},{0,5,7},{0,11,12},{1,0,0},{1,12,12},{3,4,4},{4,3,5},{4,9,9},{8,0,2},{8,4,4},{8,8,8},{8,10,12},{9,0,2},{9,10,12},{10,0,1},{10,11,12},{11,0,1},{11,11,12},{-1,0,0} };
static const Gap GAP3[] = { {0,0,0},{0,4,5},{0,9,10},{0,14,14},{1,0,0},{1,14,14},{2,0,0},{2,14,14},{4,4,6},{5,5,5},{5,11,11},{8,0,0},{8,9,10},{8,14,14},{9,0,1},{9,13,14},{10,0,1},{10,13,14},{11,0,1},{11,4,4},{11,10,10},{11,13,14},{-1,0,0} };
static const Gap GAP4[] = { {0,0,0},{0,4,6},{0,10,12},{0,16,16},{4,0,1},{4,5,7},{4,11,12},{4,16,16},{8,0,1},{8,15,16},{9,0,2},{9,14,16},{10,0,2},{10,14,16},{11,0,2},{11,14,16},{-1,0,0} };
static const Gap *const GAPS[5] = { GAP0, GAP1, GAP2, GAP3, GAP4 };
/* the picture set by level and logic level (1..4): s__gCZA..[0x29 + level * 4 + logic] */
static const signed char TSET[5][4] = { { 0, 0, 0, 0 }, { 1, 1, 1, 1 }, { 3, 3, 3, 3 }, { 2, 2, 4, 4 }, { 4, 4, 5, 5 } };
/* the colour swaps by colour (purple, green, red, blue, gold): DAT_0051f178 */
static const uint8_t COLOUR_SWAP[5][6] = { { 0x41, 0x66, 0x3d, 0x5e, 0x43, 0x6d }, { 0x41, 0xc3, 0x3d, 0x67, 0x43, 0x5a },
                                           { 0x41, 0x22, 0x3d, 0x44, 0x43, 0x58 }, { 0x41, 0x5c, 0x3d, 0x5d, 0x43, 0x6f },
                                           { 0x41, 0x41, 0x3d, 0x3d, 0x43, 0x43 } };
static const uint8_t JAR_SWAP[5][4] = { { 0x68, 0x66, 0x6f, 0x6d }, { 0x68, 0x67, 0x6f, 0x6e }, { 0x68, 0x64, 0x6f, 0x6b },
                                        { 0x68, 0x68, 0x6f, 0x6f }, { 0x68, 0x65, 0x6f, 0x6c } };
static const char *const COLOURS[5] = { "purple", "green", "red", "blue", "gold" };
static const int NFLOWERS[5] = { 1, 2, 2, 3, 3 };
static const int FLOWER_COL[5][3] = { { 6 }, { 2, 8 }, { 3, 9 }, { 2, 7, 12 }, { 2, 8, 14 } };
static const short FLOWER_ART[5][3] = { { 13727 }, { 13728, 13729 }, { 13730, 13731 }, { 13732, 13733, 13734 }, { 13735, 13736, 13737 } };
static const short FLOWER_GLOW[3] = { 13769, 13770, 13771 };
static const short STAIRS_A[5] = { 13772, 13774, 13776, 13778, 13780 }, STAIRS_B[5] = { 13773, 13775, 13777, 13779, 13781 };
static const short STAIRS_SND[5] = { 13433, 13434, 13435, 13436, 13437 };
static const signed char STAIRS_STEP[5] = { 5, 7, 2, 1, 1 };
/* where the beetles wait, by how many there are (DAT_00532952), and the jar (DAT_0053298c). The original has rows only for\n * 2, 4 and 5 (its rows for 1 and 3 are zero, as the walls never have those counts); ours for 1 and 3 are only a safe fallback. */
static const short START_X[6][5] = { { 0 }, { 324 }, { 296, 359 }, { 261, 324, 387 }, { 236, 299, 362, 425 }, { 198, 261, 324, 387, 450 } };
static const short JAR_X[6] = { 238, 238, 238, 208, 178, 140 };
static const short SPIT[6] = { 13445, 13796, 13445, 13797, 13446, 13447 };
static const short SPIT_FS[6][5][2] = { { { 3, 13415 }, { 18, 13442 } }, { { 2, 13446 }, { 18, 13447 } }, { { 3, 13415 }, { 18, 13442 } },
                                        { { 2, 13448 }, { 18, 13448 }, { 35, 13449 } }, { { 2, 13416 }, { 18, 13416 }, { 35, 13416 }, { 47, 13443 } },
                                        { { 2, 13417 }, { 18, 13417 }, { 35, 13417 }, { 47, 13417 }, { 63, 13444 } } };
/* the beetle's animations: base + set * 5 + spots */
enum { B_IDLE = 13485, B_RIGHT = 13515, B_LEFT = 13545, B_UP = 13575, B_DOWN = 13605, B_OUCH = 13635, B_OUT = 13665,
       B_LAND = 13448, B_EAT = 13739, TILE_ART = 13695, HILITE = 13726, HILITE_HIDDEN = 13725 };
static const short GRAB_SND[4] = { 13421, 13429, 13440, 13441 };
/* speeches */
static const short INTRO_A[5] = { 13566, 13583, 13583, 13584, 13584 }, INTRO_B[5] = { 13569, 13585, 13586, 13587, 13588 };
static const short EXPLAIN_A[6] = { 13571, 13589, 13592, 13591, 13593, 13590 }, EXPLAIN_B[6] = { 13572, 13594, 13597, 13596, 13598, 13595 };
static const short NEED_JAR[5] = { 13501, 13505, 13506, 13507, 13508 }, NO_BEETLES[5] = { 13711, 13712, 13713, 13714, 13715 };
static const short DONE_A[5] = { 13704, 13705, 13706, 13702, 13708 }, DONE_B[5] = { 13699, 13700, 13701, 13707, 13703 };
static const short GOOD[4] = { 13610, 13613, 13614, 13615 }, STUCK[4] = { 13641, 13645, 13646, 13647 };
static const short TOP[4] = { 13531, 13532, 13564, 13565 };

enum { Z_WALL = 4, Z_OOMLA = 7, Z_EYES = 8, Z_FLOWER = 9, Z_STAIRS = 0xb, Z_TEXT = 0xc, Z_BEETLE = 0xd, Z_JAR = 0xe,
       Z_CHARS = 0xf, Z_SPOT = 0x10, Z_BUTTON = 0x11, Z_KIT = 0x12, Z_HELD = 0x1c, Z_LAPTRAP = 0x1d };
enum { ST_NEED = 1, ST_NONE = 2, ST_PLAY = 3, ST_DONE = 4, ST_WAS_DONE = 7 };
enum { BG_GONE, BG_WAIT, BG_WALL };

typedef struct { signed char dots, colour; unsigned char hidden; } Cell;
typedef struct { int dots, colour, state, x, y; Obj *spr; } Bug;
typedef struct { int a, b; signed char colours[5], dots[5]; int nc, nd; } Range;

typedef struct M2 {
    Obj *self;
    int lvl, practice, logic, set, variant, saved;
    Obj *scene;
    Obj *santiago, *joni, *lt, *oomla, *eyes, *eyes_close, *follow, *fidgets;
    Obj *wall, *text, *held_c, *stairs_a, *stairs_b, *jar, *spit;
    Obj *flower[3], *glow[3];
    Obj *spot_kit, *spot_radio, *spot_fwd, *spot_back, *spot_block, *spot_oomla, *btn_map;
    int cols, rows, x0, y0;
    Cell cell[17 * 12];
    /* the M2DS file */
    struct { int dots, colour; } bdef[5]; int nb;
    struct { int x, y, dots, colour; } tdef[17 * 12]; int nt;
    Range rng[8]; int nr, include;
    char message[128];
    /* play */
    Bug bug[5]; int nbug, order[5];
    Bug *cur, *held; int prevx, prevy;
    int eaten[3], flowers_left, stairs_down, completed;
    int state, intro_first, eyes_open, hint, toggle_s, toggle_b, toggle_p, toggle_o, wrong, stuck_i, grab_said, t_sant, t_joni, t_oomla;
    int cascade_row; uint32_t cascade_due; Obj *cascade_act;
    int flash; uint32_t flash_t;
    Obj *eye_act;
    void (*next)(struct M2 *d);
    Font *font; uint8_t ink;
} M2;

#define RBASE(d) (0x1D2 + (d)->lvl * 0x100)
static M2 *g_m2;
static int g_session_seen, g_wrong_said;   /* DAT_00532954, DAT_00532958 */

static int rnd(int n) { return n > 0 ? rand() % n : 0; }
static void del(Obj **o) { if (*o) { obj_delete(*o); *o = NULL; } }
static void fire(M2 *d, const char *ev) { obj_fire(d->self, ev); }
static Cell *at(M2 *d, int x, int y) { return x >= 0 && y >= 0 && x < d->cols && y < d->rows ? &d->cell[y * d->cols + x] : NULL; }
static int bug_count(M2 *d) { int n = 0; for (int i = 0; i < d->nbug; i++) n += d->bug[i].state != BG_GONE; return n; }
static int has_jar(M2 *d) { return d->practice || scene_tool_count(d->lvl + 5) > 0; }

/* ================================================================ the M2DS file <logic * 10 + level * 100 + variant>
 * "//" comments; sections: "Message <the rest of the line>", "Beetles" (<colour> <spots> pairs, either order),
 * "Tiles" (<x> <y> <colour> <spots>, 1-based), "Exclude <from> <to>" / "Include <from> <to>" (columns), then
 * colours and spot counts the random tiles there may not / must have (uses_beetles). */
static int next_tok(const char **p, const char *end, char *out, int n) {
    const char *s = *p;
    for (;;) {
        while (s < end && (unsigned char)*s <= ' ') s++;
        if (s + 1 < end && s[0] == '/' && s[1] == '/') { while (s < end && *s != '\r' && *s != '\n') s++; continue; }
        break;
    }
    int k = 0;
    while (s < end && (unsigned char)*s > ' ') { if (k < n - 1) out[k++] = (char)tolower((unsigned char)*s); s++; }
    out[k] = 0; *p = s;
    return k > 0;
}
static int colour_of(const char *t) { for (int i = 0; i < 5; i++) if (!strcmp(t, COLOURS[i])) return i; return -1; }
static void pair(const char *a, const char *b, int *dots, int *colour) {   /* "<colour> <n>" or "<n> <colour>" */
    int c = colour_of(a);
    if (c >= 0) { *colour = c; *dots = atoi(b) - 1; } else { *dots = atoi(a) - 1; *colour = colour_of(b); }
    if (*colour < 0) *colour = 0;
    if (*dots < 0 || *dots > 4) *dots = 0;
}
static void list_edit(signed char *l, int *n, int v, int include) {
    if (include) { if (*n < 5) l[(*n)++] = (signed char)v; return; }
    for (int i = 0; i < *n; i++) if (l[i] == v) { l[i] = l[--*n]; return; }
}
static int load_set(M2 *d) {
    int id = d->logic * 10 + (d->lvl + 1) * 100 + d->variant;
    const Res *r = grp_find(FOURCC('M', '2', 'D', 'S'), (uint32_t)id);
    if (!r) { log_msg("MMA2: beetle file M2DS %d not found", id); return 0; }
    const char *p = (const char *)r->data, *end = p + r->size;
    char a[64], b[64], c[64], e[64];
    int sec = 0;
    Range *cr = NULL;
    while (next_tok(&p, end, a, sizeof a)) {
        if (!strcmp(a, "beetles")) { sec = 1; continue; }
        if (!strcmp(a, "tiles")) { sec = 2; continue; }
        if (!strcmp(a, "exclude") || !strcmp(a, "include")) {
            int inc = a[0] == 'i';
            next_tok(&p, end, b, sizeof b); next_tok(&p, end, c, sizeof c);
            cr = d->nr < 8 ? &d->rng[d->nr++] : NULL;
            if (cr) {
                memset(cr, 0, sizeof *cr);
                cr->a = atoi(b) - 1; cr->b = atoi(c) - 1;
                if (!inc) { for (int i = 0; i < 5; i++) { cr->colours[i] = (signed char)i; cr->dots[i] = (signed char)i; } cr->nc = cr->nd = 5; }
            }
            d->include = inc; sec = 3;
            continue;
        }
        if (!strcmp(a, "message")) {
            while (p < end && (*p == ' ' || *p == '\t')) p++;
            int k = 0;
            while (p < end && *p != '\r' && *p != '\n') { if (k < (int)sizeof d->message - 1) d->message[k++] = *p; p++; }
            while (k > 0 && (unsigned char)d->message[k - 1] <= ' ') k--;
            d->message[k] = 0; sec = 0;
            continue;
        }
        if (sec == 1) {
            if (!next_tok(&p, end, b, sizeof b)) break;
            if (d->nb < 5) { pair(a, b, &d->bdef[d->nb].dots, &d->bdef[d->nb].colour); d->nb++; }
        } else if (sec == 2) {
            if (!next_tok(&p, end, b, sizeof b) || !next_tok(&p, end, c, sizeof c) || !next_tok(&p, end, e, sizeof e)) break;
            if (d->nt < 17 * 12) { d->tdef[d->nt].x = atoi(a) - 1; d->tdef[d->nt].y = atoi(b) - 1; pair(c, e, &d->tdef[d->nt].dots, &d->tdef[d->nt].colour); d->nt++; }
        } else if (sec == 3 && cr) {
            int col = colour_of(a);
            if (col >= 0) list_edit(cr->colours, &cr->nc, col, d->include);
            else { int n = atoi(a) - 1; if (n >= 0 && n <= 4) list_edit(cr->dots, &cr->nd, n, d->include); }
        }
    }
    log_msg("MMA2: level %d, beetle file %d (%d beetles, %d path tiles, \"%s\")", d->lvl + 1, id, d->nb, d->nt, d->message);
    return d->nb > 0;
}

/* ================================================================ the wall (MMA2Tiles) */
static void wall_shape(M2 *d) {
    for (int i = 0; i < d->cols * d->rows; i++) { d->cell[i].dots = -2; d->cell[i].colour = -2; d->cell[i].hidden = 0; }
    for (const Gap *g = GAPS[d->lvl]; g->row >= 0; g++)
        for (int x = g->from; x <= g->to; x++) { Cell *c = at(d, x, g->row); if (c) c->dots = c->colour = -1; }
}
/* uses_rtl_45a380: the path tiles from the file, the rest at random within the column's rules */
static void wall_fill(M2 *d) {
    for (int i = 0; i < d->nt; i++) { Cell *c = at(d, d->tdef[i].x, d->tdef[i].y); if (c && c->dots != -1) { c->dots = (signed char)d->tdef[i].dots; c->colour = (signed char)d->tdef[i].colour; } }
    static const Range ALL = { 0, 99, { 0, 1, 2, 3, 4 }, { 0, 1, 2, 3, 4 }, 5, 5 };
    for (int y = 0; y < d->rows; y++)
        for (int x = 0; x < d->cols; x++) {
            Cell *c = at(d, x, y);
            if (c->dots != -2) continue;
            const Range *r = &ALL;
            for (int i = 0; i < d->nr; i++) if (x >= d->rng[i].a && x <= d->rng[i].b) { r = &d->rng[i]; break; }
            int pc = r->nc ? r->colours[rnd(r->nc)] : rnd(5), pd = r->nd ? r->dots[rnd(r->nd)] : rnd(5);
            if (!d->include) { c->colour = (signed char)pc; c->dots = (signed char)pd; }
            else if (rnd(2) == 0) { c->dots = (signed char)pd; c->colour = (signed char)rnd(5); }
            else { c->colour = (signed char)pc; c->dots = (signed char)rnd(5); }
        }
}
static void tile_center(M2 *d, int x, int y, int *cx, int *cy) { *cx = d->x0 + x * CW + 16; *cy = d->y0 + y * CH + 12; }

static AnimRes g_tiles[5], g_hi, g_hi_hidden; static int g_tiles_lvl = -1;
static void tiles_load(M2 *d) {
    for (int i = 0; i < 5; i++) { if (g_tiles[i].ok) anim_res_free(&g_tiles[i]); anim_res_load(&g_tiles[i], (uint32_t)(TILE_ART + d->set * 5 + i)); }
    if (g_hi.ok) anim_res_free(&g_hi);
    if (g_hi_hidden.ok) anim_res_free(&g_hi_hidden);
    anim_res_load(&g_hi, HILITE); anim_res_load(&g_hi_hidden, HILITE_HIDDEN);
    g_tiles_lvl = d->lvl;
}
static void tiles_free(void) {
    for (int i = 0; i < 5; i++) if (g_tiles[i].ok) anim_res_free(&g_tiles[i]);
    if (g_hi.ok) anim_res_free(&g_hi);
    if (g_hi_hidden.ok) anim_res_free(&g_hi_hidden);
    g_tiles_lvl = -1;
}
static uint8_t g_swap[5][256];
static void swaps_make(void) {
    for (int c = 0; c < 5; c++) {
        for (int i = 0; i < 256; i++) g_swap[c][i] = (uint8_t)i;
        for (int k = 2; k >= 0; k--) g_swap[c][COLOUR_SWAP[c][2 * k]] = COLOUR_SWAP[c][2 * k + 1];
    }
}
static int first_pic_step(AnimRes *r, int n) {   /* the step of the n-th picture (past the last: the last) */
    if (!r->ok || !r->a.nseqs) return -1;
    AseqSeq *q = &r->a.seqs[0];
    int k = 0, last = -1;
    for (int i = 0; i < q->nsteps; i++) if (q->steps[i].cel >= 0) { last = i; if (k++ == n) return i; }
    return last;
}
static void wall_draw(void *ctx, Obj *o, uint8_t *fb, const Clip *clip) {
    M2 *d = ctx; (void)o;
    const uint8_t *was = cel_remap;
    for (int y = 0; y < d->rows; y++)
        for (int x = 0; x < d->cols; x++) {
            Cell *c = at(d, x, y);
            if (c->dots < 0 || c->dots > 4 || c->colour < 0 || c->colour > 4 || c->hidden) continue;
            AnimRes *r = &g_tiles[c->dots];
            int st = first_pic_step(r, 0);
            if (st < 0) continue;
            cel_remap = g_swap[(int)c->colour];
            anim_res_draw_step(r, fb, clip, 0, st, d->x0 + x * CW, d->y0 + y * CH);
        }
    /* the tile a beetle just stepped onto flashes once (uses_vtable_OMLink_74, from OMLink_148) */
    Cell *h = d->flash >= 0 ? &d->cell[d->flash] : NULL;
    int k = (int)((obj_now - d->flash_t) / 125);
    if (h && k < 4 && h->colour >= 0 && h->colour <= 4) {
        AnimRes *r = h->hidden ? &g_hi_hidden : &g_hi;
        int st = first_pic_step(r, k);
        cel_remap = g_swap[(int)h->colour];
        if (st >= 0) anim_res_draw_step(r, fb, clip, 0, st, d->x0 + d->flash % d->cols * CW, d->y0 + d->flash / d->cols * CH);
    } else d->flash = -1;
    cel_remap = was;
}
static void text_draw(void *ctx, Obj *o, uint8_t *fb, const Clip *clip) {
    M2 *d = ctx; (void)o;
    if (!d->font || !d->message[0]) return;
    int px = 14;
    ttf_draw(d->font, px, fb, SCREEN_W, clip, 324 - ttf_text_width(d->font, px, d->message, -1) / 2, 76 + ttf_ascent(d->font, px), d->message, -1, d->ink);
}

/* ================================================================ the scene's queue */
static void say_to(Obj *seq, Obj *who, int wave) { if (wave > 0) mg_seq_add(seq, mg_speech(who, wave)); }
static Obj *queue_seq(void) { return mg_seq(NULL); }
static void run(M2 *d, Obj *a) {
    if (!a) return;
    char r[16]; snprintf(r, sizeof r, "#%d", a->id);
    const char *argv[1] = { r };
    obj_play(d->scene, "addToQueueBack", 1, argv, 0);
    obj_delete(a);
    obj_play(d->scene, "startQueue", 0, NULL, 0);
}
#define THEN(name, fn) static void name(void *c) { ((M2 *)c)->next = fn; }
static void tick_next(M2 *d) { void (*f)(M2 *) = d->next; if (f) { d->next = NULL; f(d); } }

/* ---- the Oomla's eyes (MMA2OpenEyesAction / MMA2CloseEyesAction) */
static void eyes_set(M2 *d, int open) {
    d->eyes_open = open;
    mg_show(d->eyes_close, 0);
    mg_pic(d->eyes, open ? 999 : 0);
}
static void eyes_done(void *ctx) {
    M2 *d = g_m2; (void)ctx;
    if (!d) return;
    eyes_set(d, ctx != NULL);
    Obj *a = d->eye_act; d->eye_act = NULL;
    mg_finish(a);
}
static void eo_s(void *c, Obj *a) {
    M2 *d = c;
    if (d->eyes_open || !mg_ap(d->eyes)) { mg_finish(a); return; }
    d->eye_act = a; snd_play(0x3464, 0, 256);
    mg_play(d->eyes, eyes_done, (void *)1);
}
static void ec_s(void *c, Obj *a) {
    M2 *d = c;
    if (!d->eyes_open || !mg_ap(d->eyes_close)) { eyes_set(d, 0); mg_finish(a); return; }
    d->eye_act = a; snd_play(0x3481, 0, 256);
    mg_show(d->eyes, 0);
    mg_play(d->eyes_close, eyes_done, NULL);
}
static void eo_h(void *c) { M2 *d = c; d->eye_act = NULL; eyes_set(d, 1); }
static void ec_h(void *c) { M2 *d = c; d->eye_act = NULL; eyes_set(d, 0); }
static Obj *eyes_open(M2 *d) { return mg_call(eo_s, eo_h, d); }
static Obj *eyes_close(M2 *d) { return mg_call(ec_s, ec_h, d); }
static void oomla_says(M2 *d, Obj *seq, int w1, int w2, int w3) {   /* MMA2OpenEyes, then the speeches */
    mg_seq_add(seq, eyes_open(d));
    say_to(seq, d->oomla, w1); say_to(seq, d->oomla, w2); say_to(seq, d->oomla, w3);
}

static void do_open_kit(void *c) { (void)c; scene_toolkit_open_now(Z_KIT, 1); }   /* the beetle jars' pouch */
static void do_close_kit(void *c) { (void)c; scene_toolkit_close(); }

/* ---- the beetles: one sprite each, whose animation changes (BeetleAction and its kinds) */
static int bug_anim_id(M2 *d, Bug *b, int base) { return base + d->set * 5 + b->dots; }
static void bug_load(M2 *d, Bug *b, int base, int keep_origin) {
    AnimPlayer *p = mg_ap(b->spr);
    int ox = p ? p->x : 0, oy = p ? p->y : 0;
    if (p) { p->done = NULL; ap_free(p); }
    else return;
    if (ap_load(p, (uint32_t)bug_anim_id(d, b, base), keep_origin ? ox : AO_COORDS, keep_origin ? oy : AO_COORDS) != 0)
        log_msg("MMA2: beetle animation %d not found", bug_anim_id(d, b, base));
    if (keep_origin) { p->x = ox; p->y = oy; }
}
static void bug_rest(M2 *d, Bug *b) {   /* the idle picture, on its tile or at its place along the bottom */
    bug_load(d, b, B_IDLE, 1);
    if (b->state == BG_WALL) { int cx, cy; tile_center(d, b->x, b->y, &cx, &cy); mg_center(b->spr, cx, cy, 0); }
    else if (b->state == BG_WAIT) mg_place(b->spr, START_X[d->nbug][b - d->bug], 445);
    mg_pic(b->spr, 0);
    mg_show(b->spr, b->state != BG_GONE);
}
/* each running animation keeps the action that waits for it in its own slot (several play at once) */
static void slot_done(void *ctx) { Obj **slot = ctx; Obj *a = *slot; *slot = NULL; mg_finish(a); }
/* BugMoveAction: one step on the wall (y -1: the ledge along the top) */
typedef struct { M2 *d; Bug *b; int x, y; Obj *act; } MoveArg;
static MoveArg g_moves[32]; static int g_move_i;
static MoveArg *move_arg(M2 *d, Bug *b, int x, int y) { MoveArg *m = &g_moves[g_move_i++ & 31]; m->d = d; m->b = b; m->x = x; m->y = y; m->act = NULL; return m; }
static void mv_place(M2 *d, Bug *b) { int cx, cy; tile_center(d, b->x, b->y, &cx, &cy); mg_center(b->spr, cx, cy, 0); }
static void mv_start(void *c, Obj *a) {
    MoveArg *m = c; M2 *d = m->d; Bug *b = m->b;
    int base = m->x > b->x ? B_RIGHT : m->x < b->x ? B_LEFT : m->y < b->y ? B_UP : m->y > b->y ? B_DOWN : 0;
    int snd = m->x > b->x ? 0x346e : m->x < b->x ? 0x346f : m->y < b->y ? 0x3470 : 0x3471;
    if (!base) { mg_finish(a); return; }
    bug_load(d, b, B_IDLE, 1); mv_place(d, b);
    bug_load(d, b, base, 1);
    ap_add_frame_sound(mg_ap(b->spr), 4, snd);
    b->x = m->x; b->y = m->y;
    m->act = a;
    mg_play(b->spr, slot_done, &m->act);
}
static void mv_halt(void *c) { MoveArg *m = c; m->act = NULL; m->b->x = m->x; m->b->y = m->y; }
static void flash(M2 *d, int x, int y) { if (at(d, x, y)) { d->flash = y * d->cols + x; d->flash_t = obj_now; } }
static void after_move(void *c) {   /* the idle picture where the move ended */
    MoveArg *m = c; M2 *d = m->d; Bug *b = m->b;
    bug_load(d, b, B_IDLE, 1); mv_place(d, b); mg_pic(b->spr, 0);
    flash(d, b->x, b->y);
}
static Obj *bug_move(M2 *d, Bug *b, int x, int y) {
    MoveArg *m = move_arg(d, b, x, y);
    return mg_seq(mg_call(mv_start, mv_halt, m), mg_now(after_move, m), NULL);
}
/* BugGrabAction: the beetle onto its first tile */
static void grab_start(void *c, Obj *a) {
    MoveArg *m = c; M2 *d = m->d; Bug *b = m->b;
    b->state = BG_WALL; b->x = m->x; b->y = m->y;
    bug_load(d, b, B_IDLE, 0); mv_place(d, b);
    ap_add_frame_sound(mg_ap(b->spr), 1, GRAB_SND[rnd(4)]);
    mg_show(b->spr, 1);
    m->act = a;
    mg_play(b->spr, slot_done, &m->act);
}
static void grab_end(void *c) { MoveArg *m = c; flash(m->d, m->x, m->y); }
static void grab_halt(void *c) { MoveArg *m = c; m->act = NULL; m->b->state = BG_WALL; m->b->x = m->x; m->b->y = m->y; bug_rest(m->d, m->b); }
static Obj *bug_grab(M2 *d, Bug *b, int x, int y) { MoveArg *m = move_arg(d, b, x, y); return mg_seq(mg_call(grab_start, grab_halt, m), mg_now(grab_end, m), NULL); }
/* BugOuchAction / BugOutAction / EatFlowerAction / the landing: one play of an animation where the beetle is */
typedef struct { M2 *d; Bug *b; int base, step, snd, gone; Obj *act; } PlayArg;
static PlayArg g_plays[32]; static int g_play_i;
static void pl_end(void *c) {
    PlayArg *p = c;
    if (p->gone) { p->b->state = BG_GONE; mg_show(p->b->spr, 0); if (p->d->cur == p->b) p->d->cur = NULL; }
    else bug_rest(p->d, p->b);
}
static void pl_done(void *ctx) { PlayArg *p = ctx; Obj *a = p->act; p->act = NULL; pl_end(p); mg_finish(a); }
static void pl_start(void *c, Obj *a) {
    PlayArg *p = c;
    if (p->b->state == BG_GONE) { mg_finish(a); return; }
    if (p->b->state == BG_WALL) { bug_load(p->d, p->b, B_IDLE, 1); mv_place(p->d, p->b); }
    else if (p->base == B_LAND) { bug_load(p->d, p->b, B_IDLE, 1); mg_place(p->b->spr, START_X[p->d->nbug][p->b - p->d->bug], 445); }
    bug_load(p->d, p->b, p->base, 1);
    if (p->step > 0) ap_add_frame_sound(mg_ap(p->b->spr), p->step, p->snd);
    p->act = a;
    mg_play(p->b->spr, pl_done, p);
}
static void pl_halt(void *c) { ((PlayArg *)c)->act = NULL; pl_end(c); }
static Obj *bug_play(M2 *d, Bug *b, int base, int step, int snd, int gone) {
    PlayArg *p = &g_plays[g_play_i++ & 31];
    p->act = NULL; p->d = d; p->b = b; p->base = base; p->step = step; p->snd = snd; p->gone = gone;
    return mg_call(pl_start, pl_halt, p);
}
static Obj *bug_ouch(M2 *d, Bug *b) { return bug_play(d, b, B_OUCH, 2, 0x3472, 0); }
static Obj *bug_out(M2 *d, Bug *b) { return bug_play(d, b, B_OUT, 1, 0x3473, 1); }

/* uses_vtable_Action_2 / part_of_vtable_Action_15: can the beetle on the wall go anywhere from (x, y)? */
static int can_step(M2 *d, Bug *b, int x, int y) {
    Cell *c = at(d, x, y);
    if (!c || c->dots < 0 || (x == d->prevx && y == d->prevy)) return 0;
    if (c->hidden) return 1;
    int ok = c->dots == b->dots || c->colour == b->colour;
    return d->logic == 3 ? !ok : ok;
}
static int has_moves(M2 *d, Bug *b) {
    return can_step(d, b, b->x, b->y - 1) || can_step(d, b, b->x, b->y + 1) || can_step(d, b, b->x - 1, b->y) || can_step(d, b, b->x + 1, b->y);
}
static int flower_at(M2 *d, int x) { return d->lvl == 0 || x < 6 ? 0 : x < 11 ? 1 : 2; }   /* part_of_vtable_Action_14 */

static void step58(M2 *d); static void step59(M2 *d); static void step60(M2 *d); static void step61(M2 *d);
THEN(then58, step58) THEN(then59, step59) THEN(then60, step60) THEN(then61, step61)

/* ---- the flower eaten (EatFlowerAction, uses_vtable_OMLink_68 / 88) */
static int g_eat_fi;
static void eat_end(M2 *d) {
    int fi = g_eat_fi;
    if (fi < 0 || fi > 2) return;
    d->eaten[fi] = 1;
    mg_show(d->flower[fi], 0);
    if (d->flowers_left > 0) { del(&d->glow[d->flowers_left - 1]); d->flowers_left--; }
}
static Obj *g_eat_act, *g_spit_act;
static void eat_done(void *ctx) { M2 *d = g_m2; (void)ctx; Obj *a = g_eat_act; g_eat_act = NULL; if (d) eat_end(d); mg_finish(a); }
static void eat_start(void *c, Obj *a) {
    M2 *d = c; int fi = g_eat_fi;
    Obj *f = d->flower[fi];
    int r[4] = { 0 };
    if (!f || !mg_rect(f, r)) { eat_end(d); mg_finish(a); return; }
    AnimPlayer *p = mg_ap(f);
    p->done = NULL; ap_free(p);
    ap_load(p, 13738, r[0] - 10, r[1]);
    p->x = r[0] - 10; p->y = r[1];
    mg_remap(f, COLOUR_SWAP[d->lvl], 3);
    g_eat_act = a;
    mg_play(f, eat_done, NULL);
}
static void eat_halt(void *c) { g_eat_act = NULL; eat_end(c); }
static void bug_gone(void *c) { M2 *d = c; if (d->cur) { d->cur->state = BG_GONE; mg_show(d->cur->spr, 0); d->cur = NULL; } }

/* uses_vtable_Action_58: after a move: at the top, the beetle walks to a flower and eats it; stuck, it flies off */
static void step58(M2 *d) {
    Bug *b = d->cur;
    if (!b) return;
    if (b->y == 0) {
        int fi = flower_at(d, b->x);
        if (fi < NFLOWERS[d->lvl] && !d->eaten[fi]) {
            Obj *seq = queue_seq();
            int r = rnd(4);
            say_to(seq, r < 2 ? d->santiago : d->joni, TOP[r]);
            mg_seq_add(seq, bug_move(d, b, b->x, -1));
            for (int x = b->x; x != FLOWER_COL[d->lvl][fi]; ) { x += x < FLOWER_COL[d->lvl][fi] ? 1 : -1; mg_seq_add(seq, bug_move(d, b, x, -1)); }
            g_eat_fi = fi;
            mg_seq_add(seq, bug_play(d, b, B_EAT, 4, 0x3474, 0));
            mg_seq_add(seq, mg_now(bug_gone, d));
            mg_seq_add(seq, mg_call(eat_start, eat_halt, d));
            Obj *all = queue_seq();
            mg_seq_add(all, mg_noint(seq));
            mg_seq_add(all, mg_now(then59, d));
            run(d, all);
            return;
        }
    }
    if (has_moves(d, b)) return;
    /* stuck */
    Obj *seq = queue_seq();
    mg_seq_add(seq, mg_delay_ms(300));
    oomla_says(d, seq, STUCK[d->stuck_i], 0, 0);
    mg_seq_add(seq, bug_out(d, b));
    if (bug_count(d) < 2) say_to(seq, d->oomla, 0x354c);
    else { say_to(seq, d->oomla, 0x354a); say_to(seq, d->oomla, 0x354b); }
    d->stuck_i = (d->stuck_i + 1) & 3;
    mg_seq_add(seq, mg_now(then60, d));
    run(d, seq);
}
/* uses_vtable_Action_59: a flower eaten; the last one brings the stairs down */
static void do_lower(void *c);
static void step59(M2 *d) {
    Obj *seq = queue_seq();
    mg_seq_add(seq, eyes_open(d));
    int n = NFLOWERS[d->lvl], left = d->flowers_left, all = left == 0;
    if (n == 1) say_to(seq, d->oomla, 0x3556);
    else if (n == 2) { if (left == 1) { say_to(seq, d->oomla, 0x3557); say_to(seq, d->oomla, 0x3558); } else say_to(seq, d->oomla, 0x3559); }
    else if (left == 2) { say_to(seq, d->oomla, 0x3557); say_to(seq, d->oomla, 0x355a); }
    else if (left == 1) { say_to(seq, d->oomla, 0x355b); say_to(seq, d->oomla, 0x3558); }
    else say_to(seq, d->oomla, 0x355c);
    if (!all) { mg_seq_add(seq, mg_now(then60, d)); run(d, seq); return; }
    mg_seq_add(seq, mg_now(do_lower, d));
    Obj *outs = mg_par(NULL);
    for (int i = 0; i < d->nbug; i++) if (d->bug[i].state != BG_GONE) mg_seq_add(outs, bug_out(d, &d->bug[i]));
    mg_seq_add(seq, outs);
    if (!d->practice) {
        mg_seq_add(seq, mg_anim_act(0x35d6, 10, 0x347e));
        mg_seq_add(seq, mg_now(then61, d));
    } else {
        d->state = ST_DONE;
        say_to(seq, d->joni, 0x359e);
    }
    run(d, seq);
}
/* the stairs (part_of_OldStyleSeven_4, uses_vtable_OMLink_72 / 135) */
static void stairs_rest(M2 *d) { mg_pic(d->stairs_a, 999); mg_pic(d->stairs_b, 999); }
static void stairs_done(void *ctx) { (void)ctx; M2 *d = g_m2; if (d) stairs_rest(d); }
static void do_lower(void *c) {
    M2 *d = c;
    d->stairs_down = 1; d->completed = 1;
    mg_show(d->spot_block, 0);
    AnimPlayer *p = mg_ap(d->stairs_a);
    if (p) ap_add_frame_sound(p, STAIRS_STEP[d->lvl], STAIRS_SND[d->lvl]);
    mg_play(d->stairs_a, stairs_done, NULL);
    mg_play(d->stairs_b, NULL, NULL);
}
/* uses_vtable_Action_60: out of beetles? then more from the toolkit */
static void out_of_beetles(M2 *d, Obj *seq, int s1, int s2) {
    say_to(seq, d->santiago, s1); say_to(seq, d->santiago, s2);
    mg_seq_add(seq, mg_now(do_open_kit, d));
    if (!has_jar(d)) {
        say_to(seq, d->joni, 0x34eb); say_to(seq, d->joni, 0x34ec); say_to(seq, d->joni, 0x34ed);
        mg_seq_add(seq, mg_now(do_close_kit, d));
        d->state = ST_NONE;
    } else { say_to(seq, d->joni, 0x34e9); say_to(seq, d->joni, 0x34ea); d->state = ST_NEED; }
}
static void step60(M2 *d) {
    if (bug_count(d) > 0 || d->stairs_down) return;
    mg_show(d->spot_block, 0);
    Obj *seq = queue_seq();
    out_of_beetles(d, seq, 0x34d6, 0x34d7);
    if (d->state == ST_NONE) oomla_says(d, seq, 0x3528, 0, 0);
    run(d, seq);
}
/* uses_vtable_Action_61: the stairs are down */
static void step61(M2 *d) {
    d->state = ST_DONE;
    mg_show(d->text, 1);
    Obj *seq = queue_seq();
    oomla_says(d, seq, 0x355d, 0, 0);
    if (d->lvl == 3) { say_to(seq, d->santiago, DONE_A[d->lvl]); say_to(seq, d->joni, DONE_B[d->lvl]); }
    else { say_to(seq, d->joni, DONE_A[d->lvl]); say_to(seq, d->santiago, DONE_B[d->lvl]); }
    run(d, seq);
}

/* ---- uses_vtable_Action_53: the beetle b to tile (x, y) */
static void put_back(void *c) { M2 *d = c; for (int i = 0; i < d->nbug; i++) if (d->bug[i].state == BG_WAIT) bug_rest(d, &d->bug[i]); }
static void act53(M2 *d, Bug *b, int x, int y) {
    if (d->stairs_down) return;
    Cell *c = at(d, x, y);
    Obj *seq = queue_seq();
    if (d->cur && b != d->cur) {                /* another beetle while one is on the wall */
        mg_seq_add(seq, mg_now(put_back, d));
        mg_seq_add(seq, eyes_open(d));
        if (!d->toggle_o) { say_to(seq, d->oomla, 0x3552); say_to(seq, d->oomla, d->logic == 3 ? 0x3555 : 0x3553); }
        else say_to(seq, d->oomla, 0x3554);
        d->toggle_o = !d->toggle_o;
        run(d, seq); return;
    }
    if (!c || c->dots < 0 || (d->cur && x == b->x && y == b->y)) { obj_delete(seq); put_back(d); return; }
    int valid = c->hidden || c->dots == b->dots || c->colour == b->colour;
    if (!c->hidden && d->logic == 3) valid = !valid;
    if (!d->cur) {                              /* onto the wall: the bottom row only */
        if (y == d->rows - 1 && valid) {
            d->cur = b; d->prevx = d->prevy = -1;
            mg_seq_add(seq, bug_grab(d, b, x, y));
            b->state = BG_WALL; b->x = x; b->y = y;
            if (has_moves(d, b)) {
                mg_seq_add(seq, eyes_open(d));
                if (d->lvl == 0 && !d->grab_said) { say_to(seq, d->oomla, 0x352a); say_to(seq, d->oomla, d->logic == 3 ? 0x352c : 0x352b); d->grab_said = 1; }
                else say_to(seq, d->oomla, GOOD[rnd(4)]);
            }
            mg_seq_add(seq, mg_now(then58, d));
        } else {
            mg_seq_add(seq, mg_now(put_back, d));
            mg_seq_add(seq, eyes_open(d));
            if (y == d->rows - 1) {
                if (!d->toggle_b) { say_to(seq, d->oomla, 0x3530); say_to(seq, d->oomla, d->logic == 3 ? 0x3534 : 0x3531); }
                else { say_to(seq, d->oomla, 0x3532); say_to(seq, d->oomla, d->logic == 3 ? 0x3535 : 0x3533); }
            } else say_to(seq, d->oomla, d->toggle_b ? 0x3551 : 0x3550);
            d->toggle_b = !d->toggle_b;
        }
        run(d, seq); return;
    }
    if (x == d->prevx && y == d->prevy) {       /* back where it came from */
        mg_seq_add(seq, bug_ouch(d, b)); mg_seq_add(seq, eyes_open(d));
        say_to(seq, d->oomla, d->toggle_p ? 0x3548 : 0x3547);
        d->toggle_p = !d->toggle_p;
        run(d, seq); return;
    }
    int adj = (x == b->x && (y == b->y - 1 || y == b->y + 1)) || (y == b->y && (x == b->x - 1 || x == b->x + 1));
    if (!adj) {
        mg_seq_add(seq, bug_ouch(d, b)); mg_seq_add(seq, eyes_open(d));
        say_to(seq, d->oomla, 0x3541); say_to(seq, d->oomla, 0x3542);
        run(d, seq); return;
    }
    if (valid) {
        d->prevx = b->x; d->prevy = b->y;
        mg_seq_add(seq, bug_move(d, b, x, y));
        mg_seq_add(seq, mg_now(then58, d));
        run(d, seq); return;
    }
    /* a wrong move: the beetle flies off */
    mg_seq_add(seq, bug_ouch(d, b));
    mg_seq_add(seq, bug_out(d, b));
    if (d->wrong == 0) { say_to(seq, d->santiago, 0x34da); oomla_says(d, seq, 0x3537, d->logic == 3 ? 0x353f : 0x3538, 0); d->wrong++; }
    else if (d->wrong == 1) { oomla_says(d, seq, 0x3539, d->logic == 3 ? 0x3540 : 0x353a, 0); d->wrong++; }
    else oomla_says(d, seq, 0x353b + rnd(4), 0, 0);
    if (!g_wrong_said) { say_to(seq, d->oomla, 0x350b); say_to(seq, d->oomla, 0x350c); g_wrong_said = 1; }
    mg_seq_add(seq, mg_now(then60, d));
    run(d, seq);
}
/* uses_vtable_Action_52: a tile clicked */
static void wall_click(void *ctx, Obj *o, int x, int y) {
    M2 *d = ctx; (void)o;
    if (d->cascade_row >= 0) return;
    int tx = (x - d->x0) / CW, ty = (y - d->y0) / CH;
    if (d->held) {                              /* a beetle carried here */
        Bug *b = d->held; d->held = NULL;
        if (!scene_click_allowed()) { bug_rest(d, b); return; }
        act53(d, b, tx, ty);
        return;
    }
    if (!scene_click_allowed()) return;
    if (d->state == ST_NEED || d->state == ST_NONE) {
        Obj *seq = queue_seq();
        if (d->state == ST_NEED) { if (!d->toggle_s) say_to(seq, d->joni, 0x34f0); else say_to(seq, d->santiago, 0x34c8); }
        else { if (!d->toggle_s) say_to(seq, d->joni, 0x34f1); else say_to(seq, d->santiago, 0x3594); }
        d->toggle_s = !d->toggle_s;
        run(d, seq);
    } else if (d->state == ST_PLAY && d->cur) act53(d, d->cur, tx, ty);
}
/* a waiting beetle picked up (MMA2Scene's drag of a beetle, uses_vtable_Action_92) */
static void bug_press(void *ctx, Obj *o, int x, int y) {
    M2 *d = ctx; (void)x; (void)y;
    if (d->state != ST_PLAY || d->stairs_down) return;
    for (int i = 0; i < d->nbug; i++) {
        Bug *b = &d->bug[i];
        if (b->spr != o || b->state != BG_WAIT) continue;
        if (d->held) bug_rest(d, d->held);
        d->held = b;
        bug_load(d, b, B_IDLE, 1);
        mg_show(b->spr, 0);
        return;
    }
}
static void held_draw(void *ctx, Obj *o, uint8_t *fb, const Clip *clip) {
    M2 *d = ctx; (void)o;
    if (!d->held || !d->held->spr) return;
    Obj *s = d->held->spr;
    mg_center(s, obj_mouse_x(), obj_mouse_y(), 0);
    AnimPlayer *p = mg_ap(s);
    if (p && p->step < 0) ap_show_pic(p, 0);
    s->cls->draw(s, fb, clip);
}

/* ---- MMA2Scene::vf15: a tool dragged out of the toolkit */
static void make_beetles(M2 *d) {   /* uses_vtable_OMLink_142: the file's beetles, in the shuffled order */
    for (int k = 0; k < d->nbug; k++) {
        Bug *b = &d->bug[d->order[k]];
        b->dots = d->bdef[k].dots; b->colour = d->bdef[k].colour; b->state = BG_WAIT; b->x = b->y = -1;
        mg_remap(b->spr, COLOUR_SWAP[b->colour], 3);
        bug_load(d, b, B_IDLE, 0);
        mg_place(b->spr, START_X[d->nbug][d->order[k]], 445);
        mg_show(b->spr, 0);
    }
}
static void spit_start(void *c, Obj *a) {   /* SpitBeetlesAction: out of the jar, then each lands */
    M2 *d = c;
    mg_show(d->spit, 1);
    g_spit_act = a;
    mg_play(d->spit, slot_done, &g_spit_act);
}
static void spit_halt(void *c) { M2 *d = c; g_spit_act = NULL; mg_show(d->spit, 0); }
static void spit_hide(void *c) { M2 *d = c; mg_show(d->spit, 0); mg_show(d->spot_block, 1); }
static void step57(M2 *d);
THEN(then57, step57)
static int tool_drop(void *ctx, int type, int x, int y) {
    M2 *d = ctx; (void)x; (void)y;
    Obj *seq = queue_seq(); int ok = 0;
    if (d->state == ST_DONE || d->state == ST_WAS_DONE) { mg_seq_add(seq, mg_sound(0x346b)); say_to(seq, d->joni, 0x34fa); }
    else if (bug_count(d) < 1 && type == d->lvl + 5) {
        for (int i = 0; i < d->nbug; i++) d->order[i] = i;
        for (int i = 1; i < d->nbug; i++) { int j = rnd(i + 1), t = d->order[i]; d->order[i] = d->order[j]; d->order[j] = t; }
        make_beetles(d);
        Obj *land = mg_seq(NULL);   /* one at a time, the last first */
        for (int i = d->nbug - 1; i >= 0; i--) mg_seq_add(land, bug_play(d, &d->bug[i], B_LAND, 0, 0, 0));
        Obj *t = mg_seq(mg_call(spit_start, spit_halt, d), mg_now(spit_hide, d), land, mg_sprite_play(d->jar), NULL);
        mg_seq_add(seq, mg_noint(t));
        mg_seq_add(seq, mg_now(do_close_kit, d));
        say_to(seq, d->joni, 0x34ee);
        if (d->intro_first) { d->intro_first = 0; mg_seq_add(seq, mg_now(then57, d)); }
        d->state = ST_PLAY; ok = 1;
        log_msg("MMA2: %d beetles", d->nbug);
    } else if (bug_count(d) < 1) { mg_seq_add(seq, mg_sound(0x346b)); say_to(seq, d->santiago, type >= 5 && type <= 9 ? 0x34bf : 0x35a1); }
    else say_to(seq, d->santiago, 0x34c0);
    run(d, seq);
    return ok;
}
/* uses_vtable_Action_57: the first beetles out: how they climb */
static void step57(M2 *d) {
    Obj *seq = queue_seq();
    say_to(seq, d->joni, 0x34ef);
    mg_seq_add(seq, eyes_open(d));
    if (d->logic == 3) {
        say_to(seq, d->oomla, d->flowers_left != 1 ? 0x3507 : 0x3506); say_to(seq, d->oomla, EXPLAIN_B[d->set]);
        say_to(seq, d->oomla, 0x3505); say_to(seq, d->oomla, 0x3508); say_to(seq, d->oomla, 0x3509);
    } else {
        say_to(seq, d->oomla, d->flowers_left != 1 ? 0x3599 : 0x3502); say_to(seq, d->oomla, EXPLAIN_A[d->set]);
        say_to(seq, d->oomla, 0x3505); say_to(seq, d->oomla, 0x3508);
    }
    run(d, seq);
}
/* uses_vtable_Action_56: after the intro: the jar */
static void step56(M2 *d) {
    if (bug_count(d) >= 1) { d->state = ST_PLAY; return; }
    Obj *seq = queue_seq();
    out_of_beetles(d, seq, NEED_JAR[d->lvl], 0x34be);
    run(d, seq);
}
THEN(then56, step56)

/* ---- uses_vtable_Action_55: the intro */
static void intro(M2 *d) {
    int mode;
    if (d->practice) mode = 1;
    else if (!d->stairs_down) {
        if (!rec_i32(0x1CA)) { mode = 1; rec_set_i32(0x1CA, 1); }
        else mode = g_session_seen ? 2 : 3;
    } else {
        int prior = g_world.prior_scene - 0x3458;
        mode = g_world.prior_scene == 13000 || (prior >= 0 && prior <= 4 && d->lvl < prior) ? 4 : 5;
    }
    if (!d->practice) g_session_seen = 1;
    Obj *seq = queue_seq();
    switch (mode) {
    case 1:
        if (!d->practice) { say_to(seq, d->santiago, 0x34bc); say_to(seq, d->joni, 0x34e8); }
        mg_seq_add(seq, eyes_open(d));
        if (!d->practice) { say_to(seq, d->oomla, INTRO_A[d->lvl]); say_to(seq, d->oomla, 0x34ff); say_to(seq, d->oomla, 0x3500); }
        say_to(seq, d->oomla, INTRO_B[d->lvl]);
        mg_seq_add(seq, mg_now(then56, d));
        d->intro_first = 1;
        break;
    case 2:
        d->intro_first = 0;
        mg_seq_add(seq, eyes_open(d));
        if (!d->saved) { say_to(seq, d->oomla, 0x358d); say_to(seq, d->oomla, INTRO_B[d->lvl]); d->intro_first = 1; }
        else if (bug_count(d) < 1) { say_to(seq, d->oomla, 0x358e); say_to(seq, d->oomla, NO_BEETLES[d->lvl]); }
        else if (d->logic == 3) { say_to(seq, d->oomla, 0x355f); say_to(seq, d->oomla, 0x3560); }
        else { say_to(seq, d->oomla, 0x3561); say_to(seq, d->oomla, 0x3562); }
        mg_seq_add(seq, mg_now(then56, d));
        break;
    case 3:
        mg_seq_add(seq, eyes_open(d));
        say_to(seq, d->oomla, INTRO_A[d->lvl]); say_to(seq, d->oomla, 0x34ff);
        if (bug_count(d) == 0) {
            say_to(seq, d->oomla, d->lvl ? 0x358d : 0x3500); say_to(seq, d->oomla, INTRO_B[d->lvl]);
            mg_seq_add(seq, mg_now(then56, d));
            d->intro_first = 1;
        } else { d->state = ST_PLAY; mg_seq_add(seq, mg_now(then57, d)); }
        break;
    case 4: {                                   /* back from the wall above: they climb down (Santiago, then LT, Joni) */
        Obj *who[3] = { d->santiago, d->lt, d->joni };
        for (int i = 0; i < 3; i++) if (who[i]) obj_play(who[i], "hidePose", 0, NULL, 0);
        AnimPlayer tmp; memset(&tmp, 0, sizeof tmp);
        int ms = ap_load(&tmp, 0x34a7, AO_COORDS, AO_COORDS) == 0 && tmp.ms > 0 ? tmp.ms : 83;
        ap_free(&tmp);
        /* the original starts LT's and Joni's climbs from Santiago's frames 3 and 0x11 (TriggerActions) */
        Obj *par = mg_par(mg_seq(mg_sound(0x3485), NULL), mg_char_anim(d->santiago, 0x34a7),
                          mg_seq(mg_delay_ms(3 * ms), mg_char_anim(d->lt, 0x34a9), NULL),
                          mg_seq(mg_delay_ms(0x11 * ms), mg_char_anim(d->joni, 0x34a8), NULL), NULL);
        mg_seq_add(seq, mg_noint(par));
        d->state = ST_WAS_DONE;
        break;
    }
    default:                                    /* the stairs are down already */
        d->state = ST_WAS_DONE;
        break;
    }
    run(d, seq);
}

/* ---- the cascade (TileCascadeAction, MMA2Tiles::vf61): the tiles appear a row at a time from the top */
static void cascade_start(void *c, Obj *a) {
    M2 *d = c;
    for (int i = 0; i < d->cols * d->rows; i++) d->cell[i].hidden = 1;
    d->cascade_act = a; d->cascade_row = 0; d->cascade_due = obj_now + 125;
    snd_play(0x3463, 0, 256);
}
static void cascade_end(M2 *d) {
    for (int i = 0; i < d->cols * d->rows; i++) d->cell[i].hidden = 0;
    d->cascade_row = -1;
    Obj *a = d->cascade_act; d->cascade_act = NULL;
    mg_finish(a);
}
static void cascade_halt(void *c) { M2 *d = c; d->cascade_act = NULL; cascade_end(d); }
static void cascade_tick(M2 *d, uint32_t now) {
    if (!d->cascade_act || (int32_t)(now - d->cascade_due) < 0) return;
    d->cascade_due = now + 125;
    if (d->cascade_row >= d->rows) { cascade_end(d); return; }
    for (int x = 0; x < d->cols; x++) at(d, x, d->cascade_row)->hidden = 0;
    d->cascade_row++;
}
static void do_intro(void *c) { intro(c); }

/* ---- the stairs clicked (uses_vtable_Action_65): not yet, or up they go */
static void do_forward(void *c) { M2 *d = c; if (d->practice) g_world.prior_scene = 0x3458 + d->lvl; fire(d, d->practice ? "gotoPracticeMap" : "goForward"); }
static void climb(M2 *d) {
    int was_state = d->state;
    d->state = 0;
    Obj *par = mg_par(mg_char_anim(d->santiago, 0x34aa), mg_char_anim(d->joni, 0x34ab), mg_char_anim(d->lt, 0x34ac), NULL);
    if (d->eyes_open && d->follow) mg_seq_add(par, mg_sprite_play(d->follow));
    Obj *seq = queue_seq();
    mg_seq_add(seq, mg_noint(par));
    mg_seq_add(seq, eyes_close(d));
    if (!d->practice && d->lvl != 4 && was_state == ST_DONE) {
        int n = rec_i32(0x95A) + 1;
        if (n < 9) { char f[32]; snprintf(f, sizeof f, "MVInt%02d.smk", n); mg_seq_add(seq, mg_movie(f)); rec_set_i32(0x95A, n); }
    }
    mg_seq_add(seq, mg_now(do_forward, d));
    run(d, seq);
}
static void stairs_click(void *ctx, Obj *o, int x, int y) {
    M2 *d = ctx; (void)o; (void)x; (void)y;
    if (!d->state || !scene_click_allowed()) return;
    if (d->state == ST_DONE || d->state == ST_WAS_DONE) { climb(d); return; }
    Obj *seq = queue_seq(); say_to(seq, d->santiago, d->lvl ? 0x34c6 : 0x34c5); run(d, seq);
}
static void fwd_hit(void *ctx, Obj *o, const char *ev) { if (!strcmp(ev, "hit")) stairs_click(ctx, o, 0, 0); }
static void do_back(void *c) { M2 *d = c; g_world.prior_scene = 0x3458 + d->lvl; fire(d, "goBack"); }
static void back_hit(void *ctx, Obj *o, const char *ev) {
    M2 *d = ctx; (void)o;
    if (strcmp(ev, "hit") || !d->state || !scene_click_allowed()) return;
    d->state = 0;
    run(d, mg_seq(mg_now(do_back, d), NULL));
}
static void map_click(void *ctx, Obj *o, int x, int y) {
    M2 *d = ctx; (void)o; (void)x; (void)y;
    if (!d->state || !scene_click_allowed()) return;
    g_world.prior_scene = 0x3458 + d->lvl;   /* uses_gotoPracticeMap_2 */
    fire(d, "gotoPracticeMap");
}
static void kit_hit(void *ctx, Obj *o, const char *ev) { M2 *d = ctx; (void)o; if (!strcmp(ev, "hit") && d->state) obj_play(d->scene, "toggleToolkit", 0, NULL, 0); }
static void do_laptrap(void *c) { M2 *d = c; const char *argv[1] = { "29" }; obj_play(d->scene, "openLaptrap", 1, argv, 0); }
/* uses_vtable_Action_62 / 63 / 64: Santiago, Joni and the Oomla clicked (each with its own toggle: 0x110, 0x111, 0x112) */
static void santiago_click(M2 *d, Obj *seq) {
    static const short TIP[5][4] = { { 13517, 13517, 13517, 13517 }, { 13516, 13516, 13516, 13516 }, { 13519, 13519, 13519, 13519 },
                                     { 13521, 13521, 13520, 13520 }, { 13520, 13520, 13518, 13518 } };   /* DAT_0053291c by level, logic */
    switch (d->state) {
    case ST_NEED: say_to(seq, d->santiago, 0x34c8); break;
    case ST_NONE: say_to(seq, d->santiago, d->t_sant ? 0x3594 : 0x34ca); d->t_sant = !d->t_sant; break;
    case ST_PLAY:
        if (!d->t_sant) { say_to(seq, d->santiago, 0x34cb); say_to(seq, d->santiago, d->logic == 3 ? 0x34c9 : 0x34c7); }
        else { say_to(seq, d->santiago, TIP[d->lvl][(d->logic >= 1 && d->logic <= 4 ? d->logic : 1) - 1]); say_to(seq, d->santiago, d->logic == 3 ? 0x34d3 : 0x34d2); }
        d->t_sant = !d->t_sant;
        break;
    case ST_DONE: say_to(seq, d->santiago, 0x34d5); break;
    case ST_WAS_DONE: say_to(seq, d->santiago, 0x34d8); break;
    }
}
static void joni_click(M2 *d, Obj *seq) {
    int w = 0;
    switch (d->state) {
    case ST_NEED: w = 0x34f0; break;
    case ST_NONE: if (!d->t_joni) { say_to(seq, d->joni, 0x34ec); say_to(seq, d->joni, 0x34ed); } else w = 0x34f1; d->t_joni = !d->t_joni; break;
    case ST_PLAY: w = !d->t_joni ? (d->logic == 3 ? 0x34f3 : 0x34f2) : d->lvl ? 0x34f5 : 0x34f4; d->t_joni = !d->t_joni; break;
    case ST_DONE: w = 0x34f9; break;
    case ST_WAS_DONE: w = 0x34fa; break;
    }
    if (w) say_to(seq, d->joni, w);
}
static void oomla_click(M2 *d, Obj *seq) {
    static const short INTRO[5] = { 13569, 13585, 13586, 13587, 13588 };     /* DAT_005328e6 */
    mg_seq_add(seq, eyes_open(d));
    switch (d->state) {
    case ST_NEED: case ST_NONE:
        if (!d->t_oomla) { if (!d->practice) say_to(seq, d->oomla, 0x351f); say_to(seq, d->oomla, INTRO[d->lvl]); }
        else say_to(seq, d->oomla, 0x3520);
        d->t_oomla = !d->t_oomla;
        break;
    case ST_PLAY:
        if (d->t_oomla == 0) { say_to(seq, d->oomla, 0x359a); d->t_oomla = 1; }
        else if (d->t_oomla == 1 || d->practice) { say_to(seq, d->oomla, 0x3522); say_to(seq, d->oomla, d->logic == 3 ? 0x3521 : 0x3598); d->t_oomla = d->practice ? 0 : 2; }
        else {
            if (!d->lvl) { say_to(seq, d->oomla, 0x3523); say_to(seq, d->oomla, 0x3524); } else { say_to(seq, d->oomla, 0x3595); say_to(seq, d->oomla, 0x3596); }
            say_to(seq, d->oomla, 0x3525); d->t_oomla = 0;
        }
        break;
    case ST_DONE: say_to(seq, d->oomla, d->t_oomla ? 0x3527 : 0x3526); d->t_oomla = !d->t_oomla; break;
    case ST_WAS_DONE: say_to(seq, d->oomla, 0x3529); break;
    }
}
static void on_char(void *ctx, Obj *o, const char *ev);
static void oomla_hit(void *ctx, Obj *o, const char *ev) { M2 *d = ctx; (void)o; if (!strcmp(ev, "hit")) on_char(ctx, d->oomla, "clicked"); }
static void on_char(void *ctx, Obj *o, const char *ev) {
    M2 *d = ctx;
    if (strcmp(ev, "clicked")) return;
    if (o == d->lt) { if (d->state && !d->practice) run(d, mg_seq(mg_char_anim(d->lt, 0x3479), mg_now(do_laptrap, d), NULL)); return; }
    if (!d->state || d->held || d->stairs_down || !scene_click_allowed()) return;
    void (*fn)(M2 *, Obj *) = o == d->santiago ? santiago_click : o == d->joni ? joni_click : o == d->oomla ? oomla_click : NULL;
    if (!fn) return;
    Obj *seq = queue_seq();
    fn(d, seq);
    run(d, seq);
}
/* MMA2Scene::vf20: the radio opens the help screen (Help.grp's two helpers, l and r) for a hint; hint is field_0x114 */
static void radio_hit(void *ctx, Obj *o, const char *ev) {
    M2 *d = ctx; (void)o;
    if (strcmp(ev, "hit") || !scene_click_allowed()) return;
    if (d->state != ST_NEED && d->state != ST_NONE && d->state != ST_PLAY && d->state != ST_DONE && d->state != ST_WAS_DONE) return;
    Obj *l, *r, *seq = mg_help_open(d->joni, 0x347a, &l, &r);
    switch (d->state) {
    case ST_NEED: if (!d->hint) { say_to(seq, r, 0x359f); say_to(seq, r, 0x35a0); } else say_to(seq, l, 0x3563); d->hint = !d->hint; break;
    case ST_NONE: if (!d->hint) say_to(seq, l, 0x3564); else { say_to(seq, r, 0x359f); say_to(seq, r, 0x3575); say_to(seq, r, 0x3576); } d->hint = !d->hint; break;
    case ST_PLAY:
        if (d->cur) {                               /* a bug held */
            switch (d->hint) {
            case 0: say_to(seq, r, 0x357d); say_to(seq, r, d->logic == 3 ? 0x357f : 0x357e); break;
            case 1:
                if (d->logic == 1) { say_to(seq, l, 0x356f); say_to(seq, l, 0x3570); }
                else if (d->logic == 2 || d->logic == 4) { say_to(seq, l, 0x3571); say_to(seq, l, 0x3572); }
                else { say_to(seq, l, 0x356f); say_to(seq, l, 0x3573); }
                break;
            case 2: say_to(seq, r, 0x3580); break;
            case 3: say_to(seq, r, 0x359c); break;
            default: say_to(seq, l, 0x356b); say_to(seq, l, 0x356c); break;
            }
            d->hint = d->hint >= 4 ? 0 : d->hint + 1;
        } else if (d->logic == 2 || d->logic == 4) {
            if (!d->hint) { say_to(seq, l, 0x3566); say_to(seq, l, 0x3567); say_to(seq, l, 0x3568); } else say_to(seq, r, 0x3577);
            d->hint = !d->hint;
        } else {
            if (!d->hint) { say_to(seq, l, 0x3566); say_to(seq, l, d->logic == 3 ? 0x356d : 0x3567); say_to(seq, l, 0x3568); }
            else if (d->hint == 1) say_to(seq, r, d->logic == 3 ? 0x3578 : 0x3579);
            else say_to(seq, r, d->logic == 3 ? 0x357c : 0x3577);
            d->hint = d->hint >= 2 ? 0 : d->hint + 1;
        }
        break;
    case ST_DONE: say_to(seq, l, 0x359d); break;
    default: say_to(seq, l, 0x3565); break;
    }
    mg_help_close(seq);
    run(d, mg_noint(seq));
}
/* ================================================================ making the scene (uses_OldStyleSeven) */
static void on_scene(void *ctx, Obj *o, const char *ev) {
    M2 *d = ctx; (void)o;
    if (!strcmp(ev, "goToSignin")) fire(d, "gotoSignIn");
    else if (!strcmp(ev, "goToMapScene")) fire(d, "gotoMapScene");
}
static Obj *spot(int x1, int y1, int x2, int y2, int z, int cursor, void (*fn)(void *, Obj *, const char *), M2 *d) {
    char a[64]; snprintf(a, sizeof a, "%d %d %d %d %d", x1, y1, x2, y2, z);
    Obj *s = obj_new_args("RCHotSpot", a);
    if (s) { s->cursor = cursor; s->on_event = fn; s->event_ctx = d; }
    return s;
}
static Obj *character(M2 *d, int set, int z, int head, int arms, const int *anims, int n, int cursor) {
    Obj *c = mg_char(set, z);
    if (!c) return NULL;
    mg_char_layer(c, "setHead", head);
    if (arms) mg_char_layer(c, "setArms", arms);
    for (int i = 0; i < n; i++) mg_char_add_anim(c, anims[i]);
    c->cursor = cursor; c->on_event = on_char; c->event_ctx = d;
    return c;
}
static Obj *ambient(int aseq, int z) {
    char a[64]; snprintf(a, sizeof a, "%d %d %d %d 0 0", aseq, AO_COORDS, AO_COORDS, z);
    Obj *o = obj_new_args("RAmbientAnim", a);
    if (o) obj_set(o, "clickable", 0, NULL, "0");
    return o;
}
/* uses_vtable_OMLink_143: the wall as it was left */
static void restore(M2 *d) {
    int R = RBASE(d);
    for (int i = 0; i < d->cols * d->rows; i++) {
        uint8_t v = g_world.rec[R + 0xC + i];
        if (d->cell[i].dots == -1) continue;
        d->cell[i].dots = (signed char)((int8_t)v >> 4); d->cell[i].colour = (signed char)((v >> 1) & 7); d->cell[i].hidden = v & 1;
        if (d->cell[i].dots < 0 || d->cell[i].dots > 4 || d->cell[i].colour > 4) { d->cell[i].dots = (signed char)rnd(5); d->cell[i].colour = (signed char)rnd(5); }
    }
    for (int i = 0; i < d->nbug; i++) d->order[i] = g_world.rec[R + 0xFA + i] % d->nbug;
    for (int i = 0; i < d->nbug; i++) {
        Bug *b = &d->bug[i];
        int8_t x = (int8_t)g_world.rec[R + 0xD8 + 4 * i], y = (int8_t)g_world.rec[R + 0xD9 + 4 * i];
        b->dots = g_world.rec[R + 0xDA + 4 * i] % 5; b->colour = g_world.rec[R + 0xDB + 4 * i] % 5;
        mg_remap(b->spr, COLOUR_SWAP[b->colour], 3);
        bug_load(d, b, B_IDLE, 0);
        if (x == -2) b->state = BG_GONE;
        else if (x < 0 || !at(d, x, y)) b->state = BG_WAIT;
        else { b->state = BG_WALL; b->x = x; b->y = y; d->cur = b; }
        bug_rest(d, b);
    }
    d->prevx = (int8_t)g_world.rec[R + 0xF8]; d->prevy = (int8_t)g_world.rec[R + 0xF9];
    for (int i = 0; i < NFLOWERS[d->lvl]; i++)
        if (rec_i32(R + 0xEC + 4 * i)) { d->eaten[i] = 1; mg_show(d->flower[i], 0); if (d->flowers_left > 0) { del(&d->glow[d->flowers_left - 1]); d->flowers_left--; } }
    if (rec_i32(R)) { d->stairs_down = 1; stairs_rest(d); mg_show(d->text, 1); }
    d->completed = rec_i32(R + 4);
    int8_t lg = (int8_t)g_world.rec[R + 0xFF];
    if (lg >= 1 && lg <= 4) d->logic = lg;
    if (bug_count(d) > 0 && !d->stairs_down) mg_show(d->spot_block, 1);
}
static void save(M2 *d) {   /* uses_Unable_open_player_data_file_4 */
    int R = RBASE(d);
    for (int i = 0; i < d->cols * d->rows; i++) {
        Cell *c = &d->cell[i];
        g_world.rec[R + 0xC + i] = c->dots < 0 ? 0xFF : (uint8_t)(c->dots << 4 | (c->colour & 7) << 1 | (c->hidden & 1));
    }
    for (int i = 0; i < d->nbug; i++) g_world.rec[R + 0xFA + i] = (uint8_t)d->order[i];
    for (int i = 0; i < 5; i++) {
        Bug *b = &d->bug[i];
        int gone = i >= d->nbug || b->state == BG_GONE;
        g_world.rec[R + 0xD8 + 4 * i] = (uint8_t)(gone ? -2 : b->state == BG_WAIT ? -1 : b->x);
        g_world.rec[R + 0xD9 + 4 * i] = (uint8_t)(gone ? -2 : b->state == BG_WAIT ? -1 : b->y);
        g_world.rec[R + 0xDA + 4 * i] = (uint8_t)(i < d->nbug ? b->dots : 0);
        g_world.rec[R + 0xDB + 4 * i] = (uint8_t)(i < d->nbug ? b->colour : 0);
    }
    g_world.rec[R + 0xF8] = (uint8_t)d->prevx; g_world.rec[R + 0xF9] = (uint8_t)d->prevy;
    for (int i = 0; i < 3; i++) rec_set_i32(R + 0xEC + 4 * i, d->eaten[i]);
    rec_set_i32(R, d->stairs_down);
    if (d->stairs_down) rec_set_i32(R + 4, 1);
    g_world.rec[R + 0xFF] = (uint8_t)d->logic;
    rec_set_i32(R + 8, 1);
    world_write();
}

static void m2_tick(Obj *o, uint32_t now) { M2 *d = o->data; cascade_tick(d, now); tick_next(d); }

static int m2_init(Obj *o, int argc, const char **argv) {
    M2 *d = o->data;
    d->self = o; g_m2 = d;
    d->lvl = arg_int(argc, argv, 0, 1) - 1;
    if (d->lvl < 0 || d->lvl > 4) d->lvl = 0;
    d->practice = g_world.in_practice;
    d->logic = rec_i16(d->practice ? 0x34 : 0x2A);
    if (d->logic < 1) d->logic = 1;
    if (d->logic > 4) d->logic = 4;
    d->cols = GRID[d->lvl][0]; d->rows = GRID[d->lvl][1]; d->x0 = GRID[d->lvl][2]; d->y0 = GRID[d->lvl][3];
    d->cascade_row = -1; d->flash = -1; d->prevx = d->prevy = -1;
    char g[24]; snprintf(g, sizeof g, "MMA2-%dP.grp", d->lvl + 1);
    grp_open(g); grp_open("MMA2.grp");
    swaps_make();
    d->font = ttf_get("Oldsss__");
    if (!d->font) d->font = ttf_get("CaslTMS_");
    if (!d->practice) { g_world.current_scene = 0x3458; rec_set_i16(0x960 + 2 * 0x67, 1); }
    int R = RBASE(d);
    d->saved = !d->practice && rec_i32(R + 8) != 0;
    if (d->practice) d->variant = rnd(5) + 1;
    else { d->variant = rec_i16(0x1D0); if (d->variant < 1 || d->variant > 5) { d->variant = rnd(5) + 1; rec_set_i16(0x1D0, d->variant); } }
    if (d->saved) { int8_t lg = (int8_t)g_world.rec[R + 0xFF]; if (lg >= 1 && lg <= 4) d->logic = lg; }
    d->set = TSET[d->lvl][d->logic - 1];

    char a[32]; snprintf(a, sizeof a, "%d", 13406 + d->lvl);
    d->scene = obj_new_args("RScene", a);
    if (!d->scene) return -1;
    d->scene->on_event = on_scene; d->scene->event_ctx = d;
    obj_play(d->scene, "start", 0, NULL, 0);
    if (!load_set(d)) return -1;
    d->nbug = d->nb;
    d->ink = mg_colour(40, 24, 8);

    Obj *amb[2] = { ambient(0x3463, 1), ambient(0x3464, 1) };
    for (int i = 0; i < 2; i++) if (amb[i]) { obj_play(amb[i], "start", 0, NULL, 0); obj_delete(amb[i]); }
    snd_play(0x3462, 0, 256);

    /* the wall, its flowers, the stairs, the message */
    wall_shape(d);
    tiles_load(d);
    d->wall = mg_canvas(wall_draw, d, Z_WALL);
    int wr[4] = { d->x0, d->y0, d->x0 + d->cols * CW, d->y0 + d->rows * CH };
    mg_on_click(d->wall, wall_click, d, wr);
    d->flowers_left = NFLOWERS[d->lvl];
    for (int i = 0; i < d->flowers_left; i++) {
        d->flower[i] = mg_sprite(FLOWER_ART[d->lvl][i], AO_COORDS, AO_COORDS, Z_FLOWER); mg_pic(d->flower[i], 0);
        d->glow[i] = ambient(FLOWER_GLOW[i], 9);
        if (d->glow[i]) obj_play(d->glow[i], "start", 0, NULL, 0);
    }
    d->stairs_a = mg_sprite(STAIRS_A[d->lvl], AO_COORDS, AO_COORDS, Z_STAIRS); mg_pic(d->stairs_a, 0);
    d->stairs_b = mg_sprite(STAIRS_B[d->lvl], AO_COORDS, AO_COORDS, Z_STAIRS); mg_pic(d->stairs_b, 0);
    mg_on_click(d->stairs_a, stairs_click, d, NULL); mg_on_click(d->stairs_b, stairs_click, d, NULL);
    mg_cursor(d->stairs_a, 0x789); mg_cursor(d->stairs_b, 0x789);
    d->text = mg_canvas(text_draw, d, Z_TEXT); mg_show(d->text, 0);

    /* the beetles, the jar, the spit */
    for (int i = 0; i < d->nbug; i++) {
        Bug *b = &d->bug[i];
        b->spr = mg_sprite(B_IDLE + d->set * 5, 0, 0, Z_BEETLE);
        mg_on_press(b->spr, bug_press, d);
        mg_cursor(b->spr, 0x787);
        b->state = BG_GONE;
    }
    d->held_c = mg_canvas(held_draw, d, Z_HELD);
    d->jar = mg_sprite(0x34a6, JAR_X[d->nbug], AO_COORDS, Z_JAR);
    mg_remap(d->jar, JAR_SWAP[d->lvl], 2);
    ap_add_frame_sound(mg_ap(d->jar), 1, 0x346a);
    d->spit = mg_sprite(SPIT[d->nbug], AO_COORDS, AO_COORDS, Z_JAR);
    mg_remap(d->spit, JAR_SWAP[d->lvl], 2);
    for (int i = 0; i < 5 && SPIT_FS[d->nbug][i][1]; i++) ap_add_frame_sound(mg_ap(d->spit), SPIT_FS[d->nbug][i][0], SPIT_FS[d->nbug][i][1]);

    /* the Oomla */
    d->oomla = mg_char(0x3469, Z_OOMLA);
    if (d->oomla) { mg_char_layer(d->oomla, "setHead", 0x3471); d->oomla->cursor = 0x785; d->oomla->on_event = on_char; d->oomla->event_ctx = d; }
    d->eyes = mg_sprite(0x3482, AO_COORDS, AO_COORDS, Z_EYES);
    d->eyes_close = mg_sprite(0x35db, AO_COORDS, AO_COORDS, Z_EYES);
    d->follow = mg_sprite(0x35da, AO_COORDS, AO_COORDS, Z_EYES);
    eyes_set(d, 0);

    /* the three of them */
    static const int SA[] = { 0x3476, 0x34aa, 0x34a7, 0x347c, 0x347d, 0x35e1 };
    static const int JA[] = { 0x3477, 0x34ab, 0x34a8, 0x347e, 0x347f, 0x35e2, 0x347a };
    static const int LA[] = { 0x3478, 0x34ac, 0x34a9, 0x3480, 0x3479 };
    d->santiago = character(d, 0x3465, Z_CHARS, 0x346b, 0x3473, SA, 6, 0x785);
    d->joni = character(d, 0x3466, Z_CHARS, 0x346a, 0x3472, JA, 7, 0x785);
    d->lt = character(d, 0x3468, Z_CHARS, 0x35e3, 0, LA, 5, 0x786);
    d->fidgets = obj_new("FidgetManager", 0, NULL);
    const int FID[7] = { 0x347c, 0x347e, 0x3480, 0x347f, 0x347d, 0x35e1, 0x35e2 };
    Obj *FCH[7] = { d->santiago, d->joni, d->lt, d->joni, d->santiago, d->santiago, d->joni };
    for (int i = 0; d->fidgets && i < 7; i++) {
        char fa[48]; snprintf(fa, sizeof fa, "#%d 7 %d", FCH[i] ? FCH[i]->id : 0, FID[i]);
        Obj *act = obj_new_args("CharacterAction", fa);
        if (!act) continue;
        char rf[16]; snprintf(rf, sizeof rf, "#%d", act->id);
        const char *fv[2] = { rf, "10" };
        obj_play(d->fidgets, "add", 2, fv, 0);
        obj_delete(act);
    }
    if (d->fidgets) obj_play(d->fidgets, "start", 0, NULL, 0);

    /* the toolkit on Santiago, the radio on Joni */
    d->spot_kit = spot(0x30, 0x1b4, 0x61, 0x1df, Z_SPOT, 0, kit_hit, d);
    char rf[16];
    snprintf(rf, sizeof rf, "#%d", d->santiago ? d->santiago->id : 0);
    { const char *v[1] = { rf }; obj_play(d->scene, "setToolkitCharacter", 1, v, 0); }
    { const char *v[1] = { "13435" }; obj_play(d->scene, "setToolkitLightAnim", 1, v, 0); }   /* 0x347b */
    snprintf(rf, sizeof rf, "#%d", d->spot_kit ? d->spot_kit->id : 0);
    { const char *v[1] = { rf }; obj_play(d->scene, "setToolkitHotspot", 1, v, 0); }
    { const char *v[1] = { "18" }; obj_play(d->scene, "setToolkitZ", 1, v, 0); }
    scene_tool_drop_hook(tool_drop, d);
    d->spot_radio = spot(0x256, 0x182, 0x277, 0x1b6, Z_SPOT, 0, radio_hit, d);

    /* ways out */
    if (d->practice) {
        d->btn_map = mg_sprite(0x35ed, 10, 10, Z_BUTTON);
        mg_pic(d->btn_map, 0);
        mg_on_click(d->btn_map, map_click, d, NULL);
    } else {
        d->spot_fwd = spot(0, 0, 640, 0x46, 0, 0x789, fwd_hit, d);
        d->spot_back = spot(0, 0x1bd, 640, 0x1e0, 1, 0x78d, back_hit, d);
    }
    d->spot_block = spot(0xc0, 0x1bd, 0x1ee, 0x1e0, 2, 0, NULL, d);   /* over the beetles: no way back there */
    d->spot_oomla = spot(0xb5, 0, 0x1cf, 0x46, 3, 0x784, oomla_hit, d);   /* MMA2Oomla's own hot spot (DAT_00532998), over the way on */
    mg_show(d->spot_block, 0);

    if (!d->saved || d->practice) {
        wall_fill(d);
        Obj *seq = queue_seq();
        mg_seq_add(seq, mg_noint(mg_seq(mg_call(cascade_start, cascade_halt, d), NULL)));
        mg_seq_add(seq, mg_now(do_intro, d));
        run(d, seq);
    } else {
        restore(d);
        intro(d);
    }
    o->visible = 1;
    return 0;
}

static void m2_fini(Obj *o) {
    M2 *d = o->data;
    mg_help_kill();
    if (!d->practice && d->nbug && d->cascade_row < 0) save(d);
    scene_tool_drop_hook(NULL, NULL);
    if (g_m2 == d) g_m2 = NULL;
    g_eat_act = g_spit_act = NULL;
    for (int i = 0; i < 32; i++) { g_moves[i].act = NULL; g_plays[i].act = NULL; }
    for (int i = 0; i < 5; i++) del(&d->bug[i].spr);
    for (int i = 0; i < 3; i++) { del(&d->flower[i]); del(&d->glow[i]); }
    Obj **all[] = { &d->santiago, &d->joni, &d->lt, &d->oomla, &d->eyes, &d->eyes_close, &d->follow, &d->fidgets, &d->wall,
                    &d->text, &d->held_c, &d->stairs_a, &d->stairs_b, &d->jar, &d->spit, &d->spot_kit, &d->spot_radio,
                    &d->spot_fwd, &d->spot_back, &d->spot_block, &d->spot_oomla, &d->btn_map, &d->scene };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) del(all[i]);
    tiles_free();
}
static int m2_get(Obj *o, const char *p, int argc, const char **argv, char *out, int outsz) {
    M2 *d = o->data;
    if (d->scene) return obj_get(d->scene, p, argc, argv, out, outsz);
    return 0;
}
const ObjClass CLS_MMA2Scene = { "MMA2Scene", sizeof(M2), m2_init, m2_fini, NULL, m2_get, NULL, NULL, NULL, NULL, NULL, m2_tick };
