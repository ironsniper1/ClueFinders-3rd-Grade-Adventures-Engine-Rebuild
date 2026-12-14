/* In-game dialogs (see dialog.h). Rebuilt from 3rdadv32.exe.c:
 *   uses_Arial_2       which kind of dialog: with a callback (every one the game asks), the in-game one
 *   uses_DIALOG        the DIALOG template: made a real (hidden) window to measure it, then centred in the game
 *   uses_Arial         OMTrinketDialog: pauses every sound, disables the game's windows, stops the scripts
 *                      (part_of_Arial), the Arial font, then one trinket per control (uses_button)
 *   uses_button        "button" -> RTButton (its id is the answer), "static" with SS_BITMAP -> RTBitmap
 *   OMTrinketDialog::vf62 / RTButton::vf62   the grey 3D frames
 *   OMTrinketDialog::vf42  a key that matches a button's & letter presses it
 *   uses_snd_ResumeAll     the end: answer in DAT_004e7154, sounds and scripts go on, the callback, delete
 * The original measures the template with Windows (MS Sans Serif 8: dialog base units 6 x 13 at 96 dpi); here the
 * same arithmetic is done directly (MapDialogRect: MulDiv(x, 6, 4), MulDiv(y, 13, 8)). The bitmaps carry their own
 * colours; like GDI on an 8-bit screen they are drawn with the nearest colours of the current palette. */
#include "dialog.h"
#include "common.h"
#include "ttf.h"
#include "snd.h"
#include "platform.h"
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- the exe's resources */
static char exe_path[1300];
static uint8_t *exe; static size_t exe_size; static int exe_tried;

void dlg_set_exe(const char *p) { snprintf(exe_path, sizeof exe_path, "%s", p ? p : ""); }

static uint32_t rd32(uint32_t o) { return o + 4 <= exe_size ? le32(exe + o) : 0; }
static uint16_t rd16(uint32_t o) { return o + 2 <= exe_size ? le16(exe + o) : 0; }

static int load_exe(void) {
    if (exe) return 1;
    if (exe_tried) return 0;
    exe_tried = 1;
    if (!exe_path[0]) { log_msg("dialog: no 3rdadv32.exe found: dialogs can't be shown"); return 0; }
    exe = read_file(exe_path, &exe_size);
    if (!exe) log_msg("dialog: can't read %s", exe_path);
    return exe != NULL;
}

static uint32_t rva_to_off(uint32_t rva) {
    uint32_t pe = rd32(0x3c);
    if (pe + 24 > exe_size || memcmp(exe + pe, "PE\0\0", 4)) return 0;
    uint32_t nsec = rd16(pe + 6), sec = pe + 24 + rd16(pe + 20);
    for (uint32_t i = 0; i < nsec; i++) {
        uint32_t s = sec + 40 * i, va = rd32(s + 12), vs = rd32(s + 8), rs = rd32(s + 16), raw = rd32(s + 20);
        uint32_t sz = vs > rs ? vs : rs;
        if (rva >= va && rva < va + sz) return raw + (rva - va);
    }
    return 0;
}

/* an entry of a resource directory with a numeric id: its offset field, or 0 */
static uint32_t dir_find(uint32_t dir, uint32_t id) {
    uint32_t n = (uint32_t)rd16(dir + 12) + rd16(dir + 14);
    for (uint32_t i = 0; i < n; i++) {
        uint32_t e = dir + 16 + 8 * i;
        if (rd32(e) == id) return rd32(e + 4);
    }
    return 0;
}

/* resource type/id, first language */
static const uint8_t *find_res(uint32_t type, uint32_t id, uint32_t *size) {
    if (!load_exe()) return NULL;
    uint32_t pe = rd32(0x3c), opt = pe + 24;
    uint32_t dd = opt + (rd16(opt) == 0x20b ? 112 : 96);
    uint32_t root = rva_to_off(rd32(dd + 2 * 8));
    if (!root) return NULL;
    uint32_t t = dir_find(root, type);
    if (!(t & 0x80000000u)) return NULL;
    uint32_t n = dir_find(root + (t & 0x7fffffffu), id);
    if (!(n & 0x80000000u)) return NULL;
    uint32_t langs = root + (n & 0x7fffffffu);
    if (!rd16(langs + 12) && !rd16(langs + 14)) return NULL;
    uint32_t leaf = rd32(langs + 20);
    if (leaf & 0x80000000u) return NULL;
    uint32_t off = rva_to_off(rd32(root + leaf)), sz = rd32(root + leaf + 4);
    if (!off || off + sz > exe_size) return NULL;
    *size = sz;
    return exe + off;
}

