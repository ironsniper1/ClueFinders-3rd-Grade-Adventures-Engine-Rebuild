/* The LapTrap (laptrap.cpp in 3rdadv32.exe: uses_settings_grp / uses_settings_grp_2 / uses_vtable_OMLink_52 / uses_Ss_grp_3,
 * the menu LTMenuScn uses_RAnimation_5 / uses_vtable_OMLink_55) and the map (map.cpp, mapicon.cpp: Map::ctor_or_dtor,
 * uses_vtable_OMLink_29 / 30 / 31, uses_KY1_MPS_2, callback_of_vtable_OMLink_4 / 5 / 7), and PracticeMap (Map.mps).
 *
 * `scene openLaptrap <z>` opens the LapTrap over the scene (RScene +0x133). Opening loads Map.grp, PR.grp, CD.grp,
 * Settings.grp and LapTrap.grp, switches to their palette (RRGB 14100) and plays WAVE 14116; the first time a player
 * opens it (record +0x95E) the long introduction 14120 follows. Pressing any button plays the click 14105 instead.
 * The menu: the LapTrap picture (ASEQ 14100) and 11 buttons (table 0x518700), each picture 0 up and 1 pressed:
 *   0 14102 quit         1 14104 music off   2 20812 music on (one of the two shows: DAT_00501748)
 *   3 14106 the map      4 14107 the ClueFinders Club   5 14108 progress report   6 14109 credits
 *   7 14110 the level picker                 8 14111 sign in again     9 14112 close      10 20811 settings
 * A click anywhere off the LapTrap closes it too (its full-screen hot spot, action 12).
 * Each page replaces the menu; leaving a page brings the menu back (uses_Ss_grp_3).
 * Closing fires the scene's "laptrapClosed", signing in again its "goToSignin"; a place picked on the map fires
 * "goToMapScene" and the scene's `mapScene` is then that place's script.
 *
 * The map (ASEQ 14114) has a place icon per row of the table at 0x4fb9f4 (aseq, region, script, scene, variable,
 * practice). The current place is the row whose scene is gWorldMem's currentScene; regions 1 and 2 are the first two
 * areas, 0 the hub. An icon can be picked when it is in the current region (the hub reaches regions 1 and 2, and they
 * reach the hub) and is the current place or one visited before (intVariable[variable]); the current one is ringed
 * (ASEQ 14139). A place not visited yet plays 14131, one in another region 14127. ASEQ 14138 goes back to the menu
 * (with WAVE 14109). The first map of a session plays the introduction 14129. A mini-game's script name ends in the
 * number of its levels done + 1 (MMA1-1.mps .. MMA1-5.mps; part_of_vtable_OMLink_31).
 *
 * Quit and sign-in ask first (uses_vtable_OMLink_55: dialogs 0x93 and 0x8d). Yes to quit plays Fadeout.smk, then the
 * game ends (uses_Fadeout_smk, uses_OMApp_app_Quit).
 * The other pages (the club, the progress report, the credits, settings) are described where they are written. */
#include "animplay.h"
#include "world.h"
#include "snd.h"
#include "grp.h"
#include "platform.h"
#include "common.h"
#include "dialog.h"
#include "ttf.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void music_set_off(int off);
int music_is_off(void);

/* ================================================================ the map's places (0x4fb9f4) */
typedef struct { short aseq; int region; const char *script; int scene, var, practice; } Place;
static const Place PLACES[] = {
    { 14140, 1, "KY1.MPS", 9600, 102, 0 },      { 14141, 0, "hub.mps", 2402, 100, 0 },
    { 14142, 1, "ws101.mps", 2800, 0, 0 },      { 14143, 1, "ws103.mps", 3700, 1, 1 },
    { 14144, 1, "ws105.mps", 4200, 2, 0 },      { 14145, 1, "ws107a.mps", 4900, 3, 1 },
    { 14146, 1, "ws109.mps", 6100, 4, 1 },      { 14147, 1, "ws111.mps", 6600, 5, 1 },
    { 14148, 1, "ws113.mps", 7100, 6, 1 },      { 14149, 1, "ws115.mps", 7600, 7, 0 },
    { 20818, 1, "ws117.mps", 8100, 8, 1 },      { 20819, 1, "ws119.mps", 8600, 9, 0 },
    { 20820, 1, "MMA1-1.mps", 9200, 101, 1 },   { 20821, 2, "ws201.mps", 11600, 11, 0 },
    { 20822, 2, "ws203.mps", 11800, 12, 1 },    { 20823, 2, "ws205.mps", 12400, 13, 0 },
    { 20824, 2, "ws207a.mps", 10800, 14, 1 },   { 20825, 2, "ws209.mps", 11200, 15, 1 },
    { 20826, 2, "ws211.mps", 11400, 16, 1 },    { 20827, 2, "ws213.mps", 12000, 17, 1 },
    { 20828, 2, "ws215.mps", 12300, 18, 0 },    { 20829, 2, "ws217.mps", 12600, 19, 1 },
    { 20830, 2, "ws219.mps", 12800, 20, 0 },    { 20831, 2, "MMA2-1.mps", 13400, 103, 1 },
    { 20817, 2, "KY2.mps", 13000, 104, 0 },     { 20832, 3, "ws301.mps", 15870, 48, 0 },
    { 20833, 3, "ws307.mps", 16070, 49, 1 },    { 20834, 3, "ws319.mps", 16270, 50, 1 },
    { 20835, 4, "KY3.mps", 17470, 105, 0 },     { 20836, 4, "ws501.mps", 14150, 34, 0 },
    { 20837, 4, "ws503.mps", 14350, 35, 1 },    { 20838, 4, "ws505.mps", 16470, 36, 1 },
    { 20839, 4, "ws513.mps", 14550, 37, 1 },    { 20840, 4, "ws515.mps", 16670, 38, 1 },
    { 20841, 4, "ws517.mps", 16870, 39, 1 },    { 20842, 4, "ws519.mps", 14750, 40, 0 },
    { 20843, 4, "MMA3-1.mps", 14950, 106, 1 },
};
#define NPLACES ((int)(sizeof PLACES / sizeof *PLACES))
enum { MMA1_SCENE = 9200, MMA2_SCENE = 13400, MMA3_SCENE = 14950 };

