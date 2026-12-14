/* TrueType loader and rasteriser (see ttf.h). Outlines are flattened to lines and filled by sampling pixel
 * centres with the non-zero winding rule. No hinting: shapes match the fonts, stems may differ by a pixel. */
#include "ttf.h"
#include "common.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Font {
    char stem[64];
    uint8_t *d; uint32_t size;
    int upem, loca_long, nglyphs, nhmetrics;
    uint32_t loca, glyf, hmtx, cmap; int cmap_fmt, cmap_symbol;
    int ascent, descent, gap;   /* design units */
};

static char font_dir[1024] = ".";
static Font *cache[32]; static int ncache;

void ttf_set_dir(const char *d) { snprintf(font_dir, sizeof font_dir, "%s", d); }

static uint16_t U16(const Font *f, uint32_t o) { return o + 2 <= f->size ? be16(f->d + o) : 0; }
static int16_t S16(const Font *f, uint32_t o) { return (int16_t)U16(f, o); }
static uint32_t U32(const Font *f, uint32_t o) { return o + 4 <= f->size ? be32(f->d + o) : 0; }

static uint32_t table(const Font *f, const char *tag) {
    int n = U16(f, 4);
    for (int i = 0; i < n; i++) {
        uint32_t r = 12 + 16 * (uint32_t)i;
        if (r + 16 <= f->size && !memcmp(f->d + r, tag, 4)) return U32(f, r + 8);
    }
    return 0;
}

static Font *load(const char *path, const char *stem) {
    size_t size; uint8_t *d = read_file(path, &size);
    if (!d || size < 12) { free(d); return NULL; }
    Font *f = xcalloc(1, sizeof *f);
    snprintf(f->stem, sizeof f->stem, "%s", stem);
    f->d = d; f->size = (uint32_t)size;
    uint32_t head = table(f, "head"), hhea = table(f, "hhea"), maxp = table(f, "maxp"), os2 = table(f, "OS/2"), cmap = table(f, "cmap");
    f->loca = table(f, "loca"); f->glyf = table(f, "glyf"); f->hmtx = table(f, "hmtx");
    if (!head || !hhea || !maxp || !cmap || !f->loca || !f->glyf || !f->hmtx) { log_msg("ttf: %s: missing tables", path); free(d); free(f); return NULL; }
    f->upem = U16(f, head + 18); if (!f->upem) f->upem = 1000;
    f->loca_long = S16(f, head + 50);
    f->nglyphs = U16(f, maxp + 4);
    f->nhmetrics = U16(f, hhea + 34);
    f->ascent = S16(f, hhea + 4); f->descent = -S16(f, hhea + 6); f->gap = S16(f, hhea + 8);
    if (os2 && U16(f, os2 + 74) + U16(f, os2 + 76)) { f->ascent = U16(f, os2 + 74); f->descent = U16(f, os2 + 76); f->gap = 0; }  /* usWinAscent/Descent, as GDI */
    /* cmap: prefer (3,1) Unicode, then (3,0) symbol, then (1,0) Mac Roman */
    int best = -1, n = U16(f, cmap + 2);
    for (int i = 0; i < n; i++) {
        uint32_t r = cmap + 4 + 8 * (uint32_t)i;
        int pid = U16(f, r), eid = U16(f, r + 2), score = pid == 3 && eid == 1 ? 3 : pid == 3 && eid == 0 ? 2 : pid == 1 ? 1 : 0;
        if (score > best) { best = score; f->cmap = cmap + U32(f, r + 4); f->cmap_symbol = score == 2; }
    }
    f->cmap_fmt = f->cmap ? U16(f, f->cmap) : -1;
    return f;
}

Font *ttf_get(const char *stem) {
    for (int i = 0; i < ncache; i++) if (str_ieq(cache[i]->stem, stem)) return cache[i];
    char name[96], path[1200];
    snprintf(name, sizeof name, "%s.ttf", stem);
    if (!find_file_ci(font_dir, name, path, sizeof path)) { log_msg("ttf: no font %s in %s", name, font_dir); return NULL; }
    Font *f = load(path, stem);
    if (f && ncache < 32) cache[ncache++] = f;
    return f;
}