/* ---------------------------------------------------------------- the dialog */
enum { RT_BITMAP = 2, RT_DIALOG = 5 };
enum { CT_BUTTON = 1, CT_BITMAP };
#define MAXCTL 8

typedef struct {
    int kind, id;
    int x0, y0, x1, y1;                 /* game coordinates, right/bottom exclusive */
    char text[64]; int accel;           /* button caption without its '&', and the index of the letter after it */
    const uint8_t *dib; int bw, bh;     /* bitmap */
    int state;                          /* RTButton +0xc0: 0 up, 1 pressed */
} Ctl;

typedef struct {
    int id, ok;
    int x0, y0, x1, y1;
    Ctl ctl[MAXCTL]; int nctl;
    int down;                           /* the button that has the mouse, or -1 */
    int answer;                         /* buttonID */
    int paused;
    DlgDone done; void *ctx;
} Dialog;

static Obj *active;

int dlg_active(void) { return active != NULL; }

static int muldiv(int a, int b, int c) { int v = a * b; return v >= 0 ? (2 * v + c) / (2 * c) : -((-2 * v + c) / (2 * c)); }
#define DLU_X(v) muldiv((v), 6, 4)
#define DLU_Y(v) muldiv((v), 13, 8)

/* sz_Or_Ord: 0xFFFF + ordinal, or a UTF-16 string (Latin-1 kept) */
static uint32_t sz_or_ord(const uint8_t *t, uint32_t p, uint32_t n, int *ord, char *out, int outsz) {
    if (ord) *ord = -1;
    if (out && outsz) out[0] = 0;
    if (p + 2 > n) return n;
    if (le16(t + p) == 0xFFFF) { if (ord && p + 4 <= n) *ord = le16(t + p + 2); return p + 4; }
    int k = 0;
    while (p + 2 <= n) {
        unsigned c = le16(t + p); p += 2;
        if (!c) break;
        if (c == '#' && k == 0 && ord) *ord = -2;   /* "#143": a resource number written as text */
        if (out && k < outsz - 1) out[k++] = (char)(c < 256 ? c : '?');
    }
    if (out && outsz) out[k] = 0;
    if (ord && *ord == -2) *ord = out ? atoi(out + 1) : -1;
    return p;
}