static char g_map_scene[64];                    /* DAT_00569de4: RScene's mapScene */
const char *laptrap_map_scene(void) { return g_map_scene; }
static int map_intro = 1;                       /* DAT_004fbef8: the map's introduction is still to come */

static int visited(int var) { return var >= 0 && var < 250 && rec_i16(0x960 + var * 2) != 0; }

/* how many of a mini-game's five levels are done (part_of_vtable_OMLink_31) */
static int mma_done(int scene) {
    int n = 0;
    for (int i = 1; i <= 5; i++) {
        if (scene == MMA1_SCENE) n += rec_i32(0x9A + i * 0x32) != 0;
        else if (scene == MMA2_SCENE) n += rec_i32(0x1D2 + (i - 1) * 0x100) != 0;
        else if (scene == MMA3_SCENE) n += rec_i32(0x676 + i * 0x7A) != 0;
    }
    return n > 4 ? 4 : n;
}
static int is_mma(int scene) { return scene == MMA1_SCENE || scene == MMA2_SCENE || scene == MMA3_SCENE; }

/* ================================================================ a map: the LapTrap's, or the practice map */
enum { IC_NEW = 0, IC_OPEN = 1, IC_AWAY = 2, IC_HERE = 3 };   /* uses_vtable_OMLink_28's states */
typedef struct {
    int practice;
    AnimPlayer bg, back, ring, extra; int has_bg, has_back, has_ring, has_extra;
    AnimPlayer icon[NPLACES]; int has_icon[NPLACES], state[NPLACES];
    int here;                                   /* the icon the ring is on, -1 none */
    int voice;
    int leaving;                                /* the back button's sound is playing */
} MapView;

static void map_free(MapView *m) {
    if (m->has_bg) ap_free(&m->bg);
    if (m->has_back) ap_free(&m->back);
    if (m->has_ring) ap_free(&m->ring);
    if (m->has_extra) ap_free(&m->extra);
    for (int i = 0; i < NPLACES; i++) if (m->has_icon[i]) ap_free(&m->icon[i]);
    snd_stop(m->voice);
    memset(m, 0, sizeof *m);
}

/* uses_vtable_OMLink_29 / 31 (the LapTrap's map), uses_vtable_OMLink_22 / uses_KY1_MPS (the practice map) */
static void map_build(MapView *m, int practice) {
    memset(m, 0, sizeof *m);
    m->practice = practice; m->here = -1;
    grp_open("Map.grp");
    m->has_bg = ap_load(&m->bg, practice ? 20814 : 14114, AO_COORDS, AO_COORDS) == 0;
    m->has_back = ap_load(&m->back, practice ? 20815 : 14138, AO_COORDS, AO_COORDS) == 0;
    if (practice) m->has_extra = ap_load(&m->extra, 20816, AO_COORDS, AO_COORDS) == 0;
    else m->has_ring = ap_load(&m->ring, 14139, AO_COORDS, AO_COORDS) == 0;
    const Place none = { 0, 0, "", 0, 0, 0 }, *cur = &none;
    for (int i = 0; i < NPLACES; i++) if (PLACES[i].scene == g_world.current_scene) cur = &PLACES[i];
    for (int i = 0; i < NPLACES; i++) {
        const Place *p = &PLACES[i];
        m->has_icon[i] = ap_load(&m->icon[i], (uint32_t)p->aseq, AO_COORDS, AO_COORDS) == 0;
        int st, mark = 0;
        if (practice) st = p->practice ? IC_OPEN : IC_AWAY;
        else if (p->region == 0) st = cur->region == 0 ? IC_HERE : (cur->region == 1 || cur->region == 2) ? IC_OPEN : IC_AWAY;
        else {
            if (p->region == cur->region || ((p->region == 1 || p->region == 2) && cur->region == 0))
                st = p->scene == cur->scene ? IC_HERE : visited(p->var) ? IC_OPEN : IC_NEW;
            else st = IC_AWAY;
            mark = visited(p->var);
        }
        m->state[i] = st;
        if (m->has_icon[i]) ap_show_pic(&m->icon[i], st == IC_OPEN || st == IC_HERE || mark ? 1 : 0);
        if (st == IC_HERE) m->here = i;
    }
    if (m->has_ring && m->here >= 0 && m->has_icon[m->here]) {   /* uses_src_mapicon_cpp: centred on the icon */
        int r[4], q[4];
        AnimPlayer *ic = &m->icon[m->here];
        if (ic->step >= 0 && anim_res_step_rect(&ic->r, 0, ic->step, ic->x, ic->y, r) &&
            m->ring.step >= 0 && anim_res_step_rect(&m->ring.r, 0, m->ring.step, 0, 0, q)) {
            m->ring.x = (r[0] + r[2]) / 2 - (q[0] + q[2]) / 2;
            m->ring.y = (r[1] + r[3]) / 2 - (q[1] + q[3]) / 2;
        }
    }
    if (!practice && map_intro) { m->voice = snd_play(14129, 0, 256); map_intro = 0; }
    if (practice) m->voice = snd_play(14130, 0, 256);
}

static void map_draw(MapView *m, uint8_t *fb, const Clip *clip) {
    if (m->has_bg) ap_draw(&m->bg, fb, clip);
    if (m->has_ring && m->here >= 0) ap_draw(&m->ring, fb, clip);
    for (int i = 0; i < NPLACES; i++) if (m->has_icon[i]) ap_draw(&m->icon[i], fb, clip);
    if (m->has_back) ap_draw(&m->back, fb, clip);
    if (m->has_extra) ap_draw(&m->extra, fb, clip);
}

/* what is under (x, y): 0..NPLACES-1 an icon, 100 the back button, 101 the practice map's other button, -1 nothing */
static int map_part(MapView *m, int x, int y) {
    if (m->has_back && ap_hit(&m->back, x, y)) return 100;
    if (m->has_extra && ap_hit(&m->extra, x, y)) return 101;
    for (int i = NPLACES - 1; i >= 0; i--) if (m->has_icon[i] && ap_hit(&m->icon[i], x, y)) return i;
    return -1;
}
static int map_clickable(MapView *m, int part) {
    return part >= 100 || (part >= 0 && (m->state[part] == IC_OPEN || m->state[part] == IC_HERE));
}

