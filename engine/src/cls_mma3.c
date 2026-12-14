/* MMA3Scene <level 1..5>: the word bridge. The Zep, a stone head across the chasm, spits out word tiles (dominoes
 * with a word on each half, lying flat or standing up); they go onto the bridge's outline, or into the tray beside it
 * to wait. A word may only lie next to a word it matches (an antonym, a synonym, ... as the level's file says) or
 * next to nothing; a tile that breaks the rule falls into the chasm. When every slot is filled the bridge turns to
 * stone and the team crosses (goForward). Picking a tile up costs a charge of the level's tool (type level + 10, the
 * toolkit's third pouch), shown as the coil; with no charges left the tool is needed again.
 * Rebuilt from 3rdadv32.exe.c: the MMA3Scene constructor (from 119569), MMA3Scene::vf15 (a tool dropped), vf20 (the
 * radio), uses_vtable_Action_68 .. 81 (may a tile be picked up, snapping back, falling, the tray full, into the tray,
 * dropped nowhere, the scepter, fidgets, the intro, after the tool, out of charges, the character clicks),
 * uses_MV600_smk (a tile placed: the next spit, or the bridge done), uses_horizontal (the M3DS file), MMA3Bridge
 * (vf2: the drop rule), MMA3Tray, MMA3Zep (eyes, spitting), MMA3Tile, uses_vtable_OMLink_123 (the pacing Snagnets),
 * uses_Unable_open_player_data_file_5 / uses_RAmbientAnim_ctor_or_dtor_5 (saving / restoring).
 *
 * Saved in the player record (not in practice): i32 the intro has been heard at 0x6E6, i16 the word set variant at
 * 0x6EA, and per level at L = 0x6EC + level * 0x7A:
 *   L+0 i32 saved | L+4 i32 sealed | L+8 i32 completed | L+0xC i32 the tool has been used
 *   | L+0x10 {i16 col, row, tile}[] on the bridge, ended by -1, -1 | L+0x64 {i16 col, row, tile}[3] in the tray
 *   | L+0x76 i16 the tile waiting by the Zep (-1 none) | L+0x78 i16 charges. */
#include "mg.h"
#include "common.h"
#include "grp.h"
#include "snd.h"
#include "ttf.h"
#include "world.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void scene_tool_drop_hook(int (*fn)(void *ctx, int type, int x, int y), void *ctx);
int scene_tool_count(int type);
void scene_toolkit_close(void);
void scene_toolkit_open_now(int z, int pouch);

/* ---------------------------------------------------------------- tables (per level 0..4) */
#define COLS 8
#define CELL 54
#define TCELL 53
static const int ROWS[5] = { 7, 7, 6, 7, 7 };
static const int BX0[5] = { 139, 144, 142, 143, 142 }, BY0[5] = { 50, 43, 109, 69, 56 };
static const int START_ROW[5] = { 6, 4, 0, 1, 5 }, FINISH_ROW[5] = { 0, 0, 0, 5, 5 };
/* the bridge's slots: col, row, kind (0 top of a standing tile, 1 its bottom, 2 right of a lying tile, 3 its left) */
static const signed char SLOTS0[] = { 0,6,3, 1,6,2, 1,5,1, 1,4,0, 2,4,1, 2,3,0, 2,2,1, 2,1,0, 3,1,3, 4,1,2, 5,1,1, 5,0,0, 6,0,3, 7,0,2, 4,2,0, 4,3,1, 4,4,3, 5,4,2, 6,4,1, 6,3,0, 6,2,1, 6,1,0, -1 };
static const signed char SLOTS1[] = { 0,4,3, 1,4,2, 2,4,1, 2,3,0, 3,3,3, 4,3,2, 4,2,1, 4,1,0, 4,0,3, 5,0,2, 4,4,0, 4,5,1, 4,6,3, 5,6,2, 6,0,3, 7,0,2, 6,1,0, 6,2,1, 6,3,0, 6,4,1, 6,5,0, 6,6,1, -1 };
static const signed char SLOTS2[] = { 0,0,3, 1,0,2, 2,0,0, 2,1,1, 3,1,3, 4,1,2, 5,1,1, 5,0,0, 6,0,3, 7,0,2, 1,2,0, 1,3,1, 2,2,0, 2,3,1, 5,2,0, 5,3,1, 6,2,0, 6,3,1, 2,4,3, 3,4,2, 4,4,3, 5,4,2, 2,5,3, 3,5,2, 4,5,3, 5,5,2, -1 };
static const signed char SLOTS3[] = { 0,1,3, 1,1,2, 2,1,0, 2,2,1, 2,3,0, 2,4,1, 2,5,0, 2,6,1, 3,6,3, 4,6,2, 5,6,3, 6,6,2, 4,5,1, 4,4,0, 4,3,1, 4,2,0, 4,1,1, 4,0,0, 5,0,3, 6,0,2, 6,1,0, 6,2,1, 6,3,0, 6,4,1, 6,5,3, 7,5,2, -1 };
static const signed char SLOTS4[] = { 0,5,3, 1,5,2, 2,0,0, 2,1,1, 2,2,0, 2,3,1, 2,4,0, 2,5,1, 3,0,3, 4,0,2, 3,5,0, 3,6,1, 4,2,3, 5,2,2, 4,3,0, 4,4,1, 5,0,0, 5,1,1, 5,4,0, 5,5,1, 6,2,0, 6,3,1, 6,5,3, 7,5,2, -1 };
static const signed char *const SLOTS[5] = { SLOTS0, SLOTS1, SLOTS2, SLOTS3, SLOTS4 };
enum { K_TOP, K_BOTTOM, K_RIGHT, K_LEFT, K_BLOCKED };
/* the pacing Snagnets (PTR_DAT_004f8930 / 4f8944) */
static const short PACE[4][2][2] = { { { 14976, 15049 }, { 15050, 15051 } }, { { 14977, 15052 }, { 15053, 15054 } },
                                     { { 14978, 15055 }, { 15056, 15057 } }, { { 14979, 15058 }, { 15059, 15060 } } };
/* speeches and the crossing */
static const short INTRO_TOOL_A[5] = { 15068, 15088, 15089, 15090, 15091 };   /* DAT_005376ec */
static const short INTRO_TOOL_B[5] = { 15153, 15160, 15161, 15162, 15163 };   /* DAT_005376f6 */
static const short HINT_LVL[5] = { 15076, 15092, 15093, 15094, 0 };          /* DAT_00537700 */
static const short HINT_LOGIC[5] = { 0, 15095, 15096, 15096, 15097 };         /* DAT_00537708: level 5, by logic */
static const short DONE_A[5] = { 15200, 15201, 15144, 15145, 15146 };         /* DAT_00537712 */
static const short DONE_B[5] = { 15203, 15204, 15205, 15206, 0 };             /* DAT_0053771c */
static const short DONE_C[5] = { 15207, 15148, 15149, 15208, 0 };             /* DAT_00537726 */
static const short SANT_LOGIC[5] = { 0, 15183, 15184, 15184, 15185 };         /* DAT_0053772e */
static const short CLIMB[4] = { 15024, 15040, 15042, 15044 }, CLIMB_SND[4] = { 14991, 14993, 14995, 14997 };
/* the radio's hints while building (MMA3Scene::vf20), by level (level 5 by logic: 1, 2..3, 4) */
typedef struct { short w[5]; } Hint;
/* which hints the left helper (0x28a2) gives, a bit per hint; the right one (0x28a1) gives the rest */
static const unsigned char RADIO_LEFT[7] = { 0x70, 0x70, 0x70, 0x70, 0xE4, 0xE4, 0xCC };
static const Hint RADIO[7][8] = {
    { {{0x3b9a,0x3b9b}}, {{0x3b59,0x3aed}}, {{0x3ba3,0x3ba4}}, {{0x3ba5,0x3ba6}}, {{0x3b9c,0x3b9d}}, {{0x3afa}}, {{0x3afb}}, {{0x3afc,0x3b72,0x3b73,0x3b74}} },
    { {{0x3b9a,0x3b9b}}, {{0x3b75,0x3b76}}, {{0x3ba3,0x3ba4}}, {{0x3ba5,0x3ba6}}, {{0x3b9c,0x3b9d}}, {{0x3afa}}, {{0x3afb}}, {{0x3afc,0x3b77,0x3b73,0x3b78}} },
    { {{0x3b9a,0x3b9b}}, {{0x3b79,0x3b7a}}, {{0x3ba3,0x3ba4}}, {{0x3ba5,0x3ba6}}, {{0x3b9c,0x3b9d}}, {{0x3afa}}, {{0x3afb}}, {{0x3afc,0x3b7b,0x3b73,0x3b78}} },
    { {{0x3b9a,0x3b9b}}, {{0x3b7e,0x3b7f}}, {{0x3ba3,0x3ba4}}, {{0x3ba5,0x3ba6}}, {{0x3b9c,0x3b9d}}, {{0x3afa}}, {{0x3afb}}, {{0x3afc,0x3b80,0x3b81,0x3b82}} },
    { {{0x3b9a,0x3b9b}}, {{0x3b83,0x3b84}}, {{0x3b85,0x3b86,0x3b87}}, {{0x3ba3,0x3ba4}}, {{0x3ba5,0x3ba6}}, {{0x3b9c,0x3b9d}}, {{0x3afa}}, {{0x3afb}} },
    { {{0x3b9a,0x3b9b}}, {{0x3b88,0x3b89}}, {{0x3b85,0x3b8a,0x3b8b}}, {{0x3ba3,0x3ba4}}, {{0x3ba5,0x3ba6}}, {{0x3b9c,0x3b9d}}, {{0x3afa}}, {{0x3afb}} },
    { {{0x3b9a,0x3b9b}}, {{0x3b8c,0x3b8d}}, {{0x3b8e,0x3b8f,0x3b90,0x3b9e,0x3b9f}}, {{0x3b9c,0x3b9d}}, {{0x3ba3,0x3ba4}}, {{0x3ba5,0x3ba6}}, {{0x3afa}}, {{0x3afb}} },
};
/* art */
enum { A_BLANK_H = 14963, A_BLANK_V = 14964, A_START = 15063, A_ZEP = 14957, A_MOUTH = 14958, A_EYES_OPENING = 14959,
       A_EYES_CLOSING = 14960, A_SPIT_H = 14961, A_SPIT_V = 14962, A_OUTLINE = 14952, A_SEAL = 15018, A_COIL = 15034,
       A_SCEPTER = 14980 };