static int parse(Dialog *d, int id) {
    uint32_t n; const uint8_t *t = find_res(RT_DIALOG, (uint32_t)id, &n);
    if (!t || n < 18) { log_msg("dialog: no DIALOG %d in the exe", id); return -1; }
    if (le16(t) == 1 && le16(t + 2) == 0xFFFF) { log_msg("dialog: DIALOG %d is a DIALOGEX (not read)", id); return -1; }
    uint32_t style = le32(t);
    int count = le16(t + 8), cx = (int16_t)le16(t + 14), cy = (int16_t)le16(t + 16);
    uint32_t p = 18;
    p = sz_or_ord(t, p, n, NULL, NULL, 0);          /* menu */
    p = sz_or_ord(t, p, n, NULL, NULL, 0);          /* class */
    p = sz_or_ord(t, p, n, NULL, NULL, 0);          /* title */
    if (style & 0x40) { p += 2; p = sz_or_ord(t, p, n, NULL, NULL, 0); }   /* DS_SETFONT: size, face */
    /* the window: client area from the template, a 1-pixel WS_BORDER, centred in the game (uses_DIALOG) */
    int w = DLU_X(cx) + 2, h = DLU_Y(cy) + 2;
    d->x0 = (SCREEN_W - w) / 2; d->y0 = (SCREEN_H - h) / 2; d->x1 = d->x0 + w; d->y1 = d->y0 + h;
    int ix0 = d->x0 + 2, iy0 = d->y0 + 2, ix1 = d->x1 - 2, iy1 = d->y1 - 2;   /* the controls are cut to this */
    for (int i = 0; i < count && p < n; i++) {
        p = (p + 3) & ~3u;
        if (p + 18 > n) break;
        uint32_t cs = le32(t + p);
        int x = (int16_t)le16(t + p + 8), y = (int16_t)le16(t + p + 10), ww = (int16_t)le16(t + p + 12), hh = (int16_t)le16(t + p + 14);
        int cid = le16(t + p + 16);
        p += 18;
        int cls, tord; char text[64];
        p = sz_or_ord(t, p, n, &cls, NULL, 0);
        p = sz_or_ord(t, p, n, &tord, text, sizeof text);
        if (p + 2 <= n) p += 2 + le16(t + p);       /* creation data */
        if (d->nctl == MAXCTL) continue;
        Ctl *c = &d->ctl[d->nctl];
        memset(c, 0, sizeof *c);
        c->id = cid;
        c->x0 = d->x0 + 1 + DLU_X(x); c->y0 = d->y0 + 1 + DLU_Y(y);
        c->x1 = c->x0 + DLU_X(ww); c->y1 = c->y0 + DLU_Y(hh);
        int type = (int)(cs & 0xffff);
        if (cls == 0x80) {                          /* button: push buttons only (uses_button skips 2-6 and 9) */
            if ((unsigned)(type - 2) <= 4 || type == 9) continue;
            c->kind = CT_BUTTON; c->accel = -1;
            int k = 0;
            for (const char *s = text; *s && k < (int)sizeof c->text - 1; s++) {
                if (*s == '&' && c->accel < 0 && s[1]) { c->accel = k; continue; }
                c->text[k++] = *s;
            }
            c->text[k] = 0;
        } else if (cls == 0x82 && type == 0x0e) {   /* static SS_BITMAP: the control takes the bitmap's size */
            uint32_t bn; const uint8_t *b = tord > 0 ? find_res(RT_BITMAP, (uint32_t)tord, &bn) : NULL;
            if (!b || bn < 40 || le16(b + 14) != 8 || le32(b + 16) != 0) { log_msg("dialog %d: bitmap %d missing or not 8-bit", id, tord); continue; }
            c->kind = CT_BITMAP; c->dib = b;
            c->bw = (int32_t)le32(b + 4); c->bh = (int32_t)le32(b + 8);
            c->x1 = c->x0 + c->bw; c->y1 = c->y0 + (c->bh < 0 ? -c->bh : c->bh);
        } else continue;                            /* text statics: only the start-up dialogs have them */
        /* rect_IntersectInPlace with the dialog inset by 2 */
        if (c->x0 < ix0) c->x0 = ix0;
        if (c->y0 < iy0) c->y0 = iy0;
        if (c->x1 > ix1) c->x1 = ix1;
        if (c->y1 > iy1) c->y1 = iy1;
        d->nctl++;
    }
    return 0;
}

/* ---------------------------------------------------------------- drawing */
static int nearest(const uint8_t *pal, int r, int g, int b) {
    int best = 0, bd = 1 << 30;
    for (int i = 0; i < 256; i++) {
        int dr = pal[3 * i] - r, dg = pal[3 * i + 1] - g, db = pal[3 * i + 2] - b;
        int dd = dr * dr * 3 + dg * dg * 4 + db * db * 2;
        if (dd < bd) { bd = dd; best = i; if (!dd) break; }
    }
    return best;
}

static void fill(uint8_t *fb, const Clip *cl, int x0, int y0, int x1, int y1, uint8_t c) {   /* inclusive */
    if (x0 < cl->x0) x0 = cl->x0;
    if (y0 < cl->y0) y0 = cl->y0;
    if (x1 >= cl->x1) x1 = cl->x1 - 1;
    if (y1 >= cl->y1) y1 = cl->y1 - 1;
    for (int y = y0; y <= y1; y++) if (x1 >= x0) memset(fb + y * SCREEN_W + x0, c, (size_t)(x1 - x0 + 1));
}
static void frame(uint8_t *fb, const Clip *cl, int x0, int y0, int x1, int y1, uint8_t c) {
    fill(fb, cl, x0, y0, x1, y0, c); fill(fb, cl, x0, y1, x1, y1, c);
    fill(fb, cl, x0, y0, x0, y1, c); fill(fb, cl, x1, y0, x1, y1, c);
}

typedef struct { uint8_t grey, dark, white, black; } Colors;

static void draw_bitmap(const Ctl *c, uint8_t *fb, const Clip *cl, const uint8_t *pal) {
    const uint8_t *b = c->dib;
    uint32_t hdr = le32(b), ncol = le32(b + 32) ? le32(b + 32) : 256;
    if (ncol > 256) ncol = 256;
    uint8_t map[256] = { 0 };
    for (uint32_t i = 0; i < ncol; i++) map[i] = (uint8_t)nearest(pal, b[hdr + 4 * i + 2], b[hdr + 4 * i + 1], b[hdr + 4 * i]);
    const uint8_t *px = b + hdr + 4 * ncol;
    int w = c->bw, h = c->bh < 0 ? -c->bh : c->bh, stride = (w + 3) & ~3;
    for (int r = 0; r < h; r++) {
        int y = c->y0 + r;
        if (y < cl->y0 || y >= cl->y1 || y >= c->y1) continue;
        const uint8_t *row = px + (size_t)stride * (size_t)(c->bh > 0 ? h - 1 - r : r);
        for (int k = 0; k < w; k++) {
            int x = c->x0 + k;
            if (x >= cl->x0 && x < cl->x1 && x < c->x1) fb[y * SCREEN_W + x] = map[row[k]];
        }
    }
}