/* the script a picked place goes to (callback_of_vtable_OMLink_7; uses_scriptSelected_3 for the practice map) */
static void map_target(MapView *m, int i, char *out, int outsz) {
    const Place *p = &PLACES[i];
    snprintf(out, (size_t)outsz, "%s", p->script);
    if (is_mma(p->scene) && strlen(out) > 5) out[5] = (char)('1' + (m->practice ? 0 : mma_done(p->scene)));
    if (m->practice) {                          /* ws103.mps -> ws103p.mps */
        char *dot = strchr(out, '.');
        if (dot && strlen(out) + 1 < (size_t)outsz) { memmove(dot + 1, dot, strlen(dot) + 1); *dot = 'p'; }
    }
}

/* ================================================================ the LapTrap */
#define NBTN 11
static const short BTN[NBTN] = { 14102, 14104, 20812, 14106, 14107, 14108, 14109, 14110, 14111, 14112, 20811 };
enum { B_QUIT, B_MUSIC_OFF, B_MUSIC_ON, B_MAP, B_CLUB, B_REPORT, B_CREDITS, B_LEVEL, B_SIGNIN, B_CLOSE, B_SETTINGS, B_OUTSIDE = 12 };
enum { PG_MENU, PG_MAP, PG_LEVEL, PG_CLUB, PG_REPORT, PG_CREDITS, PG_SETTINGS };
enum { FIRST_TIME = 0x95E };                    /* PlayerDB +0x992 */

/* the pages' pictures: part 0 is the background, the others are buttons (the report's bars from part 2 on) */
#define NPART 24
typedef struct { AnimPlayer a; int has; } Part;
typedef struct { char s[24]; int x, y; } Line;

typedef struct {
    int z, no_map, page;
    AnimPlayer bg; int has_bg;
    AnimPlayer btn[NBTN]; int has_btn[NBTN], shown[NBTN];
    int pressed;                                /* a button, B_OUTSIDE, a map part (+1000), a page part (+2000), or -1 */
    int open_snd, voice, intro;                 /* +0x1c, +0x20, +0x38 */
    MapView map;
    Obj *level;
    Part part[NPART];
    int sub;                                    /* the credits' page; the club's member page (-1: the club's own) */
    int busy, pending;                          /* a button playing before its action; its action, due on the next tick */
    int set_to, set_snd;                        /* settings: the choice to apply when its sound ends (-1 none) */
    Line line[2 * NPART + 1]; int nlines;       /* the progress report's text */
    uint8_t pal[768];
    void (*event)(void *ctx, const char *ev); void *ctx;
} LapTrap;

static void lt_menu(LapTrap *d) {               /* uses_RAnimation_5 */
    d->page = PG_MENU;
    d->has_bg = ap_load(&d->bg, 14100, AO_COORDS, AO_COORDS) == 0;
    for (int i = 0; i < NBTN; i++) {
        d->has_btn[i] = ap_load(&d->btn[i], (uint32_t)BTN[i], AO_COORDS, AO_COORDS) == 0;
        d->shown[i] = 1;
    }
    d->shown[music_is_off() ? B_MUSIC_OFF : B_MUSIC_ON] = 0;
    if (d->no_map) d->shown[B_MAP] = 0;
}
static void lt_menu_free(LapTrap *d) {
    if (d->has_bg) ap_free(&d->bg);
    for (int i = 0; i < NBTN; i++) if (d->has_btn[i]) ap_free(&d->btn[i]);
    d->has_bg = 0; memset(d->has_btn, 0, sizeof d->has_btn);
}

static void lt_say(LapTrap *d, int wave) { snd_stop(d->voice); d->voice = snd_play((uint32_t)wave, 0, 256); }

/* ================================================================ the pages
 * The ClueFinders Club (page 4, uses_Ss_grp / uses_RAnimation / uses_RAnimation_2, Ss.grp): ASEQ 14122 and six
 * buttons (table 0x503708): 14123..14127 open a member's page 14129..14133 (table 0x503714), whose button 14128
 * comes back; 14134 goes back to the menu. The buttons press like RPButtons, with WAVE 14107.
 * The progress report (page 5, ProgressReport, PR.grp): ASEQ 14103 with the player's name, a row per puzzle (table
 * 0x4f5c4c: record index, x, y, bar ASEQ). A row shows only when there is something to show: its bar (picture n-1
 * of 100 for n% right), "n%" and "right of tries"; rows 6, 13 and 21 count the mini-game's levels done, 20% each.
 * The back button 20844 plays WAVE 14108 and its picture, then goes back.
 * The credits (page 6, uses_vtable_OMLink_120 / _11, CD.grp): three pages (table 0x4f4618: picture, next, previous),
 * back 20807; every button plays WAVE 14113 and its picture first.
 * Settings Information (page 10, uses_vtable_OMLink_117 / 9, Settings.grp): ASEQ 20847, background animations ON
 * 20848 / OFF 20849 (picture 1 = chosen), back 20850. A choice plays WAVE 14118, then takes effect (cursor_SetVisible).
 * The report's text is in Font.dll's bitmap fonts: the name in 0x12e, the rows in 0x12d. */
typedef struct { int idx, x, y; short aseq; } PRow;
static const PRow PR_ROWS[22] = {
    { 0, 440, 43, 14135 },  { 2, 440, 57, 14135 },  { 3, 440, 71, 14135 },  { 4, 440, 85, 14135 },
    { 5, 440, 99, 14135 },  { 1, 440, 113, 14135 }, { 6, 487, 141, 20846 }, { 7, 440, 179, 14136 },
    { 9, 440, 193, 14136 }, { 10, 440, 207, 14136 }, { 11, 440, 221, 14136 }, { 12, 440, 235, 14136 },
    { 8, 440, 249, 14136 }, { 13, 487, 277, 20846 }, { 14, 440, 315, 14137 }, { 15, 440, 329, 14137 },
    { 16, 440, 367, 20845 }, { 18, 440, 381, 20845 }, { 20, 440, 395, 20845 }, { 19, 440, 409, 20845 },
    { 17, 440, 423, 20845 }, { 21, 487, 451, 20846 },
};
static const short CREDITS[3][3] = { { 20802, 20806, 0 }, { 20803, 20806, 20805 }, { 20804, 0, 20805 } };

