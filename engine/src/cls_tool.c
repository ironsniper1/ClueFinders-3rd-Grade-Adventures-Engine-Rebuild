/* Treasures and the backpack toolkit (rscene.cpp, tool.cpp, toolkit.cpp in 3rdadv32.exe).
 *
 * A treasure is a Tool on the scene (RScene +0x10b): a pile of one tool type with a count, dropped by
 * `scene dropTreasure` (when the scene starts, for what the player left there) or by a TreasureAction (a puzzle's
 * reward). The player drags it to the toolkit character (Joni: setToolkitCharacter), whose light animation
 * (setToolkitLightAnim) shows while it is carried (uses_Anim_name_not_found_5 / callback_of_vtable_OMLink_37).
 * Dropped on her, or on the open toolkit, the tools go into the toolkit and the scene fires "toolTaken"
 * (uses_toolTaken); dropped anywhere else the pile goes back. `scene treasuresShowing` is what is left.
 *
 * The toolkit (Toolkit, RScene +0x107; `toggleToolkit <z> <pouch>`): its art is Toolkit.grp. Opening loads group
 * 10300 and plays WAVE 10421, then shows the pouch's background (10301..10304), the four pouch tabs
 * (10305..10308) and the pouch's tools, each with its count when it has more than one (uses_RCHotSpot_4,
 * uses_I_H_F_G_J). A tab switches pouches (WAVE 10422, uses_RAnimation_17). The hot spot at the bottom middle
 * closes it: the pouch's closing animation (10309, 10315..10317, group 10310 + pouch) with WAVE 10423
 * (uses_RAnimation_9), then it goes away.
 * The counts of the 22 tool types are the player's (record +0x3C, PlayerDB +0x70), written back when the toolkit
 * closes; in practice mode every count is 6 and nothing is kept (Toolkit::ctor_or_dtor / vf0).
 * Tools are taken out of the toolkit only in the mini-games (their scenes set a drop target); not here yet. */
#include "animplay.h"
#include "world.h"
#include "snd.h"
#include "grp.h"
#include "ttf.h"
#include "platform.h"
#include "common.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void char_hold_anim(Obj *o, int id, int on);
int char_rect(Obj *o, int r[4]);
Obj *scene_obj(void);

#define NTYPES 22
#define REC_TOOLS 0x3C

/* the toolkit's tables (0x557e58 ...) */
static const short BG[4] = { 10301, 10302, 10303, 10304 };          /* the open toolkit, per pouch */
static const short CLOSE_ANIM[4] = { 10309, 10315, 10316, 10317 };  /* closing, per pouch (group 10310 + pouch) */
static const short TAB[4] = { 10305, 10306, 10307, 10308 };
static const short NTOOLS[4] = { 5, 5, 5, 7 };
static const short TOOL_ANIM[4][7] = {
    { 10313, 10312, 10310, 10311, 10314, 0, 0 }, { 10327, 10326, 10324, 10325, 10328, 0, 0 },
    { 10333, 10332, 10330, 10331, 10334, 0, 0 }, { 10318, 10329, 10319, 10320, 10321, 10322, 10323 } };
static const short TOOL_TYPE[4][7] = {
    { 0, 1, 2, 3, 4, -1, -1 }, { 5, 6, 7, 8, 9, -1, -1 }, { 10, 11, 12, 13, 14, -1, -1 }, { 15, 16, 17, 18, 19, 20, 21 } };
static const short TOOL_POS[4][7][2] = {
    { { 58, 36 }, { 150, 36 }, { 104, 76 }, { 58, 116 }, { 150, 116 } },
    { { 58, 34 }, { 166, 34 }, { 112, 65 }, { 58, 96 }, { 166, 96 } },
    { { 58, 38 }, { 92, 38 }, { 126, 38 }, { 160, 38 }, { 194, 38 } },
    { { 120, 64 }, { 136, 64 }, { 62, 40 }, { 166, 36 }, { 66, 112 }, { 120, 124 }, { 178, 118 } } };