static void draw_button(const Ctl *c, uint8_t *fb, const Clip *cl, const Colors *k) {
    int l = c->x0, t = c->y0, r = c->x1 - 1, b = c->y1 - 1, p = c->state == 1;
    if (p) {                                        /* pressed: grey face, dark grey ring, black ring */
        fill(fb, cl, l + 2, t + 2, r - 2, b - 2, k->grey);
        frame(fb, cl, l + 1, t + 1, r - 1, b - 1, k->dark);
        frame(fb, cl, l, t, r, b, k->black);
    } else {                                        /* up: white top/left, dark grey and black bottom/right */
        fill(fb, cl, l + 1, t + 1, r - 2, b - 2, k->grey);
        fill(fb, cl, l, t, r - 1, t, k->white); fill(fb, cl, l, t, l, b - 1, k->white);
        fill(fb, cl, l + 1, b - 1, r - 1, b - 1, k->dark); fill(fb, cl, r - 1, t + 1, r - 1, b - 1, k->dark);
        fill(fb, cl, l, b, r, b, k->black); fill(fb, cl, r, t, r, b, k->black);
    }
    Font *f = ttf_get_system("arial");
    if (!f || !c->text[0]) return;
    const int px = 13;                              /* the dialog font's tmHeight (api_GetDC_SelectObject) */
    int tw = ttf_text_width(f, px, c->text, -1), asc = ttf_ascent(f, px), th = asc + ttf_descent(f, px);
    int x = l + ((c->x1 - c->x0) - tw) / 2 + p - 1;
    int y = t + ((c->y1 - c->y0) - th) / 2 + p + asc - 1;
    Clip in = { c->x0, c->y0, c->x1, c->y1 };
    if (in.x0 < cl->x0) in.x0 = cl->x0;
    if (in.y0 < cl->y0) in.y0 = cl->y0;
    if (in.x1 > cl->x1) in.x1 = cl->x1;
    if (in.y1 > cl->y1) in.y1 = cl->y1;
    ttf_draw(f, px, fb, SCREEN_W, &in, x, y, c->text, -1, k->black);
    if (c->accel >= 0) {                            /* the & letter is underlined */
        int ux = x + ttf_text_width(f, px, c->text, c->accel), uw = ttf_text_width(f, px, c->text + c->accel, 1);
        fill(fb, &in, ux, y + 1, ux + uw - 1, y + 1, k->black);
    }
}

static void dlg_draw(Obj *o, uint8_t *fb, const Clip *cl) {
    Dialog *d = o->data;
    if (!d->ok) return;
    const uint8_t *pal = obj_palette();
    Colors k = { (uint8_t)nearest(pal, 0xc0, 0xc0, 0xc0), (uint8_t)nearest(pal, 0x80, 0x80, 0x80),
                 (uint8_t)nearest(pal, 0xff, 0xff, 0xff), (uint8_t)nearest(pal, 0, 0, 0) };
    int l = d->x0, t = d->y0, r = d->x1 - 1, b = d->y1 - 1;
    fill(fb, cl, l + 2, t + 2, r - 2, b - 2, k.grey);        /* OMTrinketDialog::vf62 */
    fill(fb, cl, l, t, r - 1, t, k.grey); fill(fb, cl, l, t, l, b - 1, k.grey);
    fill(fb, cl, l + 1, t + 1, r - 2, t + 1, k.white); fill(fb, cl, l + 1, t + 1, l + 1, b - 2, k.white);
    fill(fb, cl, l + 1, b - 1, r - 1, b - 1, k.dark); fill(fb, cl, r - 1, t + 1, r - 1, b - 1, k.dark);
    fill(fb, cl, l, b, r, b, k.black); fill(fb, cl, r, t, r, b, k.black);
    for (int i = 0; i < d->nctl; i++) {
        const Ctl *c = &d->ctl[i];
        if (c->kind == CT_BITMAP) draw_bitmap(c, fb, cl, pal);
        else draw_button(c, fb, cl, &k);
    }
}