static void pg_free(LapTrap *d) {
    for (int i = 0; i < NPART; i++) if (d->part[i].has) ap_free(&d->part[i].a);
    memset(d->part, 0, sizeof d->part);
    d->busy = d->pending = -1; d->nlines = 0;
}
static int pg_load(LapTrap *d, int i, int id, int x, int y) {
    d->part[i].has = id > 0 && ap_load(&d->part[i].a, (uint32_t)id, x, y) == 0;
    return d->part[i].has;
}
static void pg_line(LapTrap *d, int x, int y, const char *s) {
    if (d->nlines >= (int)(sizeof d->line / sizeof *d->line)) return;
    Line *l = &d->line[d->nlines++];
    snprintf(l->s, sizeof l->s, "%s", s); l->x = x; l->y = y;
}
/* "%4.4d" with the leading zeros made spaces */
static void fmt4(char *out, int v) {
    char b[16]; snprintf(b, sizeof b, "%4.4d", v);
    for (int i = 0; b[i] == '0'; i++) b[i] = ' ';
    strcpy(out, b);
}

/* how many of a mini-game's five levels are done (uses_font_dll_6) */
static int pr_levels(int idx) {
    int n = 0;
    for (int i = 0; i < 5; i++) {
        if (idx == 6) n += rec_i32(0xD0 + i * 0x32) != 0;
        else if (idx == 13) n += rec_i32(0x1D6 + i * 0x100) != 0;
        else n += rec_i32(0x6F4 + i * 0x7A) != 0;
    }
    return n;
}
static void pr_build(LapTrap *d) {             /* uses_vtable_OMLink_15, uses_font_dll_8 */
    char name[21]; memcpy(name, g_world.rec, 20); name[20] = 0;
    pg_line(d, 203, 8, name);
    for (int r = 0; r < 22; r++) {
        const PRow *w = &PR_ROWS[r];
        char a[16], b[24];
        if (w->idx == 6 || w->idx == 13 || w->idx == 21) {
            int n = pr_levels(w->idx);
            if (!n) continue;
            if (pg_load(d, 2 + r, w->aseq, w->x, w->y)) ap_show_pic(&d->part[2 + r].a, n - 1);
            snprintf(a, sizeof a, "%d%%", n * 20);
            pg_line(d, w->x + 30, w->y, a);
            continue;
        }
        int right = rec_i16(0x6C + w->idx * 4), wrong = rec_i16(0x6E + w->idx * 4), tries = right + wrong;
        volatile float q = 0;                   /* right / tries * 100 in single precision, then truncated */
        if (tries != 0 && right != 0) q = (float)((double)right / (double)(float)tries * 100.0);
        int pct = (int)q;
        if (pct == 0) continue;
        if (pg_load(d, 2 + r, w->aseq, w->x, w->y)) ap_show_pic(&d->part[2 + r].a, pct > 100 ? 99 : pct - 1);
        fmt4(a, pct); strcat(a, "%");
        pg_line(d, w->x + 30, w->y, a);
        fmt4(b, right); strcat(b, " of"); fmt4(b + strlen(b), tries);
        pg_line(d, w->x + 110, w->y, b);
    }
}

static void settings_radios(LapTrap *d) {      /* uses_vtable_OMLink_4 / 5 */
    int off = rec_i16(REC_ANIMS_OFF) != 0;
    if (d->part[2].has) ap_show_pic(&d->part[2].a, off ? 0 : 1);   /* vf150(1): picture 1, the filled dot */
    if (d->part[3].has) ap_show_pic(&d->part[3].a, off ? 1 : 0);
}

static void pg_build(LapTrap *d) {
    pg_free(d);
    switch (d->page) {
    case PG_CLUB:
        grp_open("Ss.grp");
        obj_set_palette_res(14122, 14122);
        if (d->sub < 0) {
            static const short B[6] = { 14123, 14124, 14125, 14126, 14127, 14134 };
            pg_load(d, 0, 14122, AO_COORDS, AO_COORDS);
            for (int i = 0; i < 6; i++) pg_load(d, 1 + i, B[i], AO_COORDS, AO_COORDS);
        } else {
            pg_load(d, 0, 14129 + d->sub, AO_COORDS, AO_COORDS);
            pg_load(d, 1, 14128, AO_COORDS, AO_COORDS);
        }
        break;
    case PG_REPORT:
        obj_set_palette_res(14103, 14103);
        pg_load(d, 0, 14103, AO_COORDS, AO_COORDS);
        pg_load(d, 1, 20844, AO_COORDS, AO_COORDS);
        pr_build(d);
        break;
    case PG_CREDITS:
        obj_set_palette_res(20802, 20802);
        pg_load(d, 0, CREDITS[d->sub][0], AO_COORDS, AO_COORDS);
        pg_load(d, 1, 20807, AO_COORDS, AO_COORDS);
        pg_load(d, 2, CREDITS[d->sub][2], AO_COORDS, AO_COORDS);   /* previous */
        pg_load(d, 3, CREDITS[d->sub][1], AO_COORDS, AO_COORDS);   /* next */
        break;
    case PG_SETTINGS:
        obj_set_palette_res(20847, 20847);
        pg_load(d, 0, 20847, AO_COORDS, AO_COORDS);
        pg_load(d, 1, 20850, AO_COORDS, AO_COORDS);
        pg_load(d, 2, 20848, AO_COORDS, AO_COORDS);
        pg_load(d, 3, 20849, AO_COORDS, AO_COORDS);
        settings_radios(d);
        d->set_to = -1;
        break;
    }
}
static int pg_clickable(LapTrap *d, int i) { return i >= 1 && (d->page != PG_REPORT || i == 1); }
static int pg_part(LapTrap *d, int x, int y) {
    for (int i = NPART - 1; i >= 1; i--) if (d->part[i].has && pg_clickable(d, i) && ap_hit(&d->part[i].a, x, y)) return i;
    return -1;
}

