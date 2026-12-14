/* Script classes used by the sign-in screen and the shared UI:
 * RPButton, RText, RSelList, RKbdInp, RAlarm, SndPlyr, RBackgroundSound, RSound, PData, RWorldPort,
 * RPreData, DlgBox. Rebuilt from the classes' script methods in 3rdadv32.exe.c (RSelList from script_addChar,
 * script_deleteChar, ... field for field; RPButton from its mouse handlers vf43-45). */
#include "obj.h"
#include "mps.h"
#include "ttf.h"
#include "snd.h"
#include "world.h"
#include "platform.h"
#include "common.h"
#include "dialog.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

static int is(const char *a, const char *b) { return str_ieq(a, b); }
static void fill_rect(uint8_t *fb, const Clip *c, int x0, int y0, int x1, int y1, uint8_t col) {
    if (x0 < c->x0) x0 = c->x0;
    if (y0 < c->y0) y0 = c->y0;
    if (x1 > c->x1) x1 = c->x1;
    if (y1 > c->y1) y1 = c->y1;
    for (int y = y0; y < y1; y++) if (x1 > x0) memset(fb + y * SCREEN_W + x0, col, (size_t)(x1 - x0));
}
static void out_int(char *out, int outsz, int v) { snprintf(out, (size_t)outsz, "%d", v); }

/* ================================================================ RPButton <x> <y> <aseq id>
 * The sequence's first three picture steps are the states: up, pressed (often one pixel down-right) and disabled
 * (the level picker's 2-picture buttons use their second picture, the highlighted one, for the disabled = chosen level).
 * Events: "pressed" on mouse down, "hit" on mouse up over the button. Cursor 1925 over it (field 0x19f = 0x785). */
typedef struct { AnimRes a; int x, y, enabled, down, inside; } Button;

/* the n-th step that shows a picture; past the last one, the last one */
static int step_with_cel(AnimRes *a, int n) {
    if (!a->ok || !a->a.nseqs) return -1;
    AseqSeq *s = &a->a.seqs[0];
    int found = -1;
    for (int i = 0; i < s->nsteps; i++) if (s->steps[i].cel >= 0) { found = i; if (n-- == 0) return i; }
    return found;
}
static int button_init(Obj *o, int argc, const char **argv) {
    Button *d = o->data;
    int x = arg_int(argc, argv, 0, AO_COORDS), y = arg_int(argc, argv, 1, AO_COORDS);
    if (anim_res_load(&d->a, (uint32_t)arg_int(argc, argv, 2, 0)) != 0) return -1;
    AseqSeq *s = d->a.a.nseqs ? &d->a.a.seqs[0] : NULL;
    d->x = x == AO_COORDS && s ? s->rx : x;
    d->y = y == AO_COORDS && s ? s->ry : y;
    d->enabled = 1;
    o->visible = 1;
    o->cursor = 1925;
    return 0;
}
static void button_fini(Obj *o) { anim_res_free(&((Button *)o->data)->a); }
static int button_step(Button *d) { return step_with_cel(&d->a, !d->enabled ? 2 : d->down && d->inside ? 1 : 0); }
static int button_hit(Obj *o, int x, int y) {
    Button *d = o->data; int r[4];
    if (!d->enabled || !anim_res_step_rect(&d->a, 0, step_with_cel(&d->a, 0), d->x, d->y, r)) return 0;
    return x >= r[0] && x < r[2] && y >= r[1] && y < r[3];
}
static void button_mouse(Obj *o, int type, int x, int y) {
    Button *d = o->data;
    d->inside = button_hit(o, x, y);
    if (type == EV_MOUSE_DOWN) { d->down = 1; obj_fire(o, "pressed"); }
    else if (type == EV_MOUSE_UP) { d->down = 0; if (d->inside && d->enabled) obj_fire(o, "hit"); }
}
static void button_draw(Obj *o, uint8_t *fb, const Clip *clip) { Button *d = o->data; anim_res_draw_step(&d->a, fb, clip, 0, button_step(d), d->x, d->y); }
static int button_set(Obj *o, const char *p, int argc, const char **argv, const char *v) {
    Button *d = o->data; (void)argc; (void)argv;
    if (is(p, "enabled")) { d->enabled = atoi(v) != 0; if (!d->enabled) d->down = 0; return 1; }
    if (is(p, "cursor")) { o->cursor = atoi(v); return 1; }
    return 0;
}
static int button_get(Obj *o, const char *p, int argc, const char **argv, char *out, int outsz) {
    Button *d = o->data; (void)argc; (void)argv;
    if (is(p, "enabled")) { out_int(out, outsz, d->enabled); return 1; }
    return 0;
}
static int button_play(Obj *o, const char *m, int argc, const char **argv, int sync) {
    (void)argc; (void)argv; (void)sync;
    if (is(m, "show")) { o->visible = 1; return -1; }
    if (is(m, "hide")) { o->visible = 0; return -1; }
    return 0;
}
const ObjClass CLS_RPButton = { "RPButton", sizeof(Button), button_init, button_fini, button_set, button_get, button_play, button_draw, button_hit, button_mouse, NULL, NULL };