static const short BADGE_X[NTYPES] = { 4, 4, 4, 4, 4, 8, 8, 8, 8, 8, 0, 0, 0, 0, 0, 0, 0, 8, 2, 10, 6, 8 };   /* 0x557238 */
static const short BADGE_Y[NTYPES] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 2, 2, 2, 2, 0, 0, 0, 0, 0, 0, 0 };   /* 0x557264 */
enum { WAVE_OPEN = 10421, WAVE_POUCH = 10422, WAVE_CLOSE = 10423, WAVE_TAKEN = 10424, WAVE_ADDED = 10425 };

static int is(const char *a, const char *b) { return str_ieq(a, b); }
static void toolkit_grp(void) { grp_open("Toolkit.grp"); }
static int rects_meet(const int a[4], const int b[4]) { return a[0] < b[2] && b[0] < a[2] && a[1] < b[3] && b[1] < a[3]; }
static int pic_rect(AnimPlayer *p, int r[4]) { return p->step >= 0 && anim_res_step_rect(&p->r, 0, p->step, p->x, p->y, r); }

/* the count's text: black (the original's zeroed text colour), right-aligned at the picture's bottom right,
 * moved out by the tool type's badge offset (Tool::ctor_or_dtor, Tool::vf62) */
static void draw_count(uint8_t *fb, const Clip *clip, int type, const int r[4], int count) {
    static Font *f; static Nfnt *nf; static int black = -1, tried;
    if (!tried) { tried = 1; nf = nfnt_get(302); }   /* Tool's font (DAT_00557290): Font.dll's bitmap font 0x12e */
    if (!nf && !f) f = ttf_get("Dinkb___");
    if (!nf && !f) f = ttf_get("Jackie__");
    if (!nf && !f) return;
    const uint8_t *pal = obj_palette();
    if (pal) {                                  /* the darkest colour of the scene's palette */
        int best = 1 << 30;
        for (int i = 0; i < 256; i++) { int s = pal[3 * i] + pal[3 * i + 1] + pal[3 * i + 2]; if (s < best) { best = s; black = i; } }
    }
    char t[12]; snprintf(t, sizeof t, "%d", count);
    int px = 14, bx = type >= 0 && type < NTYPES ? BADGE_X[type] : 0, by = type >= 0 && type < NTYPES ? BADGE_Y[type] : 0;
    int w = nf ? nfnt_text_width(nf, t, -1) : ttf_text_width(f, px, t, -1);
    int x = r[2] + bx + 9 - 9 - w, y = r[3] + by + 9 - 9;
    if (nf) nfnt_draw(nf, fb, SCREEN_W, clip, x, y, t, -1, (uint8_t)(black < 0 ? 0 : black));
    else ttf_draw(f, px, fb, SCREEN_W, clip, x, y, t, -1, (uint8_t)(black < 0 ? 0 : black));
}

/* ---- the player's tools */
static short practice_counts[NTYPES];
static int count_of(int type) {
    if (type < 0 || type >= NTYPES) return 0;
    return g_world.in_practice ? practice_counts[type] : rec_i16(REC_TOOLS + 2 * type);
}
static void add_count(int type, int n) {
    if (type < 0 || type >= NTYPES) return;
    if (g_world.in_practice) practice_counts[type] = (short)(practice_counts[type] + n);
    else rec_set_i16(REC_TOOLS + 2 * type, rec_i16(REC_TOOLS + 2 * type) + n);
}

/* ================================================================ the scene's toolkit hooks */
static struct {
    int ch, light, hotspot; Obj *treasure, *kit;
    /* a mini-game that takes tools out of the toolkit (MMA1Scene::vf15): a tool dragged out of the open toolkit
     * and let go outside it is offered to drop(); 1 = used, and one fewer is left */
    int (*drop)(void *ctx, int type, int x, int y); void *drop_ctx;
} S;
void scene_tool_drop_hook(int (*fn)(void *ctx, int type, int x, int y), void *ctx) { S.drop = fn; S.drop_ctx = ctx; }
int scene_tool_count(int type);
void scene_toolkit_close(void);
void scene_toolkit_open_now(int z, int pouch);