static void lt_back_to_menu(Obj *o);
static void pg_anim_done(void *ctx) {           /* the button's picture has played: act on the next tick */
    LapTrap *d = ((Obj *)ctx)->data;
    d->pending = d->busy; d->busy = -1;
}
static void pg_act(Obj *o, int i) {
    LapTrap *d = o->data;
    if (d->page == PG_CREDITS) {                /* uses_vtable_OMLink_121 / 122, callback_of_vtable_OMLink_2 */
        if (i == 1) { lt_back_to_menu(o); return; }
        d->sub += i == 2 ? -1 : 1;
        if (d->sub < 0) d->sub = 0;
        if (d->sub > 2) d->sub = 2;
        pg_build(d);
    } else if (d->page == PG_REPORT) lt_back_to_menu(o);   /* callback_of_vtable_OMLink_3 */
}
static void pg_click(Obj *o, int i) {
    LapTrap *d = o->data;
    if (d->busy >= 0 || d->pending >= 0) return;
    switch (d->page) {
    case PG_CLUB:                               /* callback_of_RAnimation / _2: uses_RAnimation_11 / 12 */
        if (d->sub >= 0) d->sub = -1;
        else if (i == 6) { lt_back_to_menu(o); return; }
        else d->sub = i - 1;
        pg_build(d);
        break;
    case PG_CREDITS: case PG_REPORT:            /* helper_vtable_OMLink_4, uses_vtable_OMLink_16 */
        lt_say(d, d->page == PG_CREDITS ? 14113 : 14108);
        d->busy = i;
        ap_play(&d->part[i].a, 0, pg_anim_done, o);
        break;
    case PG_SETTINGS:
        if (i == 1) { lt_back_to_menu(o); return; }   /* callback_of_vtable_OMLink */
        snd_stop(d->set_snd);                   /* uses_vtable_OMLink_6 / 7 */
        d->set_snd = snd_play(14118, 0, 256);
        d->set_to = i == 3;
        break;
    }
}
static void pg_tick(Obj *o, uint32_t now) {
    LapTrap *d = o->data;
    for (int i = 0; i < NPART; i++) if (d->part[i].has) ap_tick(&d->part[i].a, now);
    if (d->pending >= 0) { int i = d->pending; d->pending = -1; pg_act(o, i); return; }
    if (d->page == PG_SETTINGS && d->set_to >= 0 && !snd_playing(d->set_snd)) {   /* uses_vtable_OMLink_118 / 119 */
        rec_set_i16(REC_ANIMS_OFF, d->set_to);
        log_msg("laptrap: background animations %s", d->set_to ? "off" : "on");
        d->set_to = -1; d->set_snd = 0;
        settings_radios(d);
    }
}
static void pg_draw(LapTrap *d, uint8_t *fb, const Clip *clip) {
    for (int i = 0; i < NPART; i++) if (d->part[i].has) ap_draw(&d->part[i].a, fb, clip);
    if (!d->nlines) return;
    Font *f = NULL;
    for (int i = 0; i < d->nlines; i++) {
        /* the name in Font.dll's 0x12e (uses_font_dll_7), the rows in 0x12d (uses_font_dll_3..6) */
        Nfnt *nf = nfnt_get(i == 0 ? 0x12e : 0x12d);
        if (nf) { nfnt_draw(nf, fb, SCREEN_W, clip, d->line[i].x, d->line[i].y + nfnt_ascent(nf), d->line[i].s, -1, 10); continue; }
        if (!f) f = ttf_get_system("arial");    /* no Font.dll: a TrueType stand-in */
        if (!f) f = ttf_get("Jackie__");
        if (!f) return;
        int px = i == 0 ? 16 : 14;
        ttf_draw(f, px, fb, SCREEN_W, clip, d->line[i].x, d->line[i].y + ttf_ascent(f, px), d->line[i].s, -1, 10);
    }
}

static void lt_fini(Obj *o) {
    LapTrap *d = o->data;
    pg_free(d);
    snd_stop(d->set_snd);
    lt_menu_free(d);
    map_free(&d->map);
    if (d->level) { Obj *l = d->level; d->level = NULL; obj_delete(l); }
    snd_stop(d->open_snd); snd_stop(d->voice);
    obj_set_palette(d->pal);
}

static void lt_level_event(void *ctx, Obj *child, const char *ev);
static void lt_page(Obj *o, int page) {         /* uses_vtable_OMLink_52 */
    LapTrap *d = o->data;
    lt_menu_free(d);
    d->page = page;
    if (page == PG_MAP) map_build(&d->map, 0);
    else if (page == PG_LEVEL) {
        char a[32]; snprintf(a, sizeof a, "laptrap %d", d->z + 1);
        d->level = obj_new_args("LevelScene", a);
        if (d->level) { d->level->on_event = lt_level_event; d->level->event_ctx = o; }
    } else { d->sub = page == PG_CLUB ? -1 : 0; pg_build(d); }
}
static void lt_back_to_menu(Obj *o) {           /* uses_Ss_grp_3 */
    LapTrap *d = o->data;
    if (d->page >= PG_CLUB) { pg_free(d); snd_stop(d->set_snd); d->set_snd = 0; d->set_to = -1; obj_set_palette_res(14100, 14100); }
    map_free(&d->map);
    if (d->level) { Obj *l = d->level; d->level = NULL; obj_delete(l); }
    lt_menu(d);
}
static void lt_level_event(void *ctx, Obj *child, const char *ev) {
    (void)child;
    if (!strcmp(ev, "goToFirstScene")) lt_back_to_menu((Obj *)ctx);
}

/* the LapTrap goes away, then the scene hears of it (uses_laptrapClosed / uses_goToSignin_2) */
static void lt_leave(Obj *o, const char *ev) {
    LapTrap *d = o->data;
    void (*event)(void *, const char *) = d->event; void *ctx = d->ctx;
    log_msg("laptrap: %s", ev);
    obj_delete(o);
    if (event) event(ctx, ev);
}

/* yes to "quit?": the fade-out movie, then the end (uses_Fadeout_smk: MovieAction Fadeout.smk, no warning, the last
 * frame stays; uses_OMApp_app_Quit when it is done) */