enum { Z_OUTLINE = 2, Z_PACE = 5, Z_CHARS = 6, Z_EYES = 7, Z_COIL = 7, Z_SCEPTER = 7, Z_TILES = 8, Z_SPOT = 8,
       Z_SPIT = 9, Z_FALL = 9, Z_BUTTON = 9, Z_KIT = 10, Z_HELD = 0x1c, Z_LAPTRAP = 0x15 };
enum { ST_NEED = 1, ST_PLAY = 2, ST_DONE = 4 };
enum { W_POOL, W_SPIT, W_TRAY, W_BRIDGE, W_GONE };
#define MAXT 16
#define CHARGES 14

typedef struct { char w[2][32]; int vert, idx, where, c, r, x, y; } Tile;
typedef struct { int kind; Tile *t; } BCell;

typedef struct M3 {
    Obj *self;
    int lvl, practice, logic, variant, saved;
    Obj *scene;
    Obj *santiago, *joni, *lt, *extra, *zep, *eyes_a, *eyes_b, *fidgets;
    Obj *outline, *seal, *glow, *coil, *scepter, *tiles_c, *held_c, *spit_anim, *fall;
    Obj *pace[2]; uint32_t pace_due[2]; int pacing;
    Obj *spot_kit, *spot_radio, *spot_fwd, *spot_back, *btn_map;
    int hum;
    /* the M3DS file */
    Tile tile[MAXT]; int nt;
    char match[16][12][24]; int nmatch[16], nlines;
    struct { char w[24]; int wave; } say[64]; int nsay;
    /* the bridge, the tray, the spot by the Zep */
    BCell cell[COLS][7]; int rows, x0, y0, total, placed, sealed;
    Tile *tray[2][5];
    Tile *spit;
    /* play */
    Tile *held; int hold_dx, hold_dy, from_where, from_c, from_r, from_x, from_y;
    int scepter_held, sc_dx, sc_dy, sc_x, sc_y;
    int charges, tool_used, completed, state, eyes_open;
    int f_after, f_spit, f_explain, f_zep;   /* +0xf2, +0xe6, +0xea, +0xee: what to say after the tool */
    int t_sant, t_joni, t_zep, t_x, t_take, radio_i, fail_i, tray_said;
    Obj *watcher; int watch_anim, watch_hx, watch_hy;   /* +0xde: who watches the carried tile */
    Obj *eye_act, *spit_act, *fall_act, *seal_act;
    void (*next)(struct M3 *d);
    Font *font; uint8_t ink;
} M3;

#define LBASE(d) (0x6EC + (d)->lvl * 0x7A)
static M3 *g_m3;
static int g_session_seen, g_spits;   /* DAT_005377a0, DAT_005377a4 */

void char_hold_pic(Obj *o, int id, int pic);
int char_rect(Obj *o, int r[4]);
static int rnd(int n) { return n > 0 ? rand() % n : 0; }
static void del(Obj **o) { if (*o) { obj_delete(*o); *o = NULL; } }
static void fire(M3 *d, const char *ev) { obj_fire(d->self, ev); }
static int has_tool(M3 *d) { return d->practice || scene_tool_count(d->lvl + 10) > 0; }

/* ================================================================ the M3DS file <level * 100 + logic * 10 + variant>
 * line by line (uses_horizontal): "//" comments; "Start <w1> <w2>", "Finish <w1> <w2>"; after "Horizontal" or
 * "Vertical" a tile per line; after "Matches" a set of words that match each other per line; after "Speech" (or
 * "Speeches") "<word> <wave>". "-" is a blank half. */
static int line_tokens(const char **p, const char *end, char tok[][32], int max) {
    for (;;) {
        if (*p >= end) return -1;
        const char *s = *p, *e = s;
        while (e < end && *e != '\n' && *e != '\r') e++;
        *p = e;
        while (*p < end && (**p == '\n' || **p == '\r')) (*p)++;
        int n = 0;
        while (s < e && n < max) {
            while (s < e && (unsigned char)*s <= ' ') s++;
            if (s + 1 < e && s[0] == '/' && s[1] == '/') break;
            int k = 0;
            while (s < e && (unsigned char)*s > ' ') { if (k < 31) tok[n][k++] = *s; s++; }
            if (k) { tok[n][k] = 0; n++; }
        }
        if (n) return n;
    }
}
static void lower(char *s) { for (; *s; s++) *s = (char)tolower((unsigned char)*s); }
static void set_word(char *dst, const char *src) {   /* at most 23 characters; a leading "-" dropped */
    if (src[0] == '-') src++;
    size_t n = strlen(src); if (n > 23) n = 23;
    memcpy(dst, src, n); dst[n] = 0;
}
static Tile *add_tile(M3 *d, const char *a, const char *b, int vert, int idx) {
    if (d->nt >= MAXT) return NULL;
    Tile *t = &d->tile[d->nt++];
    memset(t, 0, sizeof *t);
    set_word(t->w[0], a); set_word(t->w[1], b);
    t->vert = vert; t->idx = idx; t->where = W_POOL;
    return t;
}
static int load_set(M3 *d) {
    int id = (d->lvl + 1) * 100 + d->logic * 10 + d->variant;
    const Res *r = grp_find(FOURCC('M', '3', 'D', 'S'), (uint32_t)id);
    if (!r) { log_msg("MMA3: word file M3DS %d not found", id); return 0; }
    const char *p = (const char *)r->data, *end = p + r->size;
    char tok[16][32];
    int sec = 0, n, next = 0;
    while ((n = line_tokens(&p, end, tok, 16)) > 0) {
        char key[32]; snprintf(key, sizeof key, "%s", tok[0]); lower(key);
        if (!strcmp(key, "horizontal")) sec = 1;
        else if (!strcmp(key, "vertical")) sec = 2;
        else if (!strcmp(key, "matches")) sec = 3;
        else if (!strcmp(key, "speech") || !strcmp(key, "speeches")) sec = 4;
        else if (!strcmp(key, "start") && n >= 3) add_tile(d, tok[1], tok[2], 0, -1);
        else if (!strcmp(key, "finish") && n >= 3) add_tile(d, tok[1], tok[2], 0, -2);
        else if ((sec == 1 || sec == 2) && n >= 2) add_tile(d, tok[0], tok[1], sec == 2, next++);
        else if (sec == 3 && d->nlines < 16) {
            int k = 0;
            for (int i = 0; i < n && k < 12; i++) { set_word(d->match[d->nlines][k], tok[i]); lower(d->match[d->nlines][k]); k++; }
            d->nmatch[d->nlines++] = k;
        } else if (sec == 4 && n >= 2 && d->nsay < 64) {
            set_word(d->say[d->nsay].w, tok[0]); lower(d->say[d->nsay].w);
            d->say[d->nsay].wave = atoi(tok[1]); d->nsay++;
        }
    }
    log_msg("MMA3: level %d, word file %d (%d tiles, %d match sets, %d words spoken)", d->lvl + 1, id, d->nt, d->nlines, d->nsay);
    return d->nt > 2;
}
static int in_line(M3 *d, int l, const char *w) {
    char lw[32]; snprintf(lw, sizeof lw, "%s", w); lower(lw);
    for (int i = 0; i < d->nmatch[l]; i++) if (!strcmp(d->match[l][i], lw)) return 1;
    return 0;
}
static int matches(M3 *d, const char *a, const char *b) {   /* part_of_MMA3Bridge_vf2_2: a line names them both */
    for (int l = 0; l < d->nlines; l++) if (in_line(d, l, a) && in_line(d, l, b)) return 1;
    return 0;
}
static int word_wave(M3 *d, const char *w) {
    char lw[32]; snprintf(lw, sizeof lw, "%s", w); lower(lw);
    for (int i = 0; i < d->nsay; i++) if (!strcmp(d->say[i].w, lw)) return d->say[i].wave;
    return 0;
}
static Tile *tile_by_idx(M3 *d, int idx) { for (int i = 0; i < d->nt; i++) if (d->tile[i].idx == idx) return &d->tile[i]; return NULL; }