Font *ttf_get_system(const char *stem) {
    for (int i = 0; i < ncache; i++) if (str_ieq(cache[i]->stem, stem)) return cache[i];
    char name[96], path[1200], dir[1024];
    snprintf(name, sizeof name, "%s.ttf", stem);
    const char *win = getenv("WINDIR");
    const char *dirs[] = { win ? win : "", "C:\\Windows", "/mnt/c/Windows", "/usr/share/fonts/truetype/msttcorefonts" };
    for (size_t k = 0; k < sizeof dirs / sizeof *dirs; k++) {
        if (!dirs[k][0]) continue;
        snprintf(dir, sizeof dir, k < 3 ? "%s/Fonts" : "%s", dirs[k]);
        if (!find_file_ci(dir, name, path, sizeof path)) continue;
        Font *f = load(path, stem);
        if (f && ncache < 32) cache[ncache++] = f;
        if (f) return f;
    }
    log_msg("ttf: no system font %s", name);
    return NULL;
}

/* Windows-1252 0x80-0x9F */
static const uint16_t CP1252[32] = { 0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
    0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178 };

static int cmap_lookup(const Font *f, unsigned c) {
    uint32_t t = f->cmap;
    switch (f->cmap_fmt) {
    case 0: return c < 256 ? f->d[t + 6 + c] : 0;
    case 6: { unsigned first = U16(f, t + 6), cnt = U16(f, t + 8); return c >= first && c < first + cnt ? U16(f, t + 10 + 2 * (c - first)) : 0; }
    case 4: {
        int segs = U16(f, t + 6) / 2;
        uint32_t ends = t + 14, starts = ends + 2 * (uint32_t)segs + 2, deltas = starts + 2 * (uint32_t)segs, offs = deltas + 2 * (uint32_t)segs;
        for (int i = 0; i < segs; i++) {
            unsigned end = U16(f, ends + 2 * i);
            if (c > end) continue;
            unsigned start = U16(f, starts + 2 * i);
            if (c < start) return 0;
            unsigned ro = U16(f, offs + 2 * i);
            if (!ro) return (c + (unsigned)U16(f, deltas + 2 * i)) & 0xFFFF;
            unsigned g = U16(f, offs + 2 * i + ro + 2 * (c - start));
            return g ? (g + (unsigned)U16(f, deltas + 2 * i)) & 0xFFFF : 0;
        }
        return 0;
    }
    }
    return 0;
}

static int glyph_of(const Font *f, unsigned char ch) {
    unsigned c = ch;
    if (f->cmap_fmt == 0 || f->cmap_fmt == 6) return cmap_lookup(f, c);
    if (c >= 0x80 && c < 0xA0 && CP1252[c - 0x80]) c = CP1252[c - 0x80];
    int g = cmap_lookup(f, c);
    if (!g && (f->cmap_symbol || c < 256)) g = cmap_lookup(f, 0xF000 + ch);
    return g;
}

static int advance(const Font *f, int g) {
    if (g >= f->nhmetrics) g = f->nhmetrics - 1;
    return g < 0 ? 0 : U16(f, f->hmtx + 4 * (uint32_t)g);
}

static int px_round(double v) { return (int)floor(v + 0.5); }
static int adv_px(const Font *f, int g, int px) { return px_round(advance(f, g) * (double)px / f->upem); }

int ttf_ascent(Font *f, int px) { return f ? px_round(f->ascent * (double)px / f->upem) : px; }
int ttf_descent(Font *f, int px) { return f ? px_round(f->descent * (double)px / f->upem) : 0; }
int ttf_line_height(Font *f, int px) { return f ? ttf_ascent(f, px) + ttf_descent(f, px) + px_round(f->gap * (double)px / f->upem) : px; }

int ttf_text_width(Font *f, int px, const char *s, int n) {
    if (!f) return 0;
    if (n < 0) n = (int)strlen(s);
    int w = 0;
    for (int i = 0; i < n; i++) w += adv_px(f, glyph_of(f, (unsigned char)s[i]), px);
    return w;
}