static void lt_fade_done(void *ctx, Obj *a) { (void)ctx; (void)a; obj_quit(); }
static void lt_quit_answer(void *ctx, int answer) {
    (void)ctx;
    if (answer != 1) return;
    Obj *m = obj_new_args("MovieAction", "Fadeout.smk 0 0 500000 1");
    obj_set(m, "restoreScene", 0, NULL, "0");
    obj_set(m, "warnOnInterrupt", 0, NULL, "0");
    action_start(m, NULL, lt_fade_done);
}
static void lt_leave(Obj *o, const char *ev);
static void lt_signin_answer(void *ctx, int answer) {   /* call_vtable_OMLink_6 */
    Obj *o = obj_find_id((int)(intptr_t)ctx);
    if (o && answer == 1) { map_intro = 1; lt_leave(o, "goToSignin"); }   /* part_of_vtable_OMLink_7 */
}

static void lt_button(Obj *o, int b) {          /* uses_vtable_OMLink_55 */
    LapTrap *d = o->data;
    switch (b) {
    case B_QUIT: if (dlg_open(DLG_LT_QUIT, lt_quit_answer, NULL) < 0) obj_quit(); break;
    case B_MUSIC_OFF: music_set_off(1); d->shown[B_MUSIC_OFF] = 0; d->shown[B_MUSIC_ON] = 1; break;
    case B_MUSIC_ON: music_set_off(0); d->shown[B_MUSIC_ON] = 0; d->shown[B_MUSIC_OFF] = 1; break;
    case B_MAP: lt_page(o, PG_MAP); break;
    case B_LEVEL: lt_page(o, PG_LEVEL); break;
    case B_SIGNIN:
        if (dlg_open(DLG_LT_SIGNIN, lt_signin_answer, (void *)(intptr_t)o->id) < 0) lt_signin_answer((void *)(intptr_t)o->id, 1);
        break;
    case B_CLUB: lt_page(o, PG_CLUB); break;
    case B_REPORT: lt_page(o, PG_REPORT); break;
    case B_CREDITS: lt_page(o, PG_CREDITS); break;
    case B_SETTINGS: lt_page(o, PG_SETTINGS); break;
    case B_CLOSE: case B_OUTSIDE: lt_leave(o, "laptrapClosed"); break;
    }
}

static void lt_map_click(Obj *o, int part) {
    LapTrap *d = o->data; MapView *m = &d->map;
    if (part == 100) { snd_stop(m->voice); m->voice = snd_play(14109, 0, 256); m->leaving = 1; return; }   /* uses_vtable_OMLink_30 */
    if (part < 0 || part >= NPLACES) return;
    if (!map_clickable(m, part)) { snd_stop(m->voice); m->voice = snd_play(m->state[part] == IC_AWAY ? 14127 : 14131, 0, 256); return; }
    map_target(m, part, g_map_scene, sizeof g_map_scene);
    g_world.prior_scene = 0;                    /* *DAT_0057041c = 0 */
    snd_stop(m->voice); m->voice = 0;
    log_msg("laptrap: map -> %s", g_map_scene);
    lt_back_to_menu(o);
    if (d->event) d->event(d->ctx, "goToMapScene");   /* the LapTrap stays until the scene goes */
}

static int lt_part(LapTrap *d, int x, int y) {
    if (d->page == PG_MAP) { int p = map_part(&d->map, x, y); return p < 0 ? -1 : 1000 + p; }
    if (d->page >= PG_CLUB) { int p = pg_part(d, x, y); return p < 0 ? -1 : 2000 + p; }
    if (d->page != PG_MENU) return -1;
    for (int i = NBTN - 1; i >= 0; i--) if (d->has_btn[i] && d->shown[i] && ap_hit(&d->btn[i], x, y)) return i;
    if (!d->has_bg || !ap_hit(&d->bg, x, y)) return B_OUTSIDE;
    return -1;
}
static int lt_hit(Obj *o, int x, int y) {       /* modal: it takes every click */
    LapTrap *d = o->data;
    if (d->page == PG_LEVEL) { o->cursor = 0; return 1; }   /* the level panel's buttons are above it */
    int p = lt_part(d, x, y);
    if (d->page == PG_MAP) o->cursor = p >= 1000 && map_clickable(&d->map, p - 1000) ? 1925 : 0;
    else if (d->page >= PG_CLUB) o->cursor = p >= 2000 ? 1925 : 0;
    else o->cursor = 1925;
    return 1;
}
static void lt_mouse(Obj *o, int type, int x, int y) {
    LapTrap *d = o->data;
    if (type == EV_MOUSE_DOWN) {
        d->pressed = lt_part(d, x, y);
        if (d->pressed >= 0 && d->pressed < NBTN) {          /* call_vtable_OMLink_7: the click, and no more introduction */
            d->intro = 0; lt_say(d, 14105);
            ap_show_pic(&d->btn[d->pressed], 1);
        } else if (d->pressed >= 2000 && d->page == PG_CLUB) {   /* an RPButton: pressed, with its click */
            ap_show_pic(&d->part[d->pressed - 2000].a, 1);
            lt_say(d, 14107);
        }
    } else if (type == EV_MOUSE_UP) {
        int p = lt_part(d, x, y), was = d->pressed;
        d->pressed = -1;
        if (was >= 0 && was < NBTN && d->has_btn[was]) ap_show_pic(&d->btn[was], 0);
        if (was >= 2000 && d->page == PG_CLUB && d->part[was - 2000].has) ap_show_pic(&d->part[was - 2000].a, 0);
        if (was < 0 || p != was) return;
        if (was >= 2000) pg_click(o, was - 2000);
        else if (was >= 1000) lt_map_click(o, was - 1000);
        else lt_button(o, was);
    }
}
static void lt_tick(Obj *o, uint32_t now) {
    LapTrap *d = o->data;
    if (d->page >= PG_CLUB) pg_tick(o, now);
    if (d->open_snd && !snd_playing(d->open_snd)) {         /* uses_vtable_OMLink_128 */
        d->open_snd = 0;
        if (d->intro) lt_say(d, 14120);
    }
    if (d->page == PG_MAP && d->map.leaving && !snd_playing(d->map.voice)) lt_back_to_menu(o);   /* callback_of_vtable_OMLink_6 */
}
static void lt_draw(Obj *o, uint8_t *fb, const Clip *clip) {
    LapTrap *d = o->data;
    if (d->page == PG_MAP) { map_draw(&d->map, fb, clip); return; }
    if (d->page == PG_LEVEL) return;
    /* the scene around the LapTrap would show in the LapTrap's palette: black instead */
    for (int y = clip->y0; y < clip->y1; y++) memset(fb + y * SCREEN_W + clip->x0, 0, (size_t)(clip->x1 - clip->x0));
    if (d->page >= PG_CLUB) { pg_draw(d, fb, clip); return; }
    if (d->has_bg) ap_draw(&d->bg, fb, clip);
    for (int i = 0; i < NBTN; i++) if (d->has_btn[i] && d->shown[i]) ap_draw(&d->btn[i], fb, clip);
}
const ObjClass CLS_LapTrap = { "LapTrap", sizeof(LapTrap), NULL, lt_fini, NULL, NULL, NULL, lt_draw, lt_hit, lt_mouse, NULL, lt_tick };