/* ================================================================ drawing the tiles (MMA3Tile) */
static AnimRes g_blank[2], g_start; static int g_art_ok;
static void art_load(M3 *d) {
    anim_res_load(&g_blank[0], A_BLANK_H); anim_res_load(&g_blank[1], A_BLANK_V);
    anim_res_load(&g_start, (uint32_t)(A_START + d->lvl));
    g_art_ok = 1;
}
static void art_free(void) {
    if (!g_art_ok) return;
    for (int i = 0; i < 2; i++) if (g_blank[i].ok) anim_res_free(&g_blank[i]);
    if (g_start.ok) anim_res_free(&g_start);
    g_art_ok = 0;
}
static int first_step(AnimRes *r) {
    if (!r->ok || !r->a.nseqs) return -1;
    AseqSeq *q = &r->a.seqs[0];
    for (int i = 0; i < q->nsteps; i++) if (q->steps[i].cel >= 0) return i;
    return -1;
}
static int tile_w(const Tile *t) { return t->vert ? 51 : 105; }
static int tile_h(const Tile *t) { return t->vert ? 105 : 51; }
#define PX 15
static void draw_word(M3 *d, uint8_t *fb, const Clip *clip, const char *w, int cx, int base) {
    if (!d->font || !w[0]) return;
    ttf_draw(d->font, PX, fb, SCREEN_W, clip, cx - ttf_text_width(d->font, PX, w, -1) / 2, base, w, -1, d->ink);
}
static void draw_tile(M3 *d, Tile *t, int x, int y, uint8_t *fb, const Clip *clip) {
    AnimRes *r = t->idx < 0 && g_start.ok ? &g_start : &g_blank[t->vert];
    int st = first_step(r);
    if (st >= 0) anim_res_draw_step(r, fb, clip, 0, st, x, y);
    int w = tile_w(t), h = tile_h(t), asc = d->font ? ttf_ascent(d->font, PX) : 12;
    if (!t->vert) {
        int base = y + (h + asc) / 2 - 2;
        draw_word(d, fb, clip, t->w[0], x + w / 4 + 1, base);
        draw_word(d, fb, clip, t->w[1], x + 3 * w / 4, base);
    } else {
        int base = y + h / 4 + asc / 2 - 1;
        draw_word(d, fb, clip, t->w[0], x + w / 2, base);
        draw_word(d, fb, clip, t->w[1], x + w / 2, base + h / 2);
    }
}
static void tiles_draw(void *ctx, Obj *o, uint8_t *fb, const Clip *clip) {
    M3 *d = ctx; (void)o;
    for (int i = 0; i < d->nt; i++) {
        Tile *t = &d->tile[i];
        if (t == d->held || t->where == W_POOL || t->where == W_GONE) continue;
        if (t->where == W_BRIDGE && d->sealed) continue;
        draw_tile(d, t, t->x, t->y, fb, clip);
    }
}
static void held_draw(void *ctx, Obj *o, uint8_t *fb, const Clip *clip) {
    M3 *d = ctx; (void)o;
    if (d->held) draw_tile(d, d->held, obj_mouse_x() - d->hold_dx, obj_mouse_y() - d->hold_dy, fb, clip);
}
static Tile *tile_at(M3 *d, int x, int y) {
    for (int i = d->nt - 1; i >= 0; i--) {
        Tile *t = &d->tile[i];
        if (t->where != W_SPIT && t->where != W_TRAY) continue;
        if (x >= t->x && y >= t->y && x < t->x + tile_w(t) && y < t->y + tile_h(t)) return t;
    }
    return NULL;
}
static int tiles_hit(void *ctx, int x, int y) { M3 *d = ctx; return d->held != NULL || tile_at(d, x, y) != NULL; }

/* ================================================================ the containers */
static void put_spit(M3 *d, Tile *t) {
    d->spit = t; t->where = W_SPIT;
    t->x = t->vert ? 39 : 12; t->y = t->vert ? 95 : 122;   /* DAT_00525f70 / 74 */
}
/* MMA3Tray: 2 x 5 cells from (14, 207); the lower right two are where the team sits */
static int tray_free(M3 *d, int c, int r) { return c >= 0 && c < 2 && r >= 0 && r < 5 && !d->tray[c][r] && !(c == 1 && r >= 3); }
static void tray_set(M3 *d, Tile *t, int c, int r) {
    d->tray[c][r] = t;
    if (t->vert) d->tray[c][r + 1] = t; else d->tray[c + 1][r] = t;
    t->where = W_TRAY; t->c = c; t->r = r; t->x = 14 + c * TCELL; t->y = 207 + r * TCELL;
}
static void tray_remove(M3 *d, Tile *t) {
    for (int c = 0; c < 2; c++) for (int r = 0; r < 5; r++) if (d->tray[c][r] == t) d->tray[c][r] = NULL;
}
static int tray_count(M3 *d) { int n = 0; for (int i = 0; i < d->nt; i++) n += d->tile[i].where == W_TRAY && &d->tile[i] != d->held; return n; }
static int tray_try(M3 *d, Tile *t) {
    if (!t->vert) {
        for (int r = 0; r < 3; r++) if (tray_free(d, 0, r) && tray_free(d, 1, r)) { tray_set(d, t, 0, r); return 1; }
        return 0;
    }
    if (tray_free(d, 0, 3) && tray_free(d, 0, 4)) { tray_set(d, t, 0, 3); return 1; }
    for (int c = 0; c < 2; c++) if (tray_free(d, c, 1) && tray_free(d, c, 2)) { tray_set(d, t, c, 1); return 1; }
    return 0;
}
static int tray_add(M3 *d, Tile *t) {   /* MMA3Tray::vf2: in a free place, or after moving the others up */
    if (tray_try(d, t)) return 1;
    Tile *in[3]; int n = 0;
    for (int i = 0; i < d->nt; i++) if (d->tile[i].where == W_TRAY && &d->tile[i] != t && n < 3) in[n++] = &d->tile[i];
    memset(d->tray, 0, sizeof d->tray);
    for (int pass = 1; pass >= 0; pass--) for (int i = 0; i < n; i++) if (in[i]->vert == pass) tray_try(d, in[i]);
    return tray_try(d, t);
}
/* MMA3Bridge */
static BCell *bc(M3 *d, int c, int r) { return c >= 0 && c < COLS && r >= 0 && r < d->rows ? &d->cell[c][r] : NULL; }
static void bridge_shape(M3 *d) {
    for (int c = 0; c < COLS; c++) for (int r = 0; r < 7; r++) { d->cell[c][r].kind = K_BLOCKED; d->cell[c][r].t = NULL; }
    int n = 0;
    for (const signed char *s = SLOTS[d->lvl]; s[0] >= 0; s += 3, n++) { BCell *b = bc(d, s[0], s[1]); if (b) b->kind = s[2]; }
    d->total = n / 2; d->placed = 0;
}
static void bridge_set(M3 *d, Tile *t, int c, int r) {   /* c, r: the top or left cell */
    d->cell[c][r].t = t;
    if (t->vert) d->cell[c][r + 1].t = t; else d->cell[c + 1][r].t = t;
    t->where = W_BRIDGE; t->c = c; t->r = r; t->x = d->x0 + c * CELL; t->y = d->y0 + r * CELL;
    d->placed++;
}
static const char *nb_word(M3 *d, int c, int r, Tile **who) {   /* part_of_MMA3Bridge_vf2 */
    BCell *b = bc(d, c, r);
    *who = NULL;
    if (!b || !b->t) return "";
    *who = b->t;
    switch (b->kind) {
    case K_TOP: case K_LEFT: return b->t->w[0];
    case K_BOTTOM: case K_RIGHT: return b->t->w[1];
    default: return "";
    }
}
static int word_ok(M3 *d, Tile *t, const char *w, const int nb[3][2]) {
    if (!w[0]) return 1;
    for (int i = 0; i < 3; i++) {
        Tile *who; const char *o = nb_word(d, nb[i][0], nb[i][1], &who);
        if (o[0] && !matches(d, w, o) && who != t) return 0;
    }
    return 1;
}
enum { DROP_NO, DROP_WRONG, DROP_OK };
static int bridge_check(M3 *d, Tile *t, int cx, int cy, int *oc, int *orr) {   /* MMA3Bridge::vf2 */
    int c = (cx - d->x0) / CELL, r = (cy - d->y0) / CELL;
    BCell *b = bc(d, c, r);
    if (!b || b->kind == K_BLOCKED || b->t) return DROP_NO;
    int v = b->kind == K_TOP || b->kind == K_BOTTOM;
    if (v != t->vert) return DROP_NO;
    if (b->kind == K_BOTTOM) r--;
    if (b->kind == K_RIGHT) c--;
    BCell *o = t->vert ? bc(d, c, r + 1) : bc(d, c + 1, r);
    if (!o || o->t || !bc(d, c, r) || d->cell[c][r].t) return DROP_NO;
    *oc = c; *orr = r;
    if (t->vert) {
        const int n1[3][2] = { { c - 1, r }, { c, r - 1 }, { c + 1, r } }, n2[3][2] = { { c - 1, r + 1 }, { c, r + 2 }, { c + 1, r + 1 } };
        return word_ok(d, t, t->w[0], n1) && word_ok(d, t, t->w[1], n2) ? DROP_OK : DROP_WRONG;
    }
    const int n1[3][2] = { { c - 1, r }, { c, r - 1 }, { c, r + 1 } }, n2[3][2] = { { c + 2, r }, { c + 1, r - 1 }, { c + 1, r + 1 } };
    return word_ok(d, t, t->w[0], n1) && word_ok(d, t, t->w[1], n2) ? DROP_OK : DROP_WRONG;
}
static void place_ends(M3 *d) {   /* the start and finish tiles, lying at the two ends */
    Tile *s = tile_by_idx(d, -1), *f = tile_by_idx(d, -2);
    if (s && !s->where) bridge_set(d, s, 0, START_ROW[d->lvl]);
    if (f && !f->where) bridge_set(d, f, COLS - 2, FINISH_ROW[d->lvl]);
}
static void coil_show(M3 *d) {   /* helper_vtable_OMLink_MMA3Scene_vf15: the charges left */
    if (d->charges <= 0) { mg_show(d->coil, 0); return; }
    mg_pic(d->coil, CHARGES - d->charges);
}

/* ================================================================ the scene's queue */
static void say_to(Obj *seq, Obj *who, int wave) { if (wave > 0) mg_seq_add(seq, mg_speech(who, wave)); }
static Obj *queue_seq(void) { return mg_seq(NULL); }
static void run(M3 *d, Obj *a) {
    if (!a) return;
    char r[16]; snprintf(r, sizeof r, "#%d", a->id);
    const char *argv[1] = { r };
    obj_play(d->scene, "addToQueueBack", 1, argv, 0);
    obj_delete(a);
    obj_play(d->scene, "startQueue", 0, NULL, 0);
}
#define THEN(name, fn) static void name(void *c) { ((M3 *)c)->next = fn; }
static void tick_next(M3 *d) { void (*f)(M3 *) = d->next; if (f) { d->next = NULL; f(d); } }
static void slot_done(void *ctx) { Obj **slot = ctx; Obj *a = *slot; *slot = NULL; mg_finish(a); }