static Obj *kit_open(int z, int pouch);
static void kit_close(Obj *kit);
static void kit_added(Obj *kit, int type, int n);
static int kit_rect(Obj *kit, int r[4]);

/* ================================================================ Tool: a treasure pile on the scene */
typedef struct {
    AnimPlayer p; int ok;
    int type, count, sfx, z;
    int hx, hy, dragging, gx, gy;
} Tool;

static void tool_fini(Obj *o) { Tool *d = o->data; if (d->ok) ap_free(&d->p); if (S.treasure == o) S.treasure = NULL; }
static void tool_draw(Obj *o, uint8_t *fb, const Clip *clip) {
    Tool *d = o->data; int r[4];
    if (!d->ok || d->count < 1) return;
    ap_draw(&d->p, fb, clip);
    if (!d->dragging && d->count > 1 && pic_rect(&d->p, r)) draw_count(fb, clip, d->type, r, d->count);
}
static int tool_hit(Obj *o, int x, int y) { Tool *d = o->data; return d->ok && d->count > 0 && ap_hit(&d->p, x, y); }

static void tool_taken(Obj *o) {                /* uses_toolTaken */
    Tool *d = o->data; int r[4], k[4];
    int have = pic_rect(&d->p, r);
    Obj *ch = obj_find_id(S.ch);
    int on_kit = have && S.kit && kit_rect(S.kit, k) && rects_meet(r, k);
    int on_char = have && !on_kit && ch && char_rect(ch, k) && rects_meet(r, k);
    if (ch && S.light) char_hold_anim(ch, S.light, 0);
    if (!on_kit && !on_char) {                  /* back where it was */
        d->p.x = d->hx; d->p.y = d->hy; obj_set_z(o, d->z);
        return;
    }
    int type = d->type, n = d->count;
    log_msg("toolkit: took %d of tool %d", n, type);
    add_count(type, n);
    if (S.kit) kit_added(S.kit, type, n);
    else { toolkit_grp(); snd_play(WAVE_TAKEN, 0, 256); if (!g_world.in_practice) world_write(); }
    S.treasure = NULL;
    o->visible = 0; d->count = 0;
    obj_delete(o);
    Obj *scene = scene_obj();
    if (scene) obj_fire(scene, "toolTaken");
}

static void tool_mouse(Obj *o, int type, int x, int y) {
    Tool *d = o->data;
    if (type == EV_MOUSE_DOWN) {
        if (!d->ok || d->count < 1) return;
        d->dragging = 1; d->gx = x - d->p.x; d->gy = y - d->p.y;
        obj_set_z(o, 1000);
        if (d->sfx > 0) snd_play((uint32_t)d->sfx, 0, 256);
        Obj *ch = obj_find_id(S.ch);
        if (ch && S.light) char_hold_anim(ch, S.light, 1);
    } else if (type == EV_MOUSE_MOVE && d->dragging) {
        d->p.x = x - d->gx; d->p.y = y - d->gy;
    } else if (type == EV_MOUSE_UP && d->dragging) {
        d->p.x = x - d->gx; d->p.y = y - d->gy;
        d->dragging = 0;
        obj_clone(o);                           /* tool_taken may delete it */
        tool_taken(o);
        obj_delete(o);
    }
}
const ObjClass CLS_Tool = { "Tool", sizeof(Tool), NULL, tool_fini, NULL, NULL, NULL, tool_draw, tool_hit, tool_mouse, NULL, NULL };

/* scene dropTreasure <aseq> <type> <x> <y> <z> <count> <sfx> (uses_vtable_OMLink_102) */
void scene_drop_treasure(int aseq, int type, int x, int y, int z, int count, int sfx) {
    if (count < 1) count = 1;
    if (S.treasure) {
        Tool *d = S.treasure->data;
        if (d->type == type) d->count += count;
        return;
    }
    if (x < 0 && y < 0) x = y = AO_COORDS;
    Obj *o = obj_new("Tool", 0, NULL);
    if (!o) return;
    Tool *d = o->data;
    d->ok = ap_load(&d->p, (uint32_t)aseq, x, y) == 0;
    if (!d->ok) { log_msg("toolkit: treasure ASEQ %d not found", aseq); obj_delete(o); return; }
    d->type = type; d->count = count; d->sfx = sfx; d->z = z;
    d->hx = d->p.x; d->hy = d->p.y;
    obj_set_z(o, z);
    o->visible = 1;
    S.treasure = o;
}
int scene_treasures_showing(void) { return S.treasure ? ((Tool *)S.treasure->data)->count : 0; }