/* ---------------------------------------------------------------- the end (uses_snd_ResumeAll) */
static void finish(Obj *o, int answer) {
    Dialog *d = o->data;
    DlgDone done = d->done; void *ctx = d->ctx;
    d->done = NULL; d->answer = answer;
    log_msg("dialog %d: answered %d", d->id, answer);
    if (d->paused) { snd_resume_all(); d->paused = 0; }
    obj_set_modal(NULL);
    active = NULL;
    obj_delete(o);
    if (done) done(ctx, answer);
}

static int inside(const Ctl *c, int x, int y) { return x >= c->x0 && x < c->x1 && y >= c->y0 && y < c->y1; }

static int dlg_hit(Obj *o, int x, int y) { (void)o; (void)x; (void)y; return 1; }   /* modal: every click is its own */

static void dlg_mouse(Obj *o, int type, int x, int y) {      /* RTButton vf43 / vf45 / vf44 */
    Dialog *d = o->data;
    if (type == EV_MOUSE_DOWN) {
        d->down = -1;
        for (int i = 0; i < d->nctl; i++) if (d->ctl[i].kind == CT_BUTTON && inside(&d->ctl[i], x, y)) { d->down = i; d->ctl[i].state = 1; }
        return;
    }
    if (d->down < 0) return;
    Ctl *c = &d->ctl[d->down];
    if (type == EV_MOUSE_MOVE) { c->state = inside(c, x, y); return; }
    if (type == EV_MOUSE_UP) {
        int hit = inside(c, x, y);
        c->state = 0; d->down = -1;
        if (hit) finish(o, c->id);
    }
}

static void dlg_key(Obj *o, const char *name) {             /* OMTrinketDialog::vf42: a button's letter */
    Dialog *d = o->data;
    if (!name[0] || name[1]) return;
    int ch = tolower((unsigned char)name[0]);
    for (int i = 0; i < d->nctl; i++) {
        Ctl *c = &d->ctl[i];
        if (c->kind == CT_BUTTON && c->accel >= 0 && tolower((unsigned char)c->text[c->accel]) == ch) { finish(o, c->id); return; }
    }
}

/* OMTrinketDialog <id> (script_OMTrinketDialog; the game's own dialogs come through dlg_open) */
static int dlg_init(Obj *o, int argc, const char **argv) {
    Dialog *d = o->data;
    d->id = arg_int(argc, argv, 0, 0); d->down = -1; d->answer = -1;
    if (active) { log_msg("dialog %d: another dialog is up", d->id); return -1; }
    if (parse(d, d->id) != 0) return -1;
    d->ok = 1;
    snd_pause_all(); d->paused = 1;                 /* uses_DIALOG: snd_PauseAll */
    o->visible = 1; o->cursor = 1924;               /* the plain arrow (OMAnimCursor -1) */
    obj_raise(o);
    obj_set_modal(o);
    active = o;
    log_msg("dialog %d: shown", d->id);
    return 0;
}
static void dlg_fini(Obj *o) {
    Dialog *d = o->data;
    if (d->paused) { snd_resume_all(); d->paused = 0; }
    if (active == o) active = NULL;
}
static int dlg_get(Obj *o, const char *p, int argc, const char **argv, char *out, int outsz) {
    (void)argc; (void)argv;
    if (!str_ieq(p, "buttonID")) return 0;
    snprintf(out, (size_t)outsz, "%d", ((Dialog *)o->data)->answer);
    return 1;
}
const ObjClass CLS_OMTrinketDialog = { "OMTrinketDialog", sizeof(Dialog), dlg_init, dlg_fini, NULL, dlg_get, NULL, dlg_draw,
                                       dlg_hit, dlg_mouse, dlg_key, NULL, NULL };

int dlg_open(int id, DlgDone done, void *ctx) {
    if (active) return 0;
    char a[16]; snprintf(a, sizeof a, "%d", id);
    const char *argv[1] = { a };
    Obj *o = obj_new("OMTrinketDialog", 1, argv);
    Dialog *d = o->data;
    if (!d || !d->ok) { obj_delete(o); return -1; }
    d->done = done; d->ctx = ctx;
    return 1;
}

static void quit_answer(void *ctx, int answer) { (void)ctx; if (answer == 1) obj_quit(); }   /* call_OMApp_app_Quit_2 */
void dlg_ask_quit(void) {
    if (dlg_open(DLG_QUIT, quit_answer, NULL) < 0) obj_quit();   /* no dialog to ask with: quit as asked */
}