/* ---- the Zep's eyes (MMA3OpenEyesAction) */
static void eyes_set(M3 *d, int open) {
    d->eyes_open = open;
    if (open) { mg_show(d->eyes_a, 0); mg_pic(d->eyes_b, 0); }
    else { mg_show(d->eyes_b, 0); mg_pic(d->eyes_a, 0); }
}
static void eo_done(void *ctx) { M3 *d = g_m3; (void)ctx; if (!d) return; eyes_set(d, 1); Obj *a = d->eye_act; d->eye_act = NULL; mg_finish(a); }
static void eo_s(void *c, Obj *a) {
    M3 *d = c;
    if (d->eyes_open || !mg_ap(d->eyes_a)) { eyes_set(d, 1); mg_finish(a); return; }
    d->eye_act = a; snd_play(0x3a7a, 0, 256);
    mg_show(d->eyes_b, 0);
    mg_play(d->eyes_a, eo_done, NULL);
}
static void eo_h(void *c) { M3 *d = c; d->eye_act = NULL; eyes_set(d, 1); }
static Obj *eyes_open(M3 *d) { return mg_call(eo_s, eo_h, d); }
static void zep_says(M3 *d, Obj *seq, int w1, int w2) { say_to(seq, d->zep, w1); say_to(seq, d->zep, w2); }

/* ---- MMA3SpitTileAction: the Zep spits out a tile no one has, if nothing waits by him */
static Tile *g_spitting;
static void spit_end(M3 *d) {
    if (g_spitting && !d->spit) { put_spit(d, g_spitting); log_msg("MMA3: the Zep spits out \"%s/%s\" (%s)", g_spitting->w[0], g_spitting->w[1], g_spitting->vert ? "standing" : "lying"); }
    g_spitting = NULL; mg_show(d->spit_anim, 0);
    if (d->zep) mg_char_layer(d->zep, "setHead", A_MOUTH);   /* the mouth back (it was hidden for the spit) */
}
static void spit_done(void *ctx) { M3 *d = g_m3; (void)ctx; if (d) spit_end(d); Obj *a = d ? d->spit_act : NULL; if (d) d->spit_act = NULL; mg_finish(a); }
static void spit_s(void *c, Obj *a) {
    M3 *d = c;
    if (d->spit || d->sealed) { mg_finish(a); return; }
    Tile *pool[MAXT]; int n = 0;
    for (int i = 0; i < d->nt; i++) if (d->tile[i].where == W_POOL && d->tile[i].idx >= 0) pool[n++] = &d->tile[i];
    if (!n) { mg_finish(a); return; }
    g_spitting = pool[rnd(n)];
    AnimPlayer *p = mg_ap(d->spit_anim);
    if (!p) { spit_end(d); mg_finish(a); return; }
    p->done = NULL; ap_free(p);
    ap_load(p, g_spitting->vert ? A_SPIT_V : A_SPIT_H, AO_COORDS, AO_COORDS);
    ap_add_frame_sound(p, 1, g_spitting->vert ? 0x3a96 : 0x3a7c);
    d->spit_act = a;
    if (d->zep) mg_char_layer(d->zep, "setHead", 0);         /* uses_vtable_OMLink_85: the mouth hides while the spit plays */
    mg_play(d->spit_anim, spit_done, NULL);
}
static void spit_h(void *c) { M3 *d = c; d->spit_act = NULL; spit_end(d); }
static Obj *spit_tile(M3 *d) { return mg_call(spit_s, spit_h, d); }

static void do_open_kit(void *c) { (void)c; scene_toolkit_open_now(Z_KIT, 2); }   /* the third pouch: types 10..14 */
static void do_close_kit(void *c) { (void)c; scene_toolkit_close(); }

/* ---- uses_vtable_Action_77: no charges left */
static void need_tool(M3 *d, Obj *seq) {
    say_to(seq, d->santiago, 0x3b5e); say_to(seq, d->santiago, 0x3b5f);
    mg_seq_add(seq, mg_now(do_open_kit, d));
    if (!has_tool(d)) {
        say_to(seq, d->joni, 0x3b12); say_to(seq, d->joni, 0x3b13); say_to(seq, d->joni, 0x3b14);
        mg_seq_add(seq, mg_now(do_close_kit, d));
        say_to(seq, d->zep, 0x3b08);
    } else { say_to(seq, d->joni, 0x3b10); say_to(seq, d->joni, 0x3b11); }
    d->state = ST_NEED;
}
static void after_drop(M3 *d, Obj *seq) { if (d->charges < 1 && !d->sealed && d->state == ST_PLAY) need_tool(d, seq); }

/* ---- the tile goes back where it was (MMA3SnapBackAction) */
static void snap_back(M3 *d, Tile *t) {
    snd_play(0x3a85, 0, 256);
    if (d->from_where == W_TRAY && tray_free(d, d->from_c, d->from_r)) tray_set(d, t, d->from_c, d->from_r);
    else if (d->from_where == W_TRAY) { if (!tray_add(d, t)) put_spit(d, t); }
    else if (!d->spit || d->spit == t) put_spit(d, t);
    else if (!tray_add(d, t)) t->where = W_POOL;
}

/* ---- MMA3TileDropAction: a tile that breaks the rule falls into the chasm */
static int g_fall_x, g_fall_y, g_fall_id;
static void fall_s(void *c, Obj *a) {
    M3 *d = c;
    AnimPlayer *p = mg_ap(d->fall);
    if (!p) { mg_finish(a); return; }
    p->done = NULL; ap_free(p);
    if (ap_load(p, (uint32_t)g_fall_id, g_fall_x, g_fall_y) != 0) { mg_finish(a); return; }
    p->x = g_fall_x; p->y = g_fall_y;
    ap_add_frame_sound(p, 1, 0x3a7d);
    d->fall_act = a;
    mg_play(d->fall, slot_done, &d->fall_act);
}
static void fall_end(void *c) { M3 *d = c; mg_show(d->fall, 0); }
static void fall_h(void *c) { M3 *d = c; d->fall_act = NULL; fall_end(d); }
static Obj *tile_fall(M3 *d, Tile *t, int x, int y) {
    int h = tile_h(t);
    g_fall_id = x < 320 ? 0x3a79 : y + h < 0x1a5 ? 0x3a75 : 0x3a77;   /* odd: standing, even: lying */
    if (!t->vert) g_fall_id++;
    g_fall_x = x; g_fall_y = y;
    t->where = W_POOL;
    return mg_seq(mg_call(fall_s, fall_h, d), mg_now(fall_end, d), NULL);
}

static void bridge_done(M3 *d);
static void after_tool(M3 *d);
THEN(then_after_tool, after_tool)

/* uses_MV600_smk: a tile placed on the bridge */
static void placed(M3 *d) {
    Obj *seq = queue_seq();
    mg_seq_add(seq, mg_sound(0x3a87));
    if (d->placed >= d->total) { obj_delete(seq); bridge_done(d); return; }
    if (g_spits == 0) { zep_says(d, seq, 0x3b09, 0); mg_seq_add(seq, spit_tile(d)); zep_says(d, seq, 0x3b95, 0x3b96); g_spits++; }
    else if (g_spits == 1) { zep_says(d, seq, 0x3b0a, 0); mg_seq_add(seq, spit_tile(d)); zep_says(d, seq, 0x3b97, 0x3b98); g_spits++; }
    else if (g_spits == 2) { mg_seq_add(seq, spit_tile(d)); say_to(seq, d->joni, 0x3b99); g_spits++; }
    else mg_seq_add(seq, spit_tile(d));
    after_drop(d, seq);
    run(d, seq);
}

/* the tile let go: on the bridge, into the tray, or nowhere */
static void drop_tile(M3 *d, Tile *t, int x, int y) {
    int cx = x + tile_w(t) / 2, cy = y + tile_h(t) / 2;
    Obj *seq = queue_seq();
    if (cx >= d->x0 && cy >= d->y0 && cx < d->x0 + COLS * CELL && cy < d->y0 + d->rows * CELL && !d->sealed) {
        int c = 0, r = 0, k = bridge_check(d, t, cx, cy, &c, &r);
        if (k == DROP_NO) { snap_back(d, t); zep_says(d, seq, 0x3b6a, 0); after_drop(d, seq); run(d, seq); return; }   /* Action_69 */
        if (k == DROP_OK) { obj_delete(seq); bridge_set(d, t, c, r); log_msg("MMA3: \"%s/%s\" onto the bridge at %d,%d (%d of %d)", t->w[0], t->w[1], c, r, d->placed, d->total); placed(d); return; }
        /* uses_vtable_Action_70: it falls */
        log_msg("MMA3: \"%s/%s\" does not fit at %d,%d", t->w[0], t->w[1], c, r);
        mg_seq_add(seq, mg_noint(tile_fall(d, t, x, y)));
        mg_seq_add(seq, spit_tile(d));
        zep_says(d, seq, 0x3aec, d->lvl == 4 ? HINT_LOGIC[d->logic] : HINT_LVL[d->lvl]);
        d->fail_i = (d->fail_i + 1) & 3;
        if (d->fail_i == 1) zep_says(d, seq, 0x3ae8, 0x3ae9);
        else if (d->fail_i == 3) zep_says(d, seq, 0x3aea, 0x3aeb);
        after_drop(d, seq);
        run(d, seq);
        return;
    }
    if (cx >= 14 && cy >= 207 && cx < 120 && cy < 472) {
        if (d->from_where != W_TRAY && tray_count(d) >= 3) {   /* Action_71: the tray is full */
            snap_back(d, t); zep_says(d, seq, 0x3b0d, 0); after_drop(d, seq); run(d, seq); return;
        }
        if (tray_add(d, t)) {   /* Action_72 */
            mg_seq_add(seq, mg_sound(0x3a88));
            mg_seq_add(seq, spit_tile(d));
            after_drop(d, seq);
            run(d, seq);
            return;
        }
    }
    snap_back(d, t);   /* uses_vtable_OMLink_89 */
    after_drop(d, seq);
    run(d, seq);
}