/* ================================================================ RText x1 y1 x2 y2 color size "text" type style ...
 * Drawn left-aligned, baseline at y1 + the font's ascent (RText::vf62 -> canvas_DrawText). */
typedef struct { int x1, y1, x2, y2, color, size; char text[256]; Font *font; } Text;

static int text_init(Obj *o, int argc, const char **argv) {
    Text *d = o->data;
    d->x1 = arg_int(argc, argv, 0, 0); d->y1 = arg_int(argc, argv, 1, 0);
    d->x2 = arg_int(argc, argv, 2, SCREEN_W); d->y2 = arg_int(argc, argv, 3, SCREEN_H);
    d->color = arg_int(argc, argv, 4, 0); d->size = arg_int(argc, argv, 5, 12);
    snprintf(d->text, sizeof d->text, "%s", arg_str(argc, argv, 6, ""));
    d->font = ttf_get("Jackie__");
    return 0;
}
static int text_play(Obj *o, const char *m, int argc, const char **argv, int sync) {
    Text *d = o->data; (void)sync;
    if (is(m, "setFont")) { Font *f = ttf_get(arg_str(argc, argv, 1, arg_str(argc, argv, 0, ""))); if (f) d->font = f; return -1; }
    if (is(m, "show")) { o->visible = 1; return -1; }
    if (is(m, "hide")) { o->visible = 0; return -1; }
    return 0;
}
static int text_set(Obj *o, const char *p, int argc, const char **argv, const char *v) {
    Text *d = o->data; (void)argc; (void)argv;
    if (is(p, "text")) { snprintf(d->text, sizeof d->text, "%s", v); return 1; }
    if (is(p, "color") || is(p, "textColor")) { d->color = atoi(v); return 1; }
    if (is(p, "textSize") || is(p, "size")) { d->size = atoi(v); return 1; }
    return 0;
}
static void text_draw(Obj *o, uint8_t *fb, const Clip *clip) {
    Text *d = o->data;
    Clip c = { d->x1 > clip->x0 ? d->x1 : clip->x0, clip->y0, clip->x1, clip->y1 };
    ttf_draw(d->font, d->size, fb, SCREEN_W, &c, d->x1, d->y1 + ttf_ascent(d->font, d->size), d->text, -1, (uint8_t)d->color);
}
const ObjClass CLS_RText = { "RText", sizeof(Text), text_init, NULL, text_set, NULL, text_play, text_draw, NULL, NULL, NULL, NULL };

/* ================================================================ RSelList x y w h
 * The player-name list. Fields follow the original (offsets in RSelList):
 *   mode (0xf2): 0 browsing, 1 typed text matches an entry, 2 typing a name not in the list, 3 new entry started
 *   valid (0xf6), notify (0xfa), sel (0xfe), top (0x102), count (0x10a), lines (0x10e), typed (0x116), entries (0x127) */
#define SL_MAX 99
#define SL_LEN 17
typedef struct {
    int x, y, w, h;
    int mode, valid, notify, sel, top, count, lines, lineh;
    char typed[SL_LEN], deleted[SL_LEN];
    char e[SL_MAX + 1][SL_LEN];
    Font *font; int size;
    int bg, hibg, normal, matched, selected;
    uint32_t last_click; int last_row;
} SelList;

static void sl_metrics(SelList *d) { d->lineh = ttf_line_height(d->font, d->size); if (d->lineh < 1) d->lineh = 1; }
static void sl_center(SelList *d) {                    /* the original's "scroll so sel is in the middle" */
    d->top = d->sel - d->lines / 2;
    if (d->count - d->lines < d->top) d->top = d->count - d->lines;
    if (d->top < 0) d->top = 0;
}
static void sl_keep_visible(SelList *d) { if (d->sel < d->top || d->top + d->lines <= d->sel || d->count - d->lines < d->top) sl_center(d); }