/* ---------------------------------------------------------------- outlines */
typedef struct { double x, y; int on; } Pt;
typedef struct { Pt *p; int np, cap; int *ends; int ne, ecap; } Outline;

static void add_pt(Outline *o, double x, double y, int on) {
    if (o->np == o->cap) { o->cap = o->cap ? o->cap * 2 : 64; o->p = realloc(o->p, sizeof(Pt) * (size_t)o->cap); }
    o->p[o->np++] = (Pt){ x, y, on };
}
static void add_end(Outline *o) {
    if (o->ne == o->ecap) { o->ecap = o->ecap ? o->ecap * 2 : 16; o->ends = realloc(o->ends, sizeof(int) * (size_t)o->ecap); }
    o->ends[o->ne++] = o->np - 1;
}

static void glyph_outline(const Font *f, int g, Outline *o, const double m[6], int depth) {
    if (g < 0 || g >= f->nglyphs || depth > 8) return;
    uint32_t a = f->loca_long ? U32(f, f->loca + 4 * (uint32_t)g) : 2u * U16(f, f->loca + 2 * (uint32_t)g);
    uint32_t b = f->loca_long ? U32(f, f->loca + 4 * (uint32_t)g + 4) : 2u * U16(f, f->loca + 2 * (uint32_t)g + 2);
    if (b <= a) return;
    uint32_t p = f->glyf + a;
    int nc = S16(f, p);
    if (nc >= 0) {
        uint32_t ep = p + 10;
        int npts = nc ? U16(f, ep + 2 * (uint32_t)(nc - 1)) + 1 : 0;
        uint32_t q = ep + 2 * (uint32_t)nc;
        q += 2 + U16(f, q);
        uint8_t *flags = xmalloc((size_t)npts + 1);
        for (int i = 0; i < npts && q < f->size;) {
            uint8_t fl = f->d[q++];
            flags[i++] = fl;
            if (fl & 8) { int r = f->d[q++]; while (r-- > 0 && i < npts) flags[i++] = fl; }
        }
        int *xs = xmalloc(sizeof(int) * (size_t)(npts + 1)), *ys = xmalloc(sizeof(int) * (size_t)(npts + 1));
        int v = 0;
        for (int i = 0; i < npts; i++) {
            if (flags[i] & 2) { int d = f->d[q++]; v += (flags[i] & 16) ? d : -d; }
            else if (!(flags[i] & 16)) { v += S16(f, q); q += 2; }
            xs[i] = v;
        }
        v = 0;
        for (int i = 0; i < npts; i++) {
            if (flags[i] & 4) { int d = f->d[q++]; v += (flags[i] & 32) ? d : -d; }
            else if (!(flags[i] & 32)) { v += S16(f, q); q += 2; }
            ys[i] = v;
        }
        int k = 0;
        for (int c = 0; c < nc; c++) {
            int e = U16(f, ep + 2 * (uint32_t)c);
            for (; k <= e && k < npts; k++)
                add_pt(o, m[0] * xs[k] + m[2] * ys[k] + m[4], m[1] * xs[k] + m[3] * ys[k] + m[5], flags[k] & 1);
            add_end(o);
        }
        free(flags); free(xs); free(ys);
        return;
    }
    /* composite */
    uint32_t q = p + 10;
    for (;;) {
        int fl = U16(f, q), sub = U16(f, q + 2); q += 4;
        double dx, dy;
        if (fl & 1) { dx = S16(f, q); dy = S16(f, q + 2); q += 4; }
        else { dx = (int8_t)f->d[q]; dy = (int8_t)f->d[q + 1]; q += 2; }
        double a2 = 1, b2 = 0, c2 = 0, d2 = 1;
        if (fl & 8) { a2 = d2 = S16(f, q) / 16384.0; q += 2; }
        else if (fl & 0x40) { a2 = S16(f, q) / 16384.0; d2 = S16(f, q + 2) / 16384.0; q += 4; }
        else if (fl & 0x80) { a2 = S16(f, q) / 16384.0; b2 = S16(f, q + 2) / 16384.0; c2 = S16(f, q + 4) / 16384.0; d2 = S16(f, q + 6) / 16384.0; q += 8; }
        if (!(fl & 2)) dx = dy = 0;          /* point matching: not used by these fonts */
        double mm[6] = { m[0] * a2 + m[2] * b2, m[1] * a2 + m[3] * b2, m[0] * c2 + m[2] * d2, m[1] * c2 + m[3] * d2,
                         m[0] * dx + m[2] * dy + m[4], m[1] * dx + m[3] * dy + m[5] };
        glyph_outline(f, sub, o, mm, depth + 1);
        if (!(fl & 0x20)) break;
    }
}