void scene_toolkit_set(const char *what, int argc, const char **argv) {
    if (is(what, "setToolkitCharacter")) { Obj *c = obj_by_name(arg_str(argc, argv, 0, "")); S.ch = c ? c->id : 0; }
    else if (is(what, "setToolkitLightAnim")) S.light = arg_int(argc, argv, 0, 0);
    else if (is(what, "setToolkitHotspot")) { Obj *h = obj_by_name(arg_str(argc, argv, 0, "")); S.hotspot = h ? h->id : 0; }
}
/* toggleToolkit / openToolkit / closeToolkit (script_toggleToolkit, uses_vtable_OMLink_101, call_vtable_OMLink_13) */
void scene_toolkit(int open, int z, int pouch) {
    if (S.kit) { if (open != 1) kit_close(S.kit); return; }
    if (open == 0 || !scene_click_allowed()) return;
    S.kit = kit_open(z, pouch);
}
int scene_tool_count(int type) { return count_of(type); }
void scene_toolkit_close(void) { if (S.kit) kit_close(S.kit); }
void scene_toolkit_open_now(int z, int pouch) { if (!S.kit) S.kit = kit_open(z, pouch); }   /* from a queued action */
void scene_tools_end(void) { memset(&S, 0, sizeof S); }   /* the scene goes away (its objects go with the script's) */

/* ================================================================ Toolkit */
typedef struct {
    int pouch, z;
    int phase;                                  /* 0 open, 1 closing */
    AnimPlayer bg; int has_bg;
    AnimPlayer tab[4]; int has_tab[4];
    AnimPlayer tool[7]; int has_tool[7];
    AnimPlayer closing; int has_closing;
    int r[4];                                   /* the toolkit's rectangle (the background's, less 22 at the bottom) */
    int close_r[4];
    int pressed;                                /* -1 none, 0..3 a tab, 4 the close spot */
    int drag, gx, gy, hx, hy;                   /* drag-out: the tool slot + 1 being dragged, its grab point, home */
} Kit;

static void kit_free_parts(Kit *d) {
    if (d->has_bg) ap_free(&d->bg);
    for (int i = 0; i < 4; i++) if (d->has_tab[i]) ap_free(&d->tab[i]);
    for (int i = 0; i < 7; i++) if (d->has_tool[i]) ap_free(&d->tool[i]);
    memset(d->has_tab, 0, sizeof d->has_tab); memset(d->has_tool, 0, sizeof d->has_tool); d->has_bg = 0;
}
static void kit_fini(Obj *o) {
    Kit *d = o->data;
    kit_free_parts(d);
    if (d->has_closing) ap_free(&d->closing);
    if (S.kit == o) S.kit = NULL;
    if (!g_world.in_practice) world_write();    /* Toolkit::vf0 writes the player file */
}

static void kit_tools(Kit *d) {                 /* uses_I_H_F_G_J: the pouch's tools */
    for (int i = 0; i < 7; i++) if (d->has_tool[i]) { ap_free(&d->tool[i]); d->has_tool[i] = 0; }
    for (int i = 0; i < NTOOLS[d->pouch]; i++)
        d->has_tool[i] = ap_load(&d->tool[i], (uint32_t)TOOL_ANIM[d->pouch][i],
                                 d->r[0] + TOOL_POS[d->pouch][i][0], d->r[1] + TOOL_POS[d->pouch][i][1]) == 0;
}
static void kit_show_pouch(Kit *d, int pouch) {
    if (pouch < 0 || pouch > 3) pouch = 0;
    d->pouch = pouch;
    if (d->has_bg) ap_free(&d->bg);
    d->has_bg = ap_load(&d->bg, (uint32_t)BG[pouch], AO_COORDS, AO_COORDS) == 0;
    int b[4] = { 0, 0, SCREEN_W, SCREEN_H };
    if (d->has_bg) pic_rect(&d->bg, b);
    d->r[0] = b[0]; d->r[1] = b[1]; d->r[2] = b[2]; d->r[3] = b[3] - 22;
    /* the close spot: the bottom 30 pixels of the background, 12 wide in the middle */
    int inset = (b[2] - b[0] - 12) / 2;
    d->close_r[0] = b[0] + inset; d->close_r[2] = b[2] - inset; d->close_r[1] = b[3] - 30; d->close_r[3] = b[3];
    for (int i = 0; i < 4; i++) if (d->has_tab[i]) ap_show_pic(&d->tab[i], i == pouch ? 1 : 0);
    kit_tools(d);
}