static int sl_init(Obj *o, int argc, const char **argv) {
    SelList *d = o->data;
    d->x = arg_int(argc, argv, 0, 0); d->y = arg_int(argc, argv, 1, 0); d->w = arg_int(argc, argv, 2, 100); d->h = arg_int(argc, argv, 3, 50);
    d->lines = 3; d->size = 12; d->font = ttf_get("Dado____");
    d->bg = -1; d->hibg = 18; d->normal = 10; d->matched = 39; d->selected = 41;
    d->last_row = -1;
    sl_metrics(d);
    o->visible = 1;
    return 0;
}

static void sl_add_entry(Obj *o, const char *name) {         /* script_addListEntry: sorted insert */
    SelList *d = o->data;
    if (d->count >= SL_MAX) { obj_fire(o, "listFull"); return; }
    int i = 0;
    while (i < d->count && strcmp(d->e[i], name) < 0) i++;
    for (int k = d->count; k > i; k--) memcpy(d->e[k], d->e[k - 1], SL_LEN);
    snprintf(d->e[i], SL_LEN, "%s", name);
    d->count++;
    if (d->mode == 0) d->valid = 1;
}

static void sl_add_char(Obj *o, const char *arg) {           /* script_addChar */
    SelList *d = o->data;
    size_t len = strlen(d->typed);
    if (len == 16 || !arg[0]) return;
    char c = arg[0];
    if (c == ' ' && (len == 0 || d->typed[len - 1] == ' ')) return;
    if (isalpha((unsigned char)c)) c = (char)(len == 0 || d->typed[len - 1] == ' ' ? toupper((unsigned char)c) : tolower((unsigned char)c));
    d->typed[len] = c; d->typed[len + 1] = 0;
    if (d->mode < 2) {
        int i, cmp = 1;
        for (i = 0; i < d->count; i++) { cmp = strncmp(d->e[i], d->typed, strlen(d->typed)); if (cmp >= 0) break; }
        if (d->count < 1 || cmp != 0) {
            if (d->count < SL_MAX) {
                d->mode = 2; d->sel = i;
                for (int k = d->count; k > d->sel; k--) memcpy(d->e[k], d->e[k - 1], SL_LEN);
                d->count++;
                memcpy(d->e[d->sel], d->typed, SL_LEN);
            } else { d->typed[strlen(d->typed) - 1] = 0; obj_fire(o, "listFull"); }
        } else { d->mode = 1; d->sel = i; }
        if (d->sel < d->top || d->top + d->lines <= d->sel) sl_center(d);
        d->valid = 1;
    } else if (d->mode == 2) memcpy(d->e[d->sel], d->typed, SL_LEN);
    else if (d->mode == 3) {
        memcpy(d->e[d->sel], d->typed, SL_LEN);
        int i = 0;
        while (i < d->count && (i == d->sel || strcmp(d->e[i], d->typed))) i++;
        d->valid = i == d->count;
    }
}

static void sl_remove_sel(SelList *d) {
    for (int i = d->sel; i < d->count - 1; i++) memcpy(d->e[i], d->e[i + 1], SL_LEN);
    d->count--;
}

static void sl_delete_char(SelList *d) {                     /* script_deleteChar */
    size_t len = strlen(d->typed);
    if (len) d->typed[len - 1] = 0;
    if (d->mode == 1) {
        if (!d->typed[0]) d->mode = 0;
        else {
            for (d->sel = 0; d->sel < d->count; d->sel++) if (!strncmp(d->e[d->sel], d->typed, strlen(d->typed))) break;
            if (d->sel < d->top || d->top + d->lines <= d->sel) sl_center(d);
            d->valid = d->count >= 1;
        }
    } else if (d->mode == 2) {
        if (!d->typed[0]) { d->mode = 0; sl_remove_sel(d); d->top = 0; d->sel = 0; d->valid = d->count >= 1; }
        else {
            int i;
            for (i = 0; i < d->count; i++) if (i != d->sel && !strncmp(d->e[i], d->typed, strlen(d->typed))) break;
            if (i < d->count) {
                d->mode = 1;
                sl_remove_sel(d);
                if (d->sel < i) i--;
                d->sel = i;
                sl_keep_visible(d);
            } else memcpy(d->e[d->sel], d->typed, SL_LEN);
            d->valid = 1;
        }
    } else if (d->mode == 3) {
        if (!d->typed[0]) {
            d->mode = 0; sl_remove_sel(d);
            if (d->sel == d->count && d->count > 0) d->sel--;
            sl_keep_visible(d);
            d->valid = d->count >= 1;
        } else {
            memcpy(d->e[d->sel], d->typed, SL_LEN);
            int i = 0;
            while (i < d->count && (i == d->sel || strcmp(d->e[i], d->typed))) i++;
            d->valid = i == d->count;
        }
    }
}