/* ---------------------------------------------------------------- fill */
typedef struct { double x0, y0, x1, y1; int dir; } Edge;
typedef struct { Edge *e; int n, cap; } Edges;

static void add_edge(Edges *E, double x0, double y0, double x1, double y1) {
    if (y0 == y1) return;
    if (E->n == E->cap) { E->cap = E->cap ? E->cap * 2 : 256; E->e = realloc(E->e, sizeof(Edge) * (size_t)E->cap); }
    int dir = 1;
    if (y0 > y1) { double t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; dir = -1; }
    E->e[E->n++] = (Edge){ x0, y0, x1, y1, dir };
}

static void quad(Edges *E, double x0, double y0, double cx, double cy, double x1, double y1) {
    double len = fabs(x0 - cx) + fabs(cx - x1) + fabs(y0 - cy) + fabs(cy - y1);
    int n = (int)(len / 2) + 2; if (n > 32) n = 32;
    double px = x0, py = y0;
    for (int i = 1; i <= n; i++) {
        double t = (double)i / n, u = 1 - t;
        double x = u * u * x0 + 2 * u * t * cx + t * t * x1, y = u * u * y0 + 2 * u * t * cy + t * t * y1;
        add_edge(E, px, py, x, y); px = x; py = y;
    }
}

static void flatten(const Outline *o, Edges *E) {
    int s = 0;
    for (int c = 0; c < o->ne; c++) {
        int e = o->ends[c], n = e - s + 1;
        if (n < 2) { s = e + 1; continue; }
        const Pt *P = o->p + s;
        /* start on an on-curve point (or the midpoint of two off-curve ones) */
        int first = -1;
        for (int i = 0; i < n; i++) if (P[i].on) { first = i; break; }
        double sx, sy;
        if (first < 0) { sx = (P[0].x + P[n - 1].x) / 2; sy = (P[0].y + P[n - 1].y) / 2; first = 0; }
        else { sx = P[first].x; sy = P[first].y; first++; }
        double cx = sx, cy = sy; int have_ctrl = 0; double qx = 0, qy = 0;
        for (int k = 0; k < n; k++) {
            const Pt *pt = &P[(first + k) % n];
            if (pt->on) {
                if (have_ctrl) quad(E, cx, cy, qx, qy, pt->x, pt->y); else add_edge(E, cx, cy, pt->x, pt->y);
                cx = pt->x; cy = pt->y; have_ctrl = 0;
            } else {
                if (have_ctrl) { double mx = (qx + pt->x) / 2, my = (qy + pt->y) / 2; quad(E, cx, cy, qx, qy, mx, my); cx = mx; cy = my; }
                qx = pt->x; qy = pt->y; have_ctrl = 1;
            }
        }
        if (have_ctrl) quad(E, cx, cy, qx, qy, sx, sy); else add_edge(E, cx, cy, sx, sy);
        s = e + 1;
    }
}

typedef struct { double x; int dir; } Cross;
static int cmp_cross(const void *a, const void *b) { double d = ((const Cross *)a)->x - ((const Cross *)b)->x; return d < 0 ? -1 : d > 0; }