static Obj *kit_open(int z, int pouch) {
    toolkit_grp();
    if (g_world.in_practice) for (int i = 0; i < NTYPES; i++) practice_counts[i] = 6;
    Obj *o = obj_new("Toolkit", 0, NULL);
    if (!o) return NULL;
    Kit *d = o->data;
    d->z = z; d->pressed = -1;
    for (int i = 0; i < 4; i++) d->has_tab[i] = ap_load(&d->tab[i], (uint32_t)TAB[i], AO_COORDS, AO_COORDS) == 0;
    kit_show_pouch(d, pouch);
    if (!d->has_bg) { log_msg("toolkit: Toolkit.grp is missing"); obj_delete(o); return NULL; }
    obj_set_z(o, z);
    o->visible = 1;
    snd_play(WAVE_OPEN, 0, 256);
    log_msg("toolkit: open (pouch %d)", d->pouch);
    return o;
}
static void kit_closed(void *ctx) {             /* the closing animation is over: ToolkitCloseTask */
    Obj *o = ctx;
    if (S.kit == o) S.kit = NULL;
    log_msg("toolkit: closed");
    obj_delete(o);
}
static void kit_close(Obj *o) {                 /* uses_RAnimation_9 */
    Kit *d = o->data;
    if (d->phase) return;
    d->phase = 1;
    int x = d->r[0], y = d->r[1];
    kit_free_parts(d);
    d->has_closing = ap_load(&d->closing, (uint32_t)CLOSE_ANIM[d->pouch], x, y) == 0;
    snd_play(WAVE_CLOSE, 0, 256);
    if (d->has_closing) ap_play(&d->closing, 0, kit_closed, o);
    else kit_closed(o);
}
static void kit_added(Obj *o, int type, int n) { /* uses_I_H_F_G_J_2 */
    Kit *d = o->data; (void)n;
    if (d->phase) { snd_play(WAVE_TAKEN, 0, 256); return; }
    snd_play(WAVE_ADDED, 0, 256);
    for (int p = 0; p < 4; p++)
        for (int i = 0; i < NTOOLS[p]; i++)
            if (TOOL_TYPE[p][i] == type && p != d->pouch) { kit_show_pouch(d, p); return; }
}
static int kit_rect(Obj *o, int r[4]) { Kit *d = o->data; if (d->phase) return 0; memcpy(r, d->r, sizeof d->r); return 1; }