static void sl_delete_entry(SelList *d) {                    /* script_deleteEntry */
    if (!d->count) return;
    if (d->mode == 0 || d->mode == 1) { memcpy(d->deleted, d->e[d->sel], SL_LEN); d->notify = 1; } else d->notify = 0;
    sl_remove_sel(d);
    d->mode = 0;
    if (d->sel == d->count && d->count > 0) d->sel--;
    sl_keep_visible(d);
    d->typed[0] = 0;
    d->valid = d->count >= 1;
}

static void sl_start_new(Obj *o) {                           /* script_startNewEntry */
    SelList *d = o->data;
    if (d->mode == 0 || d->mode == 1) {
        if (d->count >= SL_MAX) { obj_fire(o, "listFull"); return; }
        if (d->mode == 0) {
            d->mode = 3; d->sel = 0;
            for (int k = d->count; k > 0; k--) memcpy(d->e[k], d->e[k - 1], SL_LEN);
            d->count++;
            d->e[0][0] = 0;
            d->top = 0; d->valid = 0;
        } else {
            d->mode = 3;
            d->valid = strcmp(d->e[d->sel], d->typed) != 0;
            for (int k = d->count; k > d->sel; k--) memcpy(d->e[k], d->e[k - 1], SL_LEN);
            d->count++;
            memcpy(d->e[d->sel], d->typed, SL_LEN);
        }
    } else if (d->mode == 2) d->mode = 3;
}

static void sl_move(SelList *d, int dir) {                   /* moveHighlightUp / Down */
    if (d->mode != 0) return;
    if (dir > 0 && d->sel < d->count - 1) { d->sel++; if (d->top + d->lines == d->sel) sl_center(d); }
    else if (dir < 0 && d->sel > 0) { d->sel--; if (d->sel < d->top) sl_center(d); }
    else return;
    d->typed[0] = 0;
}

static int sl_play(Obj *o, const char *m, int argc, const char **argv, int sync) {
    SelList *d = o->data; (void)sync;
    if (is(m, "setFont")) { Font *f = ttf_get(arg_str(argc, argv, 1, arg_str(argc, argv, 0, ""))); if (f) d->font = f; sl_metrics(d); return -1; }
    if (is(m, "addListEntry")) { sl_add_entry(o, arg_str(argc, argv, 0, "")); return -1; }
    if (is(m, "addChar")) { sl_add_char(o, arg_str(argc, argv, 0, "")); return -1; }
    if (is(m, "deleteChar")) { sl_delete_char(d); return -1; }
    if (is(m, "deleteEntry")) { sl_delete_entry(d); return -1; }
    if (is(m, "startNewEntry")) { sl_start_new(o); return -1; }
    if (is(m, "moveHighlightDown")) { sl_move(d, 1); return -1; }
    if (is(m, "moveHighlightUp")) { sl_move(d, -1); return -1; }
    if (is(m, "scrollListLineDown")) { if (d->top + d->lines < d->count) d->top++; return -1; }
    if (is(m, "scrollListLineUp")) { if (d->top > 0) d->top--; return -1; }
    if (is(m, "scrollListPageDown")) { d->top += d->lines; if (d->top > d->count - d->lines) d->top = d->count - d->lines; if (d->top < 0) d->top = 0; return -1; }
    if (is(m, "scrollListPageUp")) { d->top -= d->lines; if (d->top < 0) d->top = 0; return -1; }
    if (is(m, "show")) { o->visible = 1; return -1; }
    if (is(m, "hide")) { o->visible = 0; return -1; }
    return 0;
}