static void fill(const Edges *E, uint8_t *fb, int pitch, const Clip *clip, uint8_t color) {
    if (!E->n) return;
    double ymin = 1e9, ymax = -1e9;
    for (int i = 0; i < E->n; i++) { if (E->e[i].y0 < ymin) ymin = E->e[i].y0; if (E->e[i].y1 > ymax) ymax = E->e[i].y1; }
    int y0 = (int)floor(ymin), y1 = (int)ceil(ymax);
    if (y0 < clip->y0) y0 = clip->y0;
    if (y1 > clip->y1) y1 = clip->y1;
    Cross *xs = xmalloc(sizeof(Cross) * (size_t)E->n);
    for (int y = y0; y < y1; y++) {
        double sy = y + 0.5; int n = 0;
        for (int i = 0; i < E->n; i++) {
            const Edge *e = &E->e[i];
            if (sy < e->y0 || sy >= e->y1) continue;
            xs[n].x = e->x0 + (sy - e->y0) * (e->x1 - e->x0) / (e->y1 - e->y0); xs[n].dir = e->dir; n++;
        }
        if (n < 2) continue;
        qsort(xs, (size_t)n, sizeof(Cross), cmp_cross);
        int wind = 0;
        for (int i = 0; i < n - 1; i++) {
            wind += xs[i].dir;
            if (!wind) continue;
            int xa = (int)ceil(xs[i].x - 0.5), xb = (int)ceil(xs[i + 1].x - 0.5);   /* pixel centres inside [x_i, x_i+1) */
            if (xb == xa && xs[i + 1].x - xs[i].x > 0.35) xb = xa + 1;              /* keep thin stems (dropout control) */
            if (xa < clip->x0) xa = clip->x0;
            if (xb > clip->x1) xb = clip->x1;
            for (int x = xa; x < xb; x++) fb[y * pitch + x] = color;
        }
    }
    free(xs);
}

void ttf_draw(Font *f, int px, uint8_t *fb, int pitch, const Clip *clip, int x, int y, const char *s, int n, uint8_t color) {
    if (!f) return;
    if (n < 0) n = (int)strlen(s);
    double sc = (double)px / f->upem;
    Outline o = { 0 }; Edges E = { 0 };
    for (int i = 0; i < n; i++) {
        int g = glyph_of(f, (unsigned char)s[i]);
        if (s[i] != ' ') {
            double m[6] = { sc, 0, 0, -sc, x, y };
            o.np = o.ne = 0; E.n = 0;
            glyph_outline(f, g, &o, m, 0);
            flatten(&o, &E);
            fill(&E, fb, pitch, clip, color);
        }
        x += adv_px(f, g, px);
    }
    free(o.p); free(o.ends); free(E.e);
}

/* ================================================================ bitmap fonts (Font.dll)
 * Font.dll is a 16-bit Windows DLL whose resources of type 0xFF01 (ids 300..) are Macintosh NFNT bitmap fonts,
 * stored little-endian (OMIStreamDLL16 + OMNFNTFont::nfnt_Load). The header's 13 words: fontType, firstChar,
 * lastChar, widMax, kernMax, nDescent, fRectWidth, fRectHeight, owTLoc, ascent, descent, leading, rowWords; then the
 * strike (rowWords * 2 bytes by fRectHeight rows, 1 bit a pixel, high bit first), the location table and the
 * offset/width table (lastChar - firstChar + 3 entries each; the last glyph is the "missing" one). The location table is in\n * little-endian words; each offset/width entry is two bytes, offset first (GetTextWidth reads the second as the advance). */