/* ---- picking a tile up (MMA3Tile vf43, uses_vtable_Action_68, uses_vtable_OMLink_144) and carrying it */
static void watch_start(M3 *d, int x, int y);
static void tile_press(void *ctx, Obj *o, int x, int y) {
    M3 *d = ctx; (void)o;
    if (d->held || d->scepter_held) return;
    Tile *t = tile_at(d, x, y);
    if (!t || t->idx < 0 || !scene_click_allowed()) return;
    if (d->state != ST_PLAY || d->charges < 1) {
        Obj *seq = queue_seq();
        if (!d->t_take) { say_to(seq, d->joni, 0x3b22); say_to(seq, d->joni, 0x3b23); }
        else { say_to(seq, d->santiago, 0x3b48); say_to(seq, d->santiago, 0x3b49); }
        d->t_take = !d->t_take;
        run(d, seq);
        return;
    }
    d->charges--; coil_show(d);
    snd_play(0x3a7e, 0, 256);
    snd_play(0x3a86, 0, 256);
    d->from_where = t->where; d->from_c = t->c; d->from_r = t->r; d->from_x = t->x; d->from_y = t->y;
    if (t->where == W_TRAY) tray_remove(d, t);
    if (d->spit == t) d->spit = NULL;
    d->hold_dx = x - t->x; d->hold_dy = y - t->y;
    d->held = t;
    watch_start(d, x, y);
}
/* uses_rtl_matherr_2: the watcher's head turns toward the carried tile: the angle from a point on his head to the
 * tile's centre, to the nearest of 0, 15 .. 90 degrees (DAT_00537792), shown as picture 2 + that index */
static void watch_turn(M3 *d, int x, int y) {
    Tile *t = d->held;
    if (!t || !d->watcher) return;
    double a = atan2((double)(d->watch_hy - (y - d->hold_dy + tile_h(t) / 2)), (double)((x - d->hold_dx + tile_w(t) / 2) - d->watch_hx)) * 57.29577951308232;
    int best = 360, k = 0;
    for (int i = 0; i < 7; i++) { int e = abs((int)a - 15 * i); if (e < best) { best = e; k = i; } }
    char_hold_pic(d->watcher, d->watch_anim, k + 2);
}
/* uses_vtable_OMLink_144: Santiago or Joni (by chance) watches it */
static void watch_start(M3 *d, int x, int y) {
    int joni = !(rand() & 1);
    d->watcher = joni ? d->joni : d->santiago;
    d->watch_anim = joni ? 0x3ac6 : 0x3ac5;
    char_hold_pic(d->watcher, d->watch_anim, 2);
    int r[4] = { 0 };
    if (!char_rect(d->watcher, r)) { char_hold_pic(d->watcher, 0, 0); d->watcher = NULL; return; }
    d->watch_hx = r[0] + (joni ? 0x17 : 0x16); d->watch_hy = r[1] + (joni ? 0x15 : 0);
    watch_turn(d, x, y);
}
static void watch_end(M3 *d) { if (d->watcher) char_hold_pic(d->watcher, 0, 0); d->watcher = NULL; }   /* call_vtable_OMLink_11 */
static void tile_drag(void *ctx, Obj *o, int x, int y) { M3 *d = ctx; (void)o; watch_turn(d, x, y); }   /* MMA3Tile vf45 */
static void tile_release(void *ctx, Obj *o, int x, int y) {
    M3 *d = ctx; (void)o;
    Tile *t = d->held;
    if (!t) return;
    watch_end(d);
    d->held = NULL;
    drop_tile(d, t, x - d->hold_dx, y - d->hold_dy);
}

/* ---- the scepter: dropped on a word, the Zep reads it out (uses_vtable_Action_73) */
static int SC_X, SC_Y;
static void scepter_home(M3 *d) { mg_place(d->scepter, SC_X, SC_Y); obj_set_z(d->scepter, Z_SCEPTER); d->scepter_held = 0; }
static void scepter_press(void *ctx, Obj *o, int x, int y) {
    M3 *d = ctx; (void)o;
    if (d->held || !scene_click_allowed()) return;
    AnimPlayer *p = mg_ap(d->scepter);
    if (!p) return;
    d->scepter_held = 1; d->sc_dx = x - p->x; d->sc_dy = y - p->y;
    obj_set_z(d->scepter, Z_HELD);
}
static void scepter_drag(void *ctx, Obj *o, int x, int y) { M3 *d = ctx; (void)o; if (d->scepter_held) mg_place(d->scepter, x - d->sc_dx, y - d->sc_dy); }
static void scepter_release(void *ctx, Obj *o, int x, int y) {
    M3 *d = ctx; (void)o;
    if (!d->scepter_held) return;
    int r[4] = { 0 };
    mg_place(d->scepter, x - d->sc_dx, y - d->sc_dy);
    int tx = x, ty = y;
    if (mg_rect(d->scepter, r)) { tx = (r[0] + r[2]) / 2; ty = r[1]; }   /* its tip */
    scepter_home(d);
    for (int i = d->nt - 1; i >= 0; i--) {
        Tile *t = &d->tile[i];
        if (t->where == W_POOL || t->where == W_GONE || (t->where == W_BRIDGE && d->sealed)) continue;
        if (tx < t->x || ty < t->y || tx >= t->x + tile_w(t) || ty >= t->y + tile_h(t)) continue;
        int half = t->vert ? ty >= t->y + tile_h(t) / 2 : tx >= t->x + tile_w(t) / 2;
        int w = word_wave(d, t->w[half]);
        if (w) { Obj *seq = queue_seq(); say_to(seq, d->zep, w); run(d, seq); }
        return;
    }
}

/* ---- the bridge done (the rest of uses_MV600_smk), MMA3SealBridgeAction */
static void seal_end(void *c) {
    M3 *d = c;
    d->sealed = 1; d->completed = 1;
    mg_show(d->outline, 0);
    if (d->hum) { snd_stop(d->hum); d->hum = 0; }
    mg_pic(d->seal, 999);
    if (!d->glow) { d->glow = mg_sprite(0x3ab4, AO_COORDS, AO_COORDS, Z_TILES + 1); AnimPlayer *p = mg_ap(d->glow); if (p) { d->glow->visible = 1; ap_play(p, 1, NULL, NULL); } }
}
static void seal_done(void *ctx) { M3 *d = g_m3; (void)ctx; if (!d) return; seal_end(d); Obj *a = d->seal_act; d->seal_act = NULL; mg_finish(a); }
static void seal_s(void *c, Obj *a) {
    M3 *d = c;
    if (!mg_ap(d->seal)) { seal_end(d); mg_finish(a); return; }
    d->seal_act = a;
    mg_play(d->seal, seal_done, NULL);
}
static void seal_h(void *c) { M3 *d = c; d->seal_act = NULL; seal_end(d); }
static void stop_pacing(void *c) { M3 *d = c; d->pacing = 0; for (int i = 0; i < 2; i++) { AnimPlayer *p = mg_ap(d->pace[i]); if (p) ap_stop(p); mg_show(d->pace[i], 0); } }
static void do_forward(void *c) { M3 *d = c; g_world.prior_scene = 0x3a66 + d->lvl; fire(d, d->practice ? "gotoPracticeMap" : "goForward"); }
static void do_ending(void *c) {   /* uses_goForward_6 */
    M3 *d = c;
    rec_set_i32(0xB54, 1);
    world_write();
    g_world.prior_scene = 0x3a66 + d->lvl;
    fire(d, "goForward");
}
static void bridge_done(M3 *d) {
    Obj *who[5] = { d->santiago, d->santiago, d->joni, d->joni, d->joni }, *who2[4] = { d->santiago, d->joni, d->joni, d->santiago };
    Obj *seq = queue_seq();
    mg_seq_add(seq, mg_sound(0x3a87));
    if (d->spot_back) mg_show(d->spot_back, 0);
    if (d->lvl != 4) mg_seq_add(seq, mg_now(stop_pacing, d));
    say_to(seq, who[d->lvl], DONE_A[d->lvl]);
    mg_seq_add(seq, mg_noint(mg_par(mg_call(seal_s, seal_h, d), mg_sound(0x3a89 + d->lvl), NULL)));
    say_to(seq, d->santiago, 0x3b62); say_to(seq, d->joni, 0x3b2b);
    if (d->lvl == 4) {
        if (!d->practice) { mg_seq_add(seq, mg_movie("MV600.smk")); mg_seq_add(seq, mg_now(do_ending, d)); }
        else mg_seq_add(seq, mg_now(do_forward, d));
    } else {
        say_to(seq, d->santiago, DONE_B[d->lvl]);
        mg_seq_add(seq, mg_noint(mg_anim_act(CLIMB[d->lvl], Z_CHARS, CLIMB_SND[d->lvl])));
        if (d->practice) mg_seq_add(seq, mg_now(do_forward, d));
        else say_to(seq, who2[d->lvl], DONE_C[d->lvl]);
    }
    d->state = ST_DONE;
    log_msg("MMA3: the bridge is done");
    run(d, seq);
}