static int sl_set(Obj *o, const char *p, int argc, const char **argv, const char *v) {
    SelList *d = o->data; (void)argc; (void)argv;
    int n = atoi(v);
    if (is(p, "textSize")) { if (n > 0) { d->size = n; sl_metrics(d); } return 1; }
    if (is(p, "listBackgroundColor")) { d->bg = n; return 1; }
    if (is(p, "highlightedBackgroundColor")) { d->hibg = n; return 1; }
    if (is(p, "normalTextColor")) { d->normal = n; return 1; }
    if (is(p, "matchedTextColor")) { d->matched = n; return 1; }
    if (is(p, "selectedTextColor")) { d->selected = n; return 1; }
    if (is(p, "visibleLines")) { if (n > 0) d->lines = n; return 1; }
    if (is(p, "currentEntry")) {                         /* script_currentEntry (set) */
        if (d->mode != 0) return 1;
        for (d->sel = 0; d->sel < d->count; d->sel++) if (!strncmp(d->e[d->sel], v, strlen(v))) break;
        if (d->sel == d->count) d->sel = 0; else sl_center(d);
        return 1;
    }
    return 0;
}

static int sl_get(Obj *o, const char *p, int argc, const char **argv, char *out, int outsz) {
    SelList *d = o->data; (void)argc; (void)argv;
    if (is(p, "listIsFull")) out_int(out, outsz, d->count == SL_MAX);
    else if (is(p, "entryIsValid")) out_int(out, outsz, d->valid);
    else if (is(p, "entryIsNew")) out_int(out, outsz, d->mode == 2 || d->mode == 3);
    else if (is(p, "canAddChar")) out_int(out, outsz, strlen(d->typed) < 16);
    else if (is(p, "canDeleteChar")) out_int(out, outsz, d->mode == 3 || d->typed[0]);
    else if (is(p, "canMoveHighlightDown")) out_int(out, outsz, d->mode == 0 && d->sel < d->count - 1);
    else if (is(p, "canScrollListDown")) out_int(out, outsz, d->top + d->lines < d->count);
    else if (is(p, "notifyDeleted")) out_int(out, outsz, d->notify);
    else if (is(p, "deletedEntry")) snprintf(out, (size_t)outsz, "%s", d->deleted);
    else if (is(p, "currentEntry")) snprintf(out, (size_t)outsz, "%s", d->valid ? d->e[d->sel] : "");
    else if (is(p, "visibleLines")) out_int(out, outsz, d->lines);
    else if (is(p, "listBackgroundColor")) out_int(out, outsz, d->bg);
    else return 0;
    return 1;
}

static int sl_hit(Obj *o, int x, int y) { SelList *d = o->data; return x >= d->x && x < d->x + d->w && y >= d->y && y < d->y + d->h; }
static void sl_mouse(Obj *o, int type, int x, int y) {       /* InvokeMouseDownLink / InvokeDblClickLink */
    SelList *d = o->data; (void)x;
    if (type != EV_MOUSE_DOWN || (d->mode != 0 && d->mode != 1)) return;
    int row = (y - d->y) / d->lineh;
    if (row >= d->lines || row >= d->count) return;
    if (row == d->last_row && obj_now - d->last_click < 500) { obj_fire(o, "entrySelected"); d->last_row = -1; return; }
    d->last_row = row; d->last_click = obj_now;
    d->mode = 0; d->sel = row + d->top; d->typed[0] = 0;
    d->valid = 1;
}
static void sl_draw(Obj *o, uint8_t *fb, const Clip *clip) {
    SelList *d = o->data;
    Clip c = { d->x, d->y, d->x + d->w, d->y + d->h };
    if (c.x0 < clip->x0) c.x0 = clip->x0;
    if (c.y0 < clip->y0) c.y0 = clip->y0;
    if (c.x1 > clip->x1) c.x1 = clip->x1;
    if (c.y1 > clip->y1) c.y1 = clip->y1;
    if (d->bg >= 0) fill_rect(fb, &c, d->x, d->y, d->x + d->w, d->y + d->h, (uint8_t)d->bg);
    int asc = ttf_ascent(d->font, d->size);
    for (int r = 0; r < d->lines && d->top + r < d->count; r++) {
        int i = d->top + r, y = d->y + r * d->lineh, x = d->x + 2;
        int is_sel = i == d->sel && (d->valid || d->mode == 3);
        if (is_sel) fill_rect(fb, &c, d->x, y, d->x + d->w, y + d->lineh, (uint8_t)d->hibg);
        const char *t = d->e[i];
        if (is_sel && d->mode == 1) {                        /* typed part in the "matched" colour */
            int n = (int)strlen(d->typed);
            ttf_draw(d->font, d->size, fb, SCREEN_W, &c, x, y + asc, t, n, (uint8_t)d->matched);
            ttf_draw(d->font, d->size, fb, SCREEN_W, &c, x + ttf_text_width(d->font, d->size, t, n), y + asc, t + n, -1, (uint8_t)d->selected);
        } else ttf_draw(d->font, d->size, fb, SCREEN_W, &c, x, y + asc, t, -1, (uint8_t)(is_sel ? d->selected : d->normal));
        if (is_sel && d->mode >= 2 && (obj_now / 500) % 2 == 0) {   /* text cursor while typing a new name */
            int cx = x + ttf_text_width(d->font, d->size, t, -1) + 1;
            fill_rect(fb, &c, cx, y + 2, cx + 1, y + d->lineh - 2, (uint8_t)d->selected);
        }
    }
}
const ObjClass CLS_RSelList = { "RSelList", sizeof(SelList), sl_init, NULL, sl_set, sl_get, sl_play, sl_draw, sl_hit, sl_mouse, NULL, NULL };