struct Nfnt {
    int id, first, last, kern, height, ascent, descent, leading, rowbytes;
    const uint8_t *strike, *loc, *ow;
    uint8_t *data;
};
static Nfnt *nfnt_cache[8]; static int nnfnt;
static int nfnt_read(const uint8_t *d, size_t size, int id, const uint8_t **res, size_t *len) {
    if (size < 0x40 || d[0] != 'M' || d[1] != 'Z') return 0;
    uint32_t ne = le32(d + 0x3c);
    if (ne + 0x40 > size || d[ne] != 'N' || d[ne + 1] != 'E') return 0;
    uint32_t rt = ne + le16(d + ne + 0x24), p = rt + 2;
    int shift = le16(d + rt);
    while (p + 8 <= size) {
        int tid = le16(d + p), cnt = le16(d + p + 2); p += 8;
        if (!tid) break;
        for (int i = 0; i < cnt && p + 12 <= size; i++, p += 12) {
            uint32_t off = (uint32_t)le16(d + p) << shift, ln = (uint32_t)le16(d + p + 2) << shift; int rid = le16(d + p + 6);
            if (tid == 0xFF01 && (rid & 0x8000) && (rid & 0x7fff) == id && off + ln <= size && ln >= 26) { *res = d + off; *len = ln; return 1; }
        }
    }
    return 0;
}
Nfnt *nfnt_get(int id) {
    for (int i = 0; i < nnfnt; i++) if (nfnt_cache[i]->id == id) return nfnt_cache[i];
    char path[1200]; size_t size;
    if (!find_file_ci(font_dir, "Font.dll", path, sizeof path)) { log_msg("fonts: Font.dll not found"); return NULL; }
    uint8_t *d = read_file(path, &size);
    const uint8_t *r; size_t len;
    if (!d || !nfnt_read(d, size, id, &r, &len)) { log_msg("fonts: NFNT %d not in Font.dll", id); free(d); return NULL; }
    Nfnt *f = xcalloc(1, sizeof *f);
    f->data = d; f->id = id;
    f->first = (int16_t)le16(r + 2); f->last = (int16_t)le16(r + 4); f->kern = (int16_t)le16(r + 8);
    f->height = (int16_t)le16(r + 14); f->ascent = (int16_t)le16(r + 18); f->descent = (int16_t)le16(r + 20);
    f->leading = (int16_t)le16(r + 22); f->rowbytes = 2 * (int16_t)le16(r + 24);
    int n = f->last - f->first + 3;
    size_t ow = 16 + 2 * (size_t)le16(r + 16);
    f->strike = r + 26; f->ow = r + ow; f->loc = r + ow - 2 * (size_t)n;
    if (f->first < 0 || f->last < f->first || f->height <= 0 || ow + 2 * (size_t)n > len || f->loc < f->strike + (size_t)f->rowbytes * (size_t)f->height) {
        log_msg("fonts: NFNT %d looks wrong", id); free(d); free(f); return NULL;
    }
    if (nnfnt < 8) nfnt_cache[nnfnt++] = f;
    return f;
}
static int nfnt_glyph(const Nfnt *f, unsigned char c) {
    int i = c < f->first || c > f->last ? -1 : c - f->first;
    if (i >= 0 && le16(f->ow + 2 * i) == 0xFFFF) i = -1;
    return i < 0 ? f->last - f->first + 1 : i;
}
int nfnt_ascent(const Nfnt *f) { return f->ascent; }
int nfnt_descent(const Nfnt *f) { return f->descent; }
int nfnt_text_width(const Nfnt *f, const char *t, int n) {
    int w = 0;
    for (int k = 0; t[k] && (n < 0 || k < n); k++) w += f->ow[2 * nfnt_glyph(f, (unsigned char)t[k]) + 1];   /* [offset, advance] bytes */
    return w;
}
void nfnt_draw(const Nfnt *f, uint8_t *fb, int pitch, const Clip *clip, int x, int y, const char *t, int n, uint8_t color) {
    for (int k = 0; t[k] && (n < 0 || k < n); k++) {
        int g = nfnt_glyph(f, (unsigned char)t[k]);
        int off = f->ow[2 * g], adv = f->ow[2 * g + 1];
        int b0 = le16(f->loc + 2 * g), b1 = le16(f->loc + 2 * g + 2);
        int gx = x + f->kern + off, top = y - f->ascent;
        for (int row = 0; row < f->height; row++) {
            int py = top + row;
            if (py < clip->y0 || py >= clip->y1) continue;
            const uint8_t *line = f->strike + (size_t)row * (size_t)f->rowbytes;
            for (int b = b0; b < b1; b++) {
                if (!(line[b >> 3] & (0x80 >> (b & 7)))) continue;
                int px = gx + b - b0;
                if (px >= clip->x0 && px < clip->x1) fb[py * pitch + px] = color;
            }
        }
        x += adv;
    }
}