/* ---- MMA3Scene::vf15: a tool dragged out of the toolkit */
static int tool_drop(void *ctx, int type, int x, int y) {
    M3 *d = ctx; (void)x; (void)y;
    Obj *seq = queue_seq(); int ok = 0;
    if (d->sealed || d->state == ST_DONE) { mg_seq_add(seq, mg_sound(0x3a85)); say_to(seq, d->santiago, 0x3b2e); say_to(seq, d->zep, 0x3b69); }
    else if (type == d->lvl + 10 && d->charges < 1) {
        mg_seq_add(seq, mg_sound(0x3a84));
        mg_seq_add(seq, mg_now(do_close_kit, d));
        say_to(seq, d->santiago, 0x3b15);
        d->charges = CHARGES; coil_show(d);
        d->state = ST_PLAY; d->tool_used = 1; ok = 1;
        mg_seq_add(seq, mg_now(then_after_tool, d));
        log_msg("MMA3: the tool: %d charges", d->charges);
    } else if (type == d->lvl + 10) { mg_seq_add(seq, mg_sound(0x3a85)); say_to(seq, d->santiago, 0x3b34); }
    else { mg_seq_add(seq, mg_sound(0x3a85)); say_to(seq, d->santiago, type >= 10 && type <= 14 ? 0x3b33 : 0x3ba2); }
    run(d, seq);
    return ok;
}

/* ---- uses_vtable_Action_76: what is said once the tool is in use */
static void after_tool(M3 *d) {
    Obj *seq = queue_seq();
    if (d->f_after) { say_to(seq, d->joni, 0x3b19); if (d->lvl) say_to(seq, d->santiago, 0x3b3c); d->f_after = 0; }
    if (d->f_spit) {
        mg_seq_add(seq, eyes_open(d)); mg_seq_add(seq, spit_tile(d));
        zep_says(d, seq, 0x3ade, 0x3ae0); zep_says(d, seq, 0x3ae1, 0);
        d->f_spit = 0;
    } else mg_seq_add(seq, spit_tile(d));
    if (d->f_explain) {
        mg_seq_add(seq, eyes_open(d));
        zep_says(d, seq, 0x3ae2, 0x3ae3);
        static const short L[4][4] = { { 0x3ae4, 0x3b36, 0x3b16, 0x3acc }, { 0x3af4, 0x3b3d, 0x3b1a, 0x3acd },
                                       { 0x3af5, 0x3b3e, 0x3b1b, 0 }, { 0x3af6, 0x3b3f, 0x3b1c, 0x3aca } };
        if (d->lvl < 4) {
            say_to(seq, d->zep, L[d->lvl][0]); say_to(seq, d->santiago, L[d->lvl][1]);
            say_to(seq, d->joni, L[d->lvl][2]); say_to(seq, d->lt, L[d->lvl][3]);
        } else {
            say_to(seq, d->zep, HINT_LOGIC[d->logic]);
            if (d->logic == 1) {
                say_to(seq, d->joni, 0x3b1d); say_to(seq, d->santiago, 0x3b40); say_to(seq, d->joni, 0x3b1e); say_to(seq, d->lt, 0x3ace);
                say_to(seq, d->santiago, 0x3b41); say_to(seq, d->joni, 0x3b1f); say_to(seq, d->santiago, 0x3b42); say_to(seq, d->lt, 0x3acf);
            } else if (d->logic == 2 || d->logic == 3) {
                say_to(seq, d->joni, 0x3b1d); say_to(seq, d->santiago, 0x3b40); say_to(seq, d->joni, 0x3b1e); say_to(seq, d->lt, 0x3ace);
                say_to(seq, d->santiago, 0x3b43); say_to(seq, d->lt, 0x3ad0);
            } else {
                say_to(seq, d->joni, 0x3b20); say_to(seq, d->santiago, 0x3b44); say_to(seq, d->joni, 0x3b21); say_to(seq, d->lt, 0x3ad1);
                say_to(seq, d->santiago, 0x3b45); say_to(seq, d->lt, 0x3ad2);
            }
        }
        d->f_explain = 0;
    }
    if (d->f_zep) { mg_seq_add(seq, eyes_open(d)); say_to(seq, d->zep, 0x3ae5); d->f_zep = 0; }
    run(d, seq);
}

/* ---- uses_vtable_Action_75: the intro */
static void intro(M3 *d) {
    int m, sub = 0;
    if (d->practice) { m = 0; d->state = ST_NEED; }
    else if (!rec_i32(0x6E6)) { m = 1; d->state = ST_NEED; }
    else if (!rec_i32(LBASE(d))) { m = 2; sub = 0; d->state = ST_NEED; }
    else if (!g_session_seen) {
        if (!d->sealed) { m = 3; d->state = d->charges < 1 ? ST_NEED : ST_PLAY; }
        else { m = 4; d->state = ST_DONE; }
    } else {
        m = 2;
        if (d->sealed) { m = 4; d->state = ST_DONE; }
        else if (d->charges < 1) { sub = d->tool_used ? 1 : 3; d->state = ST_NEED; }
        else { sub = 2; d->state = ST_PLAY; }
    }
    Obj *seq = queue_seq();
    if (m == 1) {
        mg_seq_add(seq, mg_par(mg_speech(d->joni, 0x3b0e), mg_sound(0x3a82), NULL));
        say_to(seq, d->santiago, 0x3b2f); say_to(seq, d->joni, 0x3b0f); say_to(seq, d->santiago, 0x3b30);
    }
    if (m == 2 && d->lvl == 4 && sub == 0) {
        say_to(seq, d->santiago, 0x3b37); say_to(seq, d->lt, 0x3acb); say_to(seq, d->extra, 0x3ad3);
        say_to(seq, d->joni, 0x3b18); say_to(seq, d->extra, 0x3ad4); say_to(seq, d->extra, 0x3ad5);
    }
    if (m == 1 || (m == 2 && sub != 2) || (m == 3 && d->charges < 1) || d->practice) {
        mg_seq_add(seq, eyes_open(d));
        zep_says(d, seq, d->lvl == 4 ? 0x3aef : 0x3ada, 0x3adb);
        zep_says(d, seq, INTRO_TOOL_A[d->lvl], 0x3add);
        say_to(seq, d->santiago, INTRO_TOOL_B[d->lvl]); say_to(seq, d->santiago, 0x3b32);
        mg_seq_add(seq, mg_now(do_open_kit, d));
        if (!has_tool(d)) {
            say_to(seq, d->joni, 0x3b12); say_to(seq, d->joni, 0x3b13); say_to(seq, d->joni, 0x3b14);
            mg_seq_add(seq, mg_now(do_close_kit, d));
        } else { say_to(seq, d->joni, 0x3b10); say_to(seq, d->joni, 0x3b11); }
    }
    if (m == 4 && d->lvl != 4) {
        Obj *who[4] = { d->santiago, d->joni, d->joni, d->santiago };
        say_to(seq, who[d->lvl], DONE_C[d->lvl]);
    }
    d->f_after = d->f_spit = d->f_explain = d->f_zep = 0;
    if (m <= 1 || m == 3 || (m == 2 && sub == 3)) d->f_zep = d->f_explain = d->f_spit = 1;
    else if (m == 2 && sub == 0) d->f_explain = d->f_spit = 1;
    else if (m == 2) { d->f_after = 1; if (d->lvl) d->f_explain = 1; }
    if (d->state == ST_PLAY) mg_seq_add(seq, mg_now(then_after_tool, d));
    if (!d->practice) { g_session_seen = 1; rec_set_i32(0x6E6, 1); }
    run(d, seq);
}

/* ---- the character clicks (uses_vtable_Action_78 .. 81) and the radio (MMA3Scene::vf20) */
static void do_laptrap(void *c) { M3 *d = c; const char *argv[1] = { "21" }; obj_play(d->scene, "openLaptrap", 1, argv, 0); }
static void on_char(void *ctx, Obj *o, const char *ev) {
    M3 *d = ctx;
    if (strcmp(ev, "clicked") || !d->state || !scene_click_allowed()) return;
    Obj *seq = queue_seq();
    if (o == d->lt) { if (d->practice) { obj_delete(seq); return; } mg_seq_add(seq, mg_char_anim(d->lt, 0x3a95)); mg_seq_add(seq, mg_now(do_laptrap, d)); }
    else if (o == d->santiago) {
        if (d->state == ST_NEED) { if (!d->t_sant) { say_to(seq, o, 0x3b48); say_to(seq, o, 0x3b49); } else say_to(seq, o, d->lvl == 4 ? 0x3b47 : 0x3b46); }
        else if (d->state == ST_PLAY) {
            if (!d->t_sant) { say_to(seq, o, 0x3b4a); say_to(seq, o, d->lvl == 4 ? SANT_LOGIC[d->logic] : 0x3b4b + d->lvl); }
            else if (d->lvl < 3) say_to(seq, o, 0x3b52 + d->lvl);
            else if (d->lvl == 3) { say_to(seq, o, 0x3b55); say_to(seq, o, 0x3b56); }
            else if (d->logic == 1) { say_to(seq, o, 0x3b57); say_to(seq, o, 0x3b58); }
            else if (d->logic <= 3) { say_to(seq, o, 0x3b57); say_to(seq, o, 0x3b5a); }
            else { say_to(seq, o, 0x3b5b); say_to(seq, o, 0x3b5c); }
        } else say_to(seq, o, 0x3b5d);
        d->t_sant = !d->t_sant;
    } else if (o == d->joni) {
        if (d->state == ST_NEED) { if (!d->t_joni) { say_to(seq, o, 0x3b22); say_to(seq, o, 0x3b23); } else say_to(seq, o, 0x3b6b); }
        else if (d->state == ST_PLAY) say_to(seq, o, d->t_joni ? 0x3b26 : 0x3b25);
        else say_to(seq, o, 0x3b27);
        d->t_joni = !d->t_joni;
    } else if (o == d->zep) {
        mg_seq_add(seq, eyes_open(d));
        if (d->state == ST_NEED) say_to(seq, o, !d->t_zep ? 0x3afd + d->lvl : 0x3b02);
        else if (d->state == ST_PLAY) {
            if (!d->t_zep) zep_says(d, seq, 0x3aec, d->lvl == 4 ? HINT_LOGIC[d->logic] : HINT_LVL[d->lvl]);
            else zep_says(d, seq, 0x3ae8, 0x3ae9);
        } else if (d->lvl != 4) say_to(seq, o, !d->t_zep ? 0x3b03 + d->lvl : 0x3b07);
        d->t_zep = !d->t_zep;
    } else if (o == d->extra) {
        int w = d->state == ST_NEED ? 0x3ad6 : d->state == ST_PLAY ? 0x3ad7 + d->t_x : 0;
        if (d->state == ST_PLAY) d->t_x = (d->t_x + 1) % 3;
        say_to(seq, o, w);
    }
    run(d, seq);
}
/* MMA3Scene::vf20: the radio opens the help screen (Help.grp's two helpers, l and r) for a hint */
static void radio_hit(void *ctx, Obj *o, const char *ev) {
    M3 *d = ctx; (void)o;
    if (strcmp(ev, "hit") || !d->state || !scene_click_allowed()) return;
    Obj *l, *r, *seq = mg_help_open(d->joni, 0x3a96, &l, &r);
    if (d->state == ST_NEED) {
        if (!has_tool(d)) { if (!d->radio_i) say_to(seq, l, 0x3b6f); else { say_to(seq, r, 0x3b70); say_to(seq, r, 0x3b71); } }
        else if (!d->radio_i) say_to(seq, r, 0x3b6d); else say_to(seq, l, 0x3b6e);
        d->radio_i = !d->radio_i;
    } else if (d->state == ST_PLAY) {
        if (tray_count(d) == 3 && d->spit && !d->tray_said) { say_to(seq, r, 0x3ba0); say_to(seq, r, 0x3ba1); d->tray_said = 1; }
        else {
            int set = d->lvl < 4 ? d->lvl : d->logic == 1 ? 4 : d->logic <= 3 ? 5 : 6;
            const Hint *h = &RADIO[set][d->radio_i & 7];
            Obj *who = RADIO_LEFT[set] >> (d->radio_i & 7) & 1 ? l : r;
            for (int i = 0; i < 5 && h->w[i]; i++) say_to(seq, who, h->w[i]);
            d->radio_i = (d->radio_i + 1) & 7;
        }
    } else { if (!d->radio_i) say_to(seq, l, 0x3b91); else say_to(seq, r, 0x3b92); d->radio_i = !d->radio_i; }
    mg_help_close(seq);
    run(d, mg_noint(seq));
}static void kit_hit(void *ctx, Obj *o, const char *ev) { M3 *d = ctx; (void)o; if (!strcmp(ev, "hit") && d->state) obj_play(d->scene, "toggleToolkit", 0, NULL, 0); }
static void fwd_hit(void *ctx, Obj *o, const char *ev) {   /* uses_goForward_5: across, once the bridge is stone */
    M3 *d = ctx; (void)o;
    if (strcmp(ev, "hit") || d->state != ST_DONE || !d->sealed || !scene_click_allowed()) return;
    d->state = 0;
    run(d, mg_seq(mg_now(do_forward, d), NULL));
}
static void do_back(void *c) { M3 *d = c; fire(d, "goBack"); }   /* uses_gotoPracticeMap_3: no prior scene */
static void back_hit(void *ctx, Obj *o, const char *ev) {
    M3 *d = ctx; (void)o;
    if (strcmp(ev, "hit") || !d->state || d->held || !scene_click_allowed()) return;
    d->state = 0;
    run(d, mg_seq(mg_now(do_back, d), NULL));
}
static void map_click(void *ctx, Obj *o, int x, int y) {
    M3 *d = ctx; (void)o; (void)x; (void)y;
    if (!d->state || d->held || !scene_click_allowed()) return;
    fire(d, "gotoPracticeMap");   /* uses_gotoPracticeMap_3 */
}

/* ---- the Snagnets pacing on the far side (uses_vtable_OMLink_123 / 18): now and then one of two animations */
static int g_pace_busy[2];
static void pace_done(void *ctx) {
    int i = ctx != NULL;
    M3 *d = g_m3;
    g_pace_busy[i] = 0;
    if (d) { mg_show(d->pace[i], 0); d->pace_due[i] = obj_now + 1000u * (uint32_t)(1 + rnd(9)); }   /* uses_script_start: an RAlarm of 1..9 s */
}
static void pace_tick(M3 *d, uint32_t now) {
    if (!d->pacing) return;
    for (int i = 0; i < 2; i++) {
        AnimPlayer *p = mg_ap(d->pace[i]);
        if (!p || g_pace_busy[i] || (int32_t)(now - d->pace_due[i]) < 0) continue;
        p->done = NULL; ap_free(p);
        if (ap_load(p, (uint32_t)PACE[d->lvl][i][rnd(2)], AO_COORDS, AO_COORDS) != 0) { d->pace_due[i] = now + 10000; continue; }
        g_pace_busy[i] = 1;
        mg_play(d->pace[i], pace_done, i ? (void *)1 : NULL);
    }
}

/* ================================================================ making the scene */
static void on_scene(void *ctx, Obj *o, const char *ev) {
    M3 *d = ctx; (void)o;
    if (!strcmp(ev, "goToSignin")) fire(d, "gotoSignIn");
    else if (!strcmp(ev, "goToMapScene")) fire(d, "gotoMapScene");
}
static Obj *spot(int x1, int y1, int x2, int y2, int z, int cursor, void (*fn)(void *, Obj *, const char *), M3 *d) {
    char a[64]; snprintf(a, sizeof a, "%d %d %d %d %d", x1, y1, x2, y2, z);
    Obj *s = obj_new_args("RCHotSpot", a);
    if (s) { s->cursor = cursor; s->on_event = fn; s->event_ctx = d; }
    return s;
}
static Obj *character(M3 *d, int set, int head, const int *anims, int n, int cursor) {
    Obj *c = mg_char(set, Z_CHARS);
    if (!c) return NULL;
    if (head) mg_char_layer(c, "setHead", head);
    for (int i = 0; i < n; i++) mg_char_add_anim(c, anims[i]);
    c->cursor = cursor; c->on_event = on_char; c->event_ctx = d;
    return c;
}
static void restore(M3 *d) {   /* uses_RAmbientAnim_ctor_or_dtor_5 */
    int L = LBASE(d);
    d->sealed = rec_i32(L + 4) != 0;
    d->completed = rec_i32(L + 8) != 0;
    d->tool_used = rec_i32(L + 0xC) != 0;
    d->charges = rec_i16(L + 0x78);
    if (d->charges < 0 || d->charges > CHARGES) d->charges = 0;
    if (d->sealed) return;
    for (int k = 0; k < 14; k++) {
        int c = rec_i16(L + 0x10 + 6 * k), r = rec_i16(L + 0x12 + 6 * k), i = rec_i16(L + 0x14 + 6 * k);
        if (c < 0) break;
        Tile *t = tile_by_idx(d, i);
        BCell *b = bc(d, c, r);
        if (!t || i < 0 || t->where || !b || (b->kind != K_TOP && b->kind != K_LEFT) || t->vert != (b->kind == K_TOP)) continue;
        BCell *o = t->vert ? bc(d, c, r + 1) : bc(d, c + 1, r);
        if (b->t || !o || o->t) continue;
        bridge_set(d, t, c, r);
    }
    for (int k = 0; k < 3; k++) {
        int c = rec_i16(L + 0x64 + 6 * k), r = rec_i16(L + 0x66 + 6 * k), i = rec_i16(L + 0x68 + 6 * k);
        Tile *t = c >= 0 ? tile_by_idx(d, i) : NULL;
        if (!t || i < 0 || t->where) continue;
        if (tray_free(d, c, r) && (t->vert ? tray_free(d, c, r + 1) : tray_free(d, c + 1, r))) tray_set(d, t, c, r);
        else tray_add(d, t);
    }
    int s = rec_i16(L + 0x76);
    Tile *t = s >= 0 ? tile_by_idx(d, s) : NULL;
    if (t && !t->where) put_spit(d, t);
}
static void save(M3 *d) {   /* uses_Unable_open_player_data_file_5 */
    int L = LBASE(d);
    rec_set_i32(0x6E6, 1);
    rec_set_i32(L, 1);
    rec_set_i32(L + 4, d->sealed);
    if (d->sealed || d->completed) rec_set_i32(L + 8, 1);
    rec_set_i32(L + 0xC, d->tool_used);
    int k = 0;
    if (!d->sealed)
        for (int r = 0; r < d->rows; r++)
            for (int c = 0; c < COLS && k < 13; c++) {
                BCell *b = &d->cell[c][r];
                if (!b->t || b->t->idx < 0 || (b->kind != K_TOP && b->kind != K_LEFT)) continue;
                rec_set_i16(L + 0x10 + 6 * k, c); rec_set_i16(L + 0x12 + 6 * k, r); rec_set_i16(L + 0x14 + 6 * k, b->t->idx); k++;
            }
    rec_set_i16(L + 0x10 + 6 * k, -1); rec_set_i16(L + 0x12 + 6 * k, -1);
    for (int i = 0; i < 3; i++) { rec_set_i16(L + 0x64 + 6 * i, -1); rec_set_i16(L + 0x66 + 6 * i, -1); rec_set_i16(L + 0x68 + 6 * i, -1); }
    int n = 0;
    for (int r = 0; r < 5; r++)
        for (int c = 0; c < 2; c++) {
            Tile *t = d->tray[c][r];
            if (!t || t->c != c || t->r != r || n >= 3) continue;
            rec_set_i16(L + 0x64 + 6 * n, c); rec_set_i16(L + 0x66 + 6 * n, r); rec_set_i16(L + 0x68 + 6 * n, t->idx); n++;
        }
    rec_set_i16(L + 0x76, d->spit ? d->spit->idx : -1);
    rec_set_i16(L + 0x78, d->charges);
    world_write();
}

static void m3_tick(Obj *o, uint32_t now) { M3 *d = o->data; pace_tick(d, now); tick_next(d); }