/* ================================================================ RKbdInp: "keyPressed", get key */
typedef struct { char key[32]; } Kbd;
static void kbd_key(Obj *o, const char *n) { Kbd *d = o->data; snprintf(d->key, sizeof d->key, "%s", n); obj_fire(o, "keyPressed"); }
static int kbd_get(Obj *o, const char *p, int argc, const char **argv, char *out, int outsz) {
    (void)argc; (void)argv;
    if (is(p, "key")) { snprintf(out, (size_t)outsz, "%s", ((Kbd *)o->data)->key); return 1; }
    return 0;
}
const ObjClass CLS_RKbdInp = { "RKbdInp", sizeof(Kbd), NULL, NULL, NULL, kbd_get, NULL, NULL, NULL, NULL, kbd_key, NULL };

/* ================================================================ RAlarm <seconds>: start, stop, "finished" */
typedef struct { double secs; int running; uint32_t due; } Alarm;
static int alarm_init(Obj *o, int argc, const char **argv) { ((Alarm *)o->data)->secs = atof(arg_str(argc, argv, 0, "0")); return 0; }
static int alarm_set(Obj *o, const char *p, int argc, const char **argv, const char *v) {
    (void)argc; (void)argv;
    if (is(p, "time")) { ((Alarm *)o->data)->secs = atof(v); return 1; }
    return 0;
}
static int alarm_get(Obj *o, const char *p, int argc, const char **argv, char *out, int outsz) {
    Alarm *d = o->data; (void)argc; (void)argv;
    if (is(p, "time")) { snprintf(out, (size_t)outsz, "%g", d->secs); return 1; }
    if (is(p, "running")) { out_int(out, outsz, d->running); return 1; }
    return 0;
}
static int alarm_play(Obj *o, const char *m, int argc, const char **argv, int sync) {
    Alarm *d = o->data; (void)argc; (void)argv; (void)sync;
    if (is(m, "start")) { d->running = 1; d->due = obj_now + (uint32_t)(d->secs * 1000.0); return -1; }
    if (is(m, "stop")) { d->running = 0; return -1; }
    return 0;
}
static void alarm_tick(Obj *o, uint32_t now) {
    Alarm *d = o->data;
    if (d->running && (int32_t)(now - d->due) >= 0) { d->running = 0; obj_fire(o, "finished"); }
}
const ObjClass CLS_RAlarm = { "RAlarm", sizeof(Alarm), alarm_init, NULL, alarm_set, alarm_get, alarm_play, NULL, NULL, NULL, NULL, alarm_tick };

/* ================================================================ sounds */
typedef struct { int id, handle, loop, waiting; } Snd;