/* uses_settings_grp: no_map for the practice map's LapTrap (param_6) */
Obj *laptrap_open(int z, int no_map, void (*event)(void *ctx, const char *ev), void *ctx) {
    if (!no_map) grp_open("Map.grp");
    grp_open("PR.grp"); grp_open("CD.grp"); grp_open("Settings.grp"); grp_open("LAPTRAP.GRP"); grp_open("Ls.grp");
    Obj *o = obj_new("LapTrap", 0, NULL);
    if (!o) return NULL;
    LapTrap *d = o->data;
    d->z = z; d->no_map = no_map; d->pressed = -1; d->event = event; d->ctx = ctx;
    d->busy = d->pending = d->set_to = -1;
    memcpy(d->pal, obj_palette(), sizeof d->pal);
    obj_set_palette_res(14100, 14100);
    lt_menu(d);
    if (!d->has_bg) { log_msg("laptrap: LAPTRAP.GRP is missing"); obj_delete(o); return NULL; }
    d->intro = rec_i16(FIRST_TIME) == 0 && !g_world.in_practice;
    rec_set_i16(FIRST_TIME, 1);
    d->open_snd = snd_play(14116, 0, 256);
    obj_set_z(o, z);
    o->visible = 1;
    log_msg("laptrap: open");
    return o;
}

/* ================================================================ PracticeMap (Map.mps)
 * script_start: a player who isn't in practice mode yet picks levels first (the level panel, z 10); then the
 * practice map (ASEQ 20814): every place, the practice ones can be picked; 20815 opens a LapTrap without its map
 * (uses_vtable_OMLink_24) whose "goToMapScene" means map.mps again; 20816 (SIGN-IN) fires "goToSignin".
 * A practice place goes to its practice script (ws103p.mps), fires "scriptSelected"; `mapScene` is the script.
 * A mini-game opens its level menu (uses_vtable_OMLink_26, MenuMMA1..3.grp): a button per level (any level can be
 * practised: uses_scriptSelected_2) and one back to the map (uses_vtable_OMLink_124).
 * Not written yet: Ctrl-Q's quit dialog. */
static const struct { short bg, back, btn[5]; const char *script; } MENUS[3] = {   /* 0x4f9372, 0x58 each */
    { 9230, 9236, { 9231, 9232, 9233, 9234, 9235 }, "MMA1-%d.mps" },
    { 13798, 13804, { 13799, 13800, 13801, 13802, 13803 }, "MMA2-%d.mps" },
    { 15029, 15048, { 15030, 15031, 15032, 15033, 15047 }, "MMA3-%d.mps" },
};
typedef struct {
    MapView map; int built;
    Obj *level, *lt;
    int pressed;
    char scene[64];
    int menu;                                   /* the level menu shown: 1..3, 0 none */
    AnimPlayer mbg, mback, mbtn[5]; int has_mbg, has_mback, has_mbtn[5];
} PMap;

static void menu_free(PMap *d) {
    if (d->has_mbg) ap_free(&d->mbg);
    if (d->has_mback) ap_free(&d->mback);
    for (int i = 0; i < 5; i++) if (d->has_mbtn[i]) ap_free(&d->mbtn[i]);
    d->has_mbg = d->has_mback = 0; memset(d->has_mbtn, 0, sizeof d->has_mbtn);
    d->menu = 0;
}
static void menu_open(PMap *d, int m) {
    char g[24]; snprintf(g, sizeof g, "MenuMMA%d.grp", m + 1);
    grp_open(g);
    d->has_mbg = ap_load(&d->mbg, (uint32_t)MENUS[m].bg, AO_COORDS, AO_COORDS) == 0;
    d->has_mback = ap_load(&d->mback, (uint32_t)MENUS[m].back, AO_COORDS, AO_COORDS) == 0;
    for (int i = 0; i < 5; i++) d->has_mbtn[i] = ap_load(&d->mbtn[i], (uint32_t)MENUS[m].btn[i], AO_COORDS, AO_COORDS) == 0;
    if (d->has_mbg) ap_show_pic(&d->mbg, 0);
    if (d->has_mback) ap_show_pic(&d->mback, 0);
    for (int i = 0; i < 5; i++) if (d->has_mbtn[i]) ap_show_pic(&d->mbtn[i], 0);
    obj_set_palette_res((uint32_t)MENUS[m].bg, (uint32_t)MENUS[m].bg);
    d->menu = m + 1;
    log_msg("PracticeMap: level menu %d", m + 1);
}
static int menu_part(PMap *d, int x, int y) {   /* 0..4 a level, 5 back, -1 nothing */
    for (int i = 0; i < 5; i++) if (d->has_mbtn[i] && ap_hit(&d->mbtn[i], x, y)) return i;
    if (d->has_mback && ap_hit(&d->mback, x, y)) return 5;
    return -1;
}