static void kit_draw(Obj *o, uint8_t *fb, const Clip *clip) {
    Kit *d = o->data; int r[4];
    if (d->phase) { if (d->has_closing) ap_draw(&d->closing, fb, clip); return; }
    if (d->has_bg) ap_draw(&d->bg, fb, clip);
    for (int i = 0; i < 4; i++) if (d->has_tab[i]) ap_draw(&d->tab[i], fb, clip);
    for (int i = 0; i < NTOOLS[d->pouch]; i++) {
        int c = count_of(TOOL_TYPE[d->pouch][i]);
        if (!d->has_tool[i] || c < 1) continue;
        if (d->drag == i + 1) continue;
        ap_draw(&d->tool[i], fb, clip);
        if (c > 1 && pic_rect(&d->tool[i], r)) draw_count(fb, clip, TOOL_TYPE[d->pouch][i], r, c);
    }
    if (d->drag) ap_draw(&d->tool[d->drag - 1], fb, clip);   /* the one being dragged, on top */
}
static int kit_tool_at(Kit *d, int x, int y) {
    for (int i = NTOOLS[d->pouch] - 1; i >= 0; i--)
        if (d->has_tool[i] && count_of(TOOL_TYPE[d->pouch][i]) > 0 && ap_hit(&d->tool[i], x, y)) return i;
    return -1;
}
static int in_rect(const int r[4], int x, int y) { return x >= r[0] && x < r[2] && y >= r[1] && y < r[3]; }
static int kit_part(Kit *d, int x, int y) {
    for (int i = 0; i < 4; i++) if (d->has_tab[i] && ap_hit(&d->tab[i], x, y)) return i;
    if (in_rect(d->close_r, x, y)) return 4;
    return -1;
}
static int kit_hit(Obj *o, int x, int y) {
    Kit *d = o->data;
    if (d->phase) return 0;
    return kit_part(d, x, y) >= 0 || (d->has_bg && ap_hit(&d->bg, x, y));
}
static void kit_mouse(Obj *o, int type, int x, int y) {
    Kit *d = o->data;
    if (d->phase) return;
    if (d->drag) {                              /* a tool being dragged out */
        AnimPlayer *p = &d->tool[d->drag - 1];
        p->x = x - d->gx; p->y = y - d->gy;
        if (type != EV_MOUSE_UP) return;
        int i = d->drag - 1, t = TOOL_TYPE[d->pouch][i];
        d->drag = 0;
        p->x = d->hx; p->y = d->hy;
        if (!in_rect(d->r, x, y) && S.drop && count_of(t) > 0) {
            obj_clone(o);
            if (S.drop(S.drop_ctx, t, x, y)) { add_count(t, -1); if (!g_world.in_practice) world_write(); }
            obj_delete(o);
        }
        return;
    }
    if (type == EV_MOUSE_DOWN) {
        d->pressed = kit_part(d, x, y);
        int i = d->pressed < 0 && S.drop ? kit_tool_at(d, x, y) : -1;
        if (i >= 0) { d->drag = i + 1; d->hx = d->tool[i].x; d->hy = d->tool[i].y; d->gx = x - d->hx; d->gy = y - d->hy; }
    } else if (type == EV_MOUSE_UP) {
        int part = kit_part(d, x, y);
        if (part >= 0 && part == d->pressed) {
            if (part == 4) kit_close(o);
            else if (part != d->pouch) { snd_play(WAVE_POUCH, 0, 256); kit_show_pouch(d, part); }
        }
        d->pressed = -1;
    }
}
static void kit_tick(Obj *o, uint32_t now) { Kit *d = o->data; if (d->phase && d->has_closing) ap_tick(&d->closing, now); }
const ObjClass CLS_Toolkit = { "Toolkit", sizeof(Kit), NULL, kit_fini, NULL, NULL, NULL, kit_draw, kit_hit, kit_mouse, NULL, kit_tick };

/* ================================================================ TreasureAction <aseq> <type> <x> <y> <z> <sfx> */
typedef struct { int aseq, type, x, y, z, sfx, done; } TreasAct;
static int ta_init(Obj *o, int argc, const char **argv) {
    TreasAct *d = o->data;
    d->aseq = arg_int(argc, argv, 0, 0); d->type = arg_int(argc, argv, 1, 0);
    d->x = arg_int(argc, argv, 2, -1); d->y = arg_int(argc, argv, 3, -1);
    d->z = arg_int(argc, argv, 4, 0); d->sfx = arg_int(argc, argv, 5, 0);
    return 0;
}
static void ta_apply(Obj *o) {
    TreasAct *d = o->data;
    if (d->done) return;
    d->done = 1;
    scene_drop_treasure(d->aseq, d->type, d->x, d->y, d->z, 1, d->sfx);
}
static void ta_start(Obj *o) { ta_apply(o); action_finish(o); }
static const ActionOps TA_OPS = { ta_start, ta_apply, NULL };
const ObjClass CLS_TreasureAction = { "TreasureAction", sizeof(TreasAct), ta_init, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &TA_OPS };