static int sndplyr_play(Obj *o, const char *m, int argc, const char **argv, int sync) {
    Snd *d = o->data;
    if (is(m, "playSound")) {
        snd_stop(d->handle);
        d->handle = snd_play((uint32_t)arg_int(argc, argv, 0, 0), 0, 256);
        if (sync && d->handle) { d->waiting = 1; return 1; }
        return -1;
    }
    if (is(m, "stop") || is(m, "stopSound")) { snd_stop(d->handle); d->handle = 0; return -1; }
    return 0;
}
static void snd_obj_tick(Obj *o, uint32_t now) {
    Snd *d = o->data; (void)now;
    if (d->waiting && !snd_playing(d->handle)) { d->waiting = 0; obj_sync_done(o); }
}
static void snd_obj_fini(Obj *o) { Snd *d = o->data; snd_stop(d->handle); if (d->waiting) obj_sync_done(o); }
static int sndplyr_get(Obj *o, const char *p, int argc, const char **argv, char *out, int outsz) {
    (void)argc; (void)argv;
    if (is(p, "playing") || is(p, "isPlaying")) { out_int(out, outsz, snd_playing(((Snd *)o->data)->handle)); return 1; }
    return 0;
}
const ObjClass CLS_SndPlyr = { "SndPlyr", sizeof(Snd), NULL, snd_obj_fini, NULL, sndplyr_get, sndplyr_play, NULL, NULL, NULL, NULL, snd_obj_tick };

/* RBackgroundSound <id>: start loops it, stop ends it. RSound <id>: play / start once.
 * The LapTrap's music button turns background sound off and on for the whole game (DAT_00501748; the sound playing
 * now is DAT_00501740): while it is off, start only remembers the sound. */
static int snd_id_init(Obj *o, int argc, const char **argv) { ((Snd *)o->data)->id = arg_int(argc, argv, 0, 0); return 0; }
static int music_off; static int music_obj;     /* the RBackgroundSound started last (its id) */
int music_is_off(void) { return music_off; }
void music_set_off(int off) {
    music_off = off;
    Obj *o = obj_find_id(music_obj);
    if (!o) return;
    Snd *d = o->data;
    if (off) { snd_stop(d->handle); d->handle = 0; }
    else if (d->loop && !d->handle) d->handle = snd_play((uint32_t)d->id, 1, 256);
}
/* uses_Background_Sound_id_not_found_d_2(0): the background sound playing now stops */
void music_stop_current(void) {
    Obj *o = obj_find_id(music_obj);
    if (!o) return;
    Snd *d = o->data;
    snd_stop(d->handle); d->handle = 0; d->loop = 0;
}
static int bgsnd_play(Obj *o, const char *m, int argc, const char **argv, int sync) {
    Snd *d = o->data; (void)argc; (void)argv; (void)sync;
    if (is(m, "start") || is(m, "play")) {
        snd_stop(d->handle); d->handle = 0;
        d->loop = 1; music_obj = o->id;         /* loop: started, and not stopped since */
        if (!music_off) d->handle = snd_play((uint32_t)d->id, 1, 256);
        return -1;
    }
    if (is(m, "stop")) { snd_stop(d->handle); d->handle = 0; d->loop = 0; return -1; }
    /* pause / resume (around a movie or a dialog): the loop stops and starts again, still the background sound */
    if (is(m, "pause")) { snd_stop(d->handle); d->handle = 0; return -1; }
    if (is(m, "resume")) { if (d->loop && !d->handle && !music_off) d->handle = snd_play((uint32_t)d->id, 1, 256); return -1; }
    return 0;
}
const ObjClass CLS_RBackgroundSound = { "RBackgroundSound", sizeof(Snd), snd_id_init, snd_obj_fini, NULL, sndplyr_get, bgsnd_play, NULL, NULL, NULL, NULL, NULL };

static int rsound_play(Obj *o, const char *m, int argc, const char **argv, int sync) {
    Snd *d = o->data; (void)argc; (void)argv;
    if (is(m, "start") || is(m, "play") || is(m, "default")) {
        snd_stop(d->handle);
        d->handle = snd_play((uint32_t)d->id, 0, 256);
        if (sync && d->handle) { d->waiting = 1; return 1; }
        return -1;
    }
    if (is(m, "stop")) { snd_stop(d->handle); d->handle = 0; return -1; }
    return 0;
}
const ObjClass CLS_RSound = { "RSound", sizeof(Snd), snd_id_init, snd_obj_fini, NULL, sndplyr_get, rsound_play, NULL, NULL, NULL, NULL, snd_obj_tick };