static void prefer(int lvl, int on) { grp_prefer((uint32_t)(14950 + lvl), on); grp_prefer((uint32_t)(15010 + lvl), on); grp_prefer((uint32_t)(15020 + lvl), on); }

static int m3_init(Obj *o, int argc, const char **argv) {
    M3 *d = o->data;
    d->self = o; g_m3 = d;
    d->lvl = arg_int(argc, argv, 0, 1) - 1;
    if (d->lvl < 0 || d->lvl > 4) d->lvl = 0;
    d->practice = g_world.in_practice;
    d->logic = rec_i16(d->practice ? 0x36 : 0x2C);
    if (d->logic < 1) d->logic = 1;
    if (d->logic > 4) d->logic = 4;
    d->rows = ROWS[d->lvl]; d->x0 = BX0[d->lvl]; d->y0 = BY0[d->lvl];
    grp_open("MMA3.grp");
    prefer(d->lvl, 1);
    d->font = ttf_get("Bodos___");
    if (!d->font) d->font = ttf_get("BodoS___");
    if (!d->font) d->font = ttf_get("CaslTMS_");
    if (!d->practice) { g_world.current_scene = 0x3a66; rec_set_i16(0x960 + 2 * 0x6a, 1); }
    if (d->practice) d->variant = rnd(5) + 1;
    else { d->variant = rec_i16(0x6EA); if (d->variant < 1 || d->variant > 5) { d->variant = rnd(5) + 1; rec_set_i16(0x6EA, d->variant); } }
    d->saved = !d->practice && rec_i32(LBASE(d)) != 0;

    d->scene = obj_new_args("RScene", "14950");
    if (!d->scene) return -1;
    d->scene->on_event = on_scene; d->scene->event_ctx = d;
    obj_play(d->scene, "start", 0, NULL, 0);
    if (!load_set(d)) return -1;
    d->ink = mg_colour(24, 16, 8);
    snd_play(0x3a7f, 0, 256);

    /* the bridge, its tiles, the tray, the Zep's spit */
    bridge_shape(d);
    art_load(d);
    if (d->saved) restore(d);
    place_ends(d);
    d->outline = mg_sprite(A_OUTLINE + d->lvl, AO_COORDS, AO_COORDS, Z_OUTLINE);
    d->seal = mg_sprite(A_SEAL + d->lvl, AO_COORDS, AO_COORDS, Z_TILES);
    if (d->sealed) seal_end(d);
    else {
        mg_play(d->outline, NULL, NULL);
        AnimPlayer *p = mg_ap(d->outline);
        if (p) ap_play(p, 1, NULL, NULL);
        d->hum = snd_play(0x3a80, 0, 256);
    }
    d->tiles_c = mg_canvas(tiles_draw, d, Z_TILES);
    mg_on_hit(d->tiles_c, tiles_hit, d);
    mg_on_press(d->tiles_c, tile_press, d);
    mg_on_drag(d->tiles_c, tile_drag, tile_release, d);
    mg_cursor(d->tiles_c, 0x787);
    d->held_c = mg_canvas(held_draw, d, Z_HELD);
    d->spit_anim = mg_sprite(A_SPIT_H, AO_COORDS, AO_COORDS, Z_SPIT);
    d->fall = mg_sprite(0x3a76, 0, 0, Z_FALL);
    d->coil = mg_sprite(A_COIL + d->lvl, AO_COORDS, AO_COORDS, Z_COIL);
    coil_show(d);
    d->scepter = mg_sprite(A_SCEPTER, AO_COORDS, AO_COORDS, Z_SCEPTER);
    { AnimPlayer *p = mg_ap(d->scepter); SC_X = p ? p->x : 0; SC_Y = p ? p->y : 0; }
    mg_pic(d->scepter, 0);
    mg_on_press(d->scepter, scepter_press, d);
    mg_on_drag(d->scepter, scepter_drag, scepter_release, d);
    mg_cursor(d->scepter, 0x787);

    /* the Zep */
    d->zep = mg_char(A_ZEP, Z_CHARS);
    if (d->zep) { mg_char_layer(d->zep, "setHead", A_MOUTH); d->zep->cursor = 0x785; d->zep->on_event = on_char; d->zep->event_ctx = d; }
    d->eyes_a = mg_sprite(A_EYES_OPENING, AO_COORDS, AO_COORDS, Z_EYES);
    d->eyes_b = mg_sprite(A_EYES_CLOSING, AO_COORDS, AO_COORDS, Z_EYES);
    eyes_set(d, 0);

    /* the team */
    static const int SA[] = { 0x3ac5, 15000, 0x3a99 }, JA[] = { 0x3ac6, 0x3a9a, 0x3a9b, 0x3a96 }, LA[] = { 0x3a94, 0x3a9c, 0x3a9d, 0x3a95 }, XA[] = { 0x3a9e, 0x3ad6 };
    d->santiago = character(d, 0x3a85, 0x3a8b, SA, 3, 0x785);
    d->joni = character(d, 0x3a86, 0x3a8a, JA, 4, 0x785);
    d->lt = character(d, 0x3a88, 0x3a8c, LA, 4, 0x786);
    if (d->lvl == 4) d->extra = character(d, 0x3a89, 0x3a8d, XA, 2, 0x785);
    d->fidgets = obj_new("FidgetManager", 0, NULL);
    struct { Obj *ch; int anim; } F[8] = { { d->extra, 0x3a9e }, { d->santiago, 15000 }, { d->joni, 0x3a9a }, { d->lt, 0x3a9c },
                                           { d->extra, 0x3ad6 }, { d->joni, 0x3a9b }, { d->lt, 0x3a9d }, { d->santiago, 0x3a99 } };
    for (int i = 0; d->fidgets && i < 8; i++) {
        if (!F[i].ch) continue;
        char fa[48]; snprintf(fa, sizeof fa, "#%d 7 %d", F[i].ch->id, F[i].anim);
        Obj *act = obj_new_args("CharacterAction", fa);
        if (!act) continue;
        char rf[16]; snprintf(rf, sizeof rf, "#%d", act->id);
        const char *fv[2] = { rf, "10" };
        obj_play(d->fidgets, "add", 2, fv, 0);
        obj_delete(act);
    }
    if (d->fidgets) obj_play(d->fidgets, "start", 0, NULL, 0);

    /* the toolkit on Santiago, the radio on Joni */
    d->spot_kit = spot(0x5b, 0x179, 0x66, 0x194, Z_SPOT, 0, kit_hit, d);
    char rf[16];
    snprintf(rf, sizeof rf, "#%d", d->santiago ? d->santiago->id : 0);
    { const char *v[1] = { rf }; obj_play(d->scene, "setToolkitCharacter", 1, v, 0); }
    { const char *v[1] = { "14999" }; obj_play(d->scene, "setToolkitLightAnim", 1, v, 0); }
    snprintf(rf, sizeof rf, "#%d", d->spot_kit ? d->spot_kit->id : 0);
    { const char *v[1] = { rf }; obj_play(d->scene, "setToolkitHotspot", 1, v, 0); }
    { const char *v[1] = { "10" }; obj_play(d->scene, "setToolkitZ", 1, v, 0); }
    scene_tool_drop_hook(tool_drop, d);
    d->spot_radio = spot(0x62, 0x1c3, 0x75, 0x1de, Z_SPOT, 0, radio_hit, d);

    /* the Snagnets pacing on the far side */
    if (d->lvl != 4 && !d->sealed) {
        d->pacing = 1;
        for (int i = 0; i < 2; i++) { d->pace[i] = mg_sprite(PACE[d->lvl][i][0], AO_COORDS, AO_COORDS, Z_PACE); d->pace_due[i] = obj_now + 1000u * (uint32_t)(1 + rnd(9)); }   /* MMA3PacerTrack: each its own 1..9 s alarm */
    }

    /* ways out */
    if (d->practice) {
        d->btn_map = mg_sprite(0x3ad5, 0x24e, 0x1b8, Z_BUTTON);
        mg_pic(d->btn_map, 0);
        mg_on_click(d->btn_map, map_click, d, NULL);
    } else {
        d->spot_fwd = spot(0x23b, 0, 0x280, 0x1e0, 0, 0x785, fwd_hit, d);
        if (!d->sealed) d->spot_back = spot(0, 0, 0x94, 0xc6, 0, 0x78b, back_hit, d);
    }
    intro(d);
    o->visible = 1;
    return 0;
}

static void m3_fini(Obj *o) {
    M3 *d = o->data;
    mg_help_kill();
    if (d->held) { Tile *t = d->held; watch_end(d); d->held = NULL; snap_back(d, t); }
    if (!d->practice && d->nt) save(d);
    scene_tool_drop_hook(NULL, NULL);
    if (d->hum) snd_stop(d->hum);
    if (g_m3 == d) g_m3 = NULL;
    g_spitting = NULL; g_pace_busy[0] = g_pace_busy[1] = 0;
    Obj **all[] = { &d->santiago, &d->joni, &d->lt, &d->extra, &d->zep, &d->eyes_a, &d->eyes_b, &d->fidgets, &d->outline, &d->seal, &d->glow,
                    &d->coil, &d->scepter, &d->tiles_c, &d->held_c, &d->spit_anim, &d->fall, &d->pace[0], &d->pace[1], &d->spot_kit,
                    &d->spot_radio, &d->spot_fwd, &d->spot_back, &d->btn_map, &d->scene };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) del(all[i]);
    art_free();
    prefer(d->lvl, 0);
}
static int m3_get(Obj *o, const char *p, int argc, const char **argv, char *out, int outsz) {
    M3 *d = o->data;
    if (d->scene) return obj_get(d->scene, p, argc, argv, out, outsz);
    return 0;
}
const ObjClass CLS_MMA3Scene = { "MMA3Scene", sizeof(M3), m3_init, m3_fini, NULL, m3_get, NULL, NULL, NULL, NULL, NULL, m3_tick };