static void pm_build(Obj *o) {
    PMap *d = o->data;
    obj_set_palette_res(20814, 20814);
    obj_set_backdrop(NULL, 0, 0, 0, 0);
    map_build(&d->map, 1);
    d->built = 1;
}
static void pm_level_event(void *ctx, Obj *child, const char *ev) {
    Obj *o = ctx; PMap *d = o->data; (void)child;
    if (strcmp(ev, "goToFirstScene")) return;
    if (d->level) { Obj *l = d->level; d->level = NULL; obj_delete(l); }   /* uses_script_start_3 */
    pm_build(o);
}
static void pm_lt_event(void *ctx, const char *ev) {
    Obj *o = ctx; PMap *d = o->data;
    if (!strcmp(ev, "goToMapScene")) {          /* uses_scriptSelected: map.mps */
        snprintf(d->scene, sizeof d->scene, "map.mps");
        if (d->lt) { Obj *l = d->lt; d->lt = NULL; obj_delete(l); }
        obj_fire(o, "scriptSelected");
        return;
    }
    d->lt = NULL;                               /* it has gone */
    if (!strcmp(ev, "goToSignin")) obj_fire(o, "goToSignin");
    else pm_build(o);                           /* laptrapClosed: back to the map (its palette) */
}
static int pm_play(Obj *o, const char *m, int argc, const char **argv, int sync) {
    PMap *d = o->data; (void)argc; (void)argv; (void)sync;
    if (!str_ieq(m, "start")) return 0;
    o->visible = 1;
    obj_set_z(o, 0);
    grp_open("Map.grp");
    if (!g_world.in_practice) {                 /* script_start */
        g_world.in_practice = 1;
        obj_set_backdrop(NULL, 0, 0, 0, 0);
        d->level = obj_new_args("LevelScene", "");
        if (d->level) { d->level->on_event = pm_level_event; d->level->event_ctx = o; }
    } else pm_build(o);
    return -1;
}
static int pm_get(Obj *o, const char *p, int argc, const char **argv, char *out, int outsz) {
    PMap *d = o->data; (void)argc; (void)argv;
    if (str_ieq(p, "mapScene")) { snprintf(out, (size_t)outsz, "%s", d->scene); return 1; }
    return 0;
}
static void pm_fini(Obj *o) {
    PMap *d = o->data;
    map_free(&d->map);
    menu_free(d);
    if (d->level) { Obj *l = d->level; d->level = NULL; obj_delete(l); }
    if (d->lt) { Obj *l = d->lt; d->lt = NULL; obj_delete(l); }
}
static int pm_hit(Obj *o, int x, int y) {
    PMap *d = o->data;
    if (d->menu) { o->cursor = menu_part(d, x, y) >= 0 ? 1925 : 1924; return 1; }
    if (!d->built || d->lt) return 0;
    int p = map_part(&d->map, x, y);
    o->cursor = p >= 0 && map_clickable(&d->map, p) ? 1925 : 1924;   /* the screen's cursor 0x784 */
    return 1;
}
static void pm_mouse(Obj *o, int type, int x, int y) {
    PMap *d = o->data;
    if (d->menu) {
        int q = menu_part(d, x, y);
        if (type == EV_MOUSE_DOWN) { d->pressed = q; if (q >= 0 && q < 5) ap_show_pic(&d->mbtn[q], 1); else if (q == 5) ap_show_pic(&d->mback, 1); return; }
        if (type != EV_MOUSE_UP) return;
        int was = d->pressed; d->pressed = -1;
        for (int i = 0; i < 5; i++) if (d->has_mbtn[i]) ap_show_pic(&d->mbtn[i], 0);
        if (d->has_mback) ap_show_pic(&d->mback, 0);
        if (q != was || q < 0) return;
        snd_play(14109, 0, 256);
        if (q == 5) { menu_free(d); pm_build(o); return; }
        snprintf(d->scene, sizeof d->scene, MENUS[d->menu - 1].script, q + 1);
        log_msg("PracticeMap: -> %s", d->scene);
        menu_free(d);
        obj_fire(o, "scriptSelected");
        return;
    }
    if (type == EV_MOUSE_DOWN) { d->pressed = map_part(&d->map, x, y); return; }
    if (type != EV_MOUSE_UP) return;
    int p = map_part(&d->map, x, y), was = d->pressed;
    d->pressed = -1;
    if (p != was || p < 0) return;
    if (p == 100) {                             /* the LapTrap */
        snd_play(14109, 0, 256);
        map_free(&d->map); d->built = 0;
        d->lt = laptrap_open(20, 1, pm_lt_event, o);
        if (!d->lt) pm_build(o);
        return;
    }
    if (p == 101) {                             /* sign in (uses_vtable_OMLink_25 -> uses_goToSignin) */
        snd_play(14109, 0, 256);
        map_free(&d->map); d->built = 0;
        obj_fire(o, "goToSignin");
        return;
    }
    if (!map_clickable(&d->map, p)) return;
    if (is_mma(PLACES[p].scene)) {              /* uses_scriptSelected_3 -> uses_vtable_OMLink_26 */
        snd_play(14109, 0, 256);
        map_free(&d->map); d->built = 0;
        menu_open(d, PLACES[p].scene == MMA1_SCENE ? 0 : PLACES[p].scene == MMA2_SCENE ? 1 : 2);
        return;
    }
    map_target(&d->map, p, d->scene, sizeof d->scene);
    log_msg("PracticeMap: -> %s", d->scene);
    map_free(&d->map); d->built = 0;
    obj_fire(o, "scriptSelected");
}
static void pm_draw(Obj *o, uint8_t *fb, const Clip *clip) {
    PMap *d = o->data;
    if (d->menu) {
        if (d->has_mbg) ap_draw(&d->mbg, fb, clip);
        for (int i = 0; i < 5; i++) if (d->has_mbtn[i]) ap_draw(&d->mbtn[i], fb, clip);
        if (d->has_mback) ap_draw(&d->mback, fb, clip);
        return;
    }
    if (d->built) map_draw(&d->map, fb, clip);
}
const ObjClass CLS_PracticeMap = { "PracticeMap", sizeof(PMap), NULL, pm_fini, NULL, pm_get, pm_play, pm_draw, pm_hit, pm_mouse, NULL, NULL };