/* ================================================================ PData and RWorldPort (world.c) */
static int pdata_init(Obj *o, int argc, const char **argv) { (void)o; (void)argc; (void)argv; world_reset_iter(); return 0; }
static int world_obj_get(Obj *o, const char *p, int argc, const char **argv, char *out, int outsz) { (void)o; return world_get(p, argc, argv, out, outsz); }
/* inPraticeMode (sic): one worksheet script (5405) sets this misspelt name; the original has no such property, so it does nothing */
static int world_obj_set(Obj *o, const char *p, int argc, const char **argv, const char *v) { (void)o; if (is(p, "inPraticeMode")) return 1; return world_set(p, argc, argv, v); }
static int pdata_play(Obj *o, const char *m, int argc, const char **argv, int sync) {
    (void)o; (void)sync;
    if (is(m, "SetPlayer")) { world_set_player(arg_str(argc, argv, 0, "")); return -1; }
    if (is(m, "DeletePlayer")) { world_delete_player(arg_str(argc, argv, 0, "")); return -1; }
    if (is(m, "WriteCurPData")) { world_write(); return -1; }
    return 0;
}
const ObjClass CLS_PData = { "PData", 0, pdata_init, NULL, world_obj_set, world_obj_get, pdata_play, NULL, NULL, NULL, NULL, NULL };
const ObjClass CLS_RWorldPort = { "RWorldPort", 0, NULL, NULL, world_obj_set, world_obj_get, NULL, NULL, NULL, NULL, NULL, NULL };

/* ================================================================ RPreData <file>
 * The pre-assessment program (PreAssess) leaves CF3PLS.TXT with suggested levels for a new player.
 * Its format (predata.c, uses_src_predata_c_2): up to 50 text lines "<area> <level>". areaLevel <n> is line n's level,
 * or 0 if that line is missing or its area is 0 (uses_src_predata_c_4); the file is read on the first ask. */
typedef struct { char path[1100]; int exists, loaded; int area[50], level[50]; } PreData;
static void pre_load(PreData *d) {
    d->loaded = 1;
    memset(d->area, 0, sizeof d->area); memset(d->level, 0, sizeof d->level);
    FILE *f = fopen(d->path, "rb");
    if (!f) return;
    char line[64];
    for (int i = 0; i < 50 && fgets(line, sizeof line, f); i++) {
        char *sp = strchr(line, ' ');
        d->area[i] = atoi(line);
        d->level[i] = sp ? atoi(sp + 1) : 0;
    }
    fclose(f);
}
extern char g_save_dir[1024];
static int pre_init(Obj *o, int argc, const char **argv) {
    PreData *d = o->data;
    snprintf(d->path, sizeof d->path, "%s/%s", g_save_dir, arg_str(argc, argv, 0, "CF3PLS.TXT"));
    return 0;
}
static int pre_play(Obj *o, const char *m, int argc, const char **argv, int sync) {
    PreData *d = o->data; (void)argc; (void)argv; (void)sync;
    if (is(m, "checkFile")) { FILE *f = fopen(d->path, "rb"); d->exists = f != NULL; if (f) fclose(f); return -1; }
    if (is(m, "cutFile")) { if (d->exists) remove(d->path); d->exists = 0; return -1; }
    return 0;
}
static int pre_get(Obj *o, const char *p, int argc, const char **argv, char *out, int outsz) {
    PreData *d = o->data;
    if (is(p, "fileExists")) { out_int(out, outsz, d->exists); return 1; }
    if (is(p, "areaLevel")) {
        if (!d->loaded) pre_load(d);
        int n = arg_int(argc, argv, 0, 0);
        out_int(out, outsz, n >= 1 && n <= 50 && d->area[n - 1] ? d->level[n - 1] : 0);
        return 1;
    }
    return 0;
}
const ObjClass CLS_RPreData = { "RPreData", sizeof(PreData), pre_init, NULL, NULL, pre_get, pre_play, NULL, NULL, NULL, NULL, NULL };

/* ================================================================ DlgBox <id>
 * Shows dialog <id> (DlgBox::ctor_or_dtor -> uses_Arial_2); the script waits, then RESULT is the button pressed
 * (uses_mps_SetResultValue: 1 = Yes / OK, 2 = No). Without the exe's dialogs it answers "no" (RESULT 0), the safe
 * choice for everything SIGNIN.MPS asks (delete a player, discard results). */
static void dlgbox_answer(void *ctx, int answer) { (void)ctx; sym_set_result_int(answer); }
static int dlg_init(Obj *o, int argc, const char **argv) {
    (void)o;
    int id = arg_int(argc, argv, 0, 0);
    if (dlg_open(id, dlgbox_answer, NULL) < 0) {
        log_msg("DlgBox %d: can't be shown; answering no", id);
        sym_set_result_int(0);
    }
    return 0;
}
const ObjClass CLS_DlgBox = { "DlgBox", 0, dlg_init, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL };
