/* Smacker decoder (see smk.h). Bits are read LSB first; reading past a chunk's end gives zeros, as in Smackw32. */
#include "smk.h"
#include "common.h"
#include <stdlib.h>
#include <string.h>

static const uint8_t SMK_PAL[64] = {
    0x00, 0x04, 0x08, 0x0C, 0x10, 0x14, 0x18, 0x1C, 0x20, 0x24, 0x28, 0x2C, 0x30, 0x34, 0x38, 0x3C,
    0x41, 0x45, 0x49, 0x4D, 0x51, 0x55, 0x59, 0x5D, 0x61, 0x65, 0x69, 0x6D, 0x71, 0x75, 0x79, 0x7D,
    0x82, 0x86, 0x8A, 0x8E, 0x92, 0x96, 0x9A, 0x9E, 0xA2, 0xA6, 0xAA, 0xAE, 0xB2, 0xB6, 0xBA, 0xBE,
    0xC3, 0xC7, 0xCB, 0xCF, 0xD3, 0xD7, 0xDB, 0xDF, 0xE3, 0xE7, 0xEB, 0xEF, 0xF3, 0xF7, 0xFB, 0xFF };
#define NODE 0x80000000u

static int block_run(int i) { return i < 59 ? i + 1 : 128 << (i - 59); }

/* ---------------------------------------------------------------- bits */
typedef struct { const uint8_t *b; size_t pos, end; int err; } Bits;
static void bits_init(Bits *bs, const uint8_t *b, size_t start, size_t end) { bs->b = b; bs->pos = start * 8; bs->end = end * 8; bs->err = 0; }
static inline int bit(Bits *bs) {
    if (bs->pos >= bs->end) { bs->pos++; return 0; }
    int v = (bs->b[bs->pos >> 3] >> (bs->pos & 7)) & 1;
    bs->pos++;
    return v;
}
static uint32_t bits(Bits *bs, int n) { uint32_t v = 0; for (int i = 0; i < n; i++) v |= (uint32_t)bit(bs) << i; return v; }

/* ---------------------------------------------------------------- small trees: 8-bit leaves */
typedef struct { int16_t l[512], r[512]; uint8_t v[512]; int n; } Small;   /* l < 0: leaf */

static int small_read_node(Bits *bs, Small *t, int depth) {
    if (depth > 32 || t->n >= 512) { bs->err = 1; return 0; }
    int me = t->n++;
    if (!bit(bs)) { t->l[me] = -1; t->v[me] = (uint8_t)bits(bs, 8); return me; }
    int l = small_read_node(bs, t, depth + 1);
    int r = small_read_node(bs, t, depth + 1);
    t->l[me] = (int16_t)l; t->r[me] = (int16_t)r;
    return me;
}
static int small_build(Bits *bs, Small *t) { t->n = 0; small_read_node(bs, t, 0); return bs->err ? -1 : 0; }
static int small_get(Bits *bs, const Small *t) {
    int i = 0;
    while (t->l[i] >= 0) i = bit(bs) ? t->r[i] : t->l[i];
    return t->v[i];
}

/* ---------------------------------------------------------------- big trees: 16-bit leaves, 3 recent-value slots */
typedef struct { Bits *bs; Small *lo, *hi; uint32_t esc[3]; int last[3]; SmkTree *t; int max; } BigCtx;

static int big_rec(BigCtx *c, int depth) {
    SmkTree *t = c->t;
    if (t->n + 1 >= c->max || depth > 64) { c->bs->err = 1; return 1; }
    if (!bit(c->bs)) {
        uint32_t i1 = c->lo ? (uint32_t)small_get(c->bs, c->lo) : 0, i2 = c->hi ? (uint32_t)small_get(c->bs, c->hi) : 0;
        uint32_t v = i1 | i2 << 8;
        if (v == c->esc[0]) { c->last[0] = t->n; v = 0; }
        else if (v == c->esc[1]) { c->last[1] = t->n; v = 0; }
        else if (v == c->esc[2]) { c->last[2] = t->n; v = 0; }
        t->tbl[t->n++] = v;
        return 1;
    }
    int at = t->n++;
    int r = big_rec(c, depth + 1);
    t->tbl[at] = NODE | (uint32_t)r;
    r++;
    return r + big_rec(c, depth + 1);
}

static int big_build(Bits *bs, SmkTree *t, uint32_t size) {
    int max = (int)((size + 3) >> 2) + 4;
    t->tbl = xcalloc((size_t)max + 4, sizeof(uint32_t)); t->n = 0;
    if (!bit(bs)) { t->n = 2; t->last[0] = t->last[1] = t->last[2] = 1; return 0; }   /* absent: always 0 */
    static Small lo, hi;
    BigCtx c = { bs, NULL, NULL, { 0, 0, 0 }, { -1, -1, -1 }, t, max };
    if (bit(bs)) { if (small_build(bs, &lo)) return -1; c.lo = &lo; bit(bs); }
    if (bit(bs)) { if (small_build(bs, &hi)) return -1; c.hi = &hi; bit(bs); }
    for (int i = 0; i < 3; i++) c.esc[i] = bits(bs, 16);
    big_rec(&c, 0);
    if (bs->err) return -1;
    bit(bs);
    for (int i = 0; i < 3; i++) if (c.last[i] == -1) { c.last[i] = t->n; t->tbl[t->n++] = 0; }
    memcpy(t->last, c.last, sizeof c.last);
    return 0;
}

static inline uint32_t get_code(Bits *bs, SmkTree *tr) {
    uint32_t *t = tr->tbl;
    int i = 0;
    while (t[i] & NODE) { if (bit(bs)) i += (int)(t[i] & 0x7FFFFFFF); i++; }
    uint32_t v = t[i];
    if (v != t[tr->last[0]]) { t[tr->last[2]] = t[tr->last[1]]; t[tr->last[1]] = t[tr->last[0]]; t[tr->last[0]] = v; }
    return v;
}
static void last_reset(SmkTree *tr) { tr->tbl[tr->last[0]] = tr->tbl[tr->last[1]] = tr->tbl[tr->last[2]] = 0; }

/* ---------------------------------------------------------------- audio */
/* One packed chunk; appends to *out. Returns bytes written. */
static uint32_t unpack_audio(const uint8_t *d, size_t start, size_t end, uint8_t *out, uint32_t room) {
    if (end < start + 4) return 0;
    uint32_t unp = le32(d + start);
    Bits bs; bits_init(&bs, d, start + 4, end);
    if (!bit(&bs)) return 0;
    int st = bit(&bs), b16 = bit(&bs);
    int ntrees = 1 << (b16 + st);
    static Small trees[4]; int have[4] = { 0 };
    for (int i = 0; i < ntrees; i++) if (bit(&bs)) { if (small_build(&bs, &trees[i])) return 0; have[i] = 1; bit(&bs); }
    if (unp > room) unp = room;
    if (!b16) {
        int pred[2] = { 0, 0 };
        for (int c = st; c >= 0; c--) pred[c] = (int)bits(&bs, 8);
        uint32_t i = 0;
        for (; i <= (uint32_t)st && i < unp; i++) out[i] = (uint8_t)pred[i];
        for (; i < unp; i++) {
            int c = (int)(i & (uint32_t)st);
            int v = have[c] ? small_get(&bs, &trees[c]) : 0;
            pred[c] = (pred[c] + (int8_t)v) & 0xFF;
            out[i] = (uint8_t)pred[c];
        }
        return unp;
    }
    uint32_t n = unp >> 1;
    int16_t *o = (int16_t *)out;
    int pred[2] = { 0, 0 };
    for (int c = st; c >= 0; c--) { int hi = (int)bits(&bs, 8), lo = (int)bits(&bs, 8); pred[c] = (int16_t)(hi << 8 | lo); }
    uint32_t i = 0;
    for (; i <= (uint32_t)st && i < n; i++) o[i] = (int16_t)pred[i];
    for (; i < n; i++) {
        int c = (int)(i & (uint32_t)st);
        int lo = have[c * 2] ? small_get(&bs, &trees[c * 2]) : 0, hi = have[c * 2 + 1] ? small_get(&bs, &trees[c * 2 + 1]) : 0;
        pred[c] = (int16_t)(pred[c] + (lo | hi << 8));
        o[i] = (int16_t)pred[c];
    }
    return n * 2;
}

static void decode_audio(Smk *s) {
    uint32_t ar = s->audio_rate[0];
    if (!(ar & 0x40000000)) return;
    int packed = !!(ar & 0x80000000);
    s->audio_hz = (int)(ar & 0xFFFFFF);
    s->audio_channels = ar & 0x10000000 ? 2 : 1;
    s->audio_bits = ar & 0x20000000 ? 16 : 8;
    /* sizes first */
    uint64_t total = 0;
    for (int i = 0; i < s->frames; i++) {
        size_t p = s->frame_off[i], end = p + s->frame_size[i];
        if (s->frame_type[i] & 1) p += (size_t)s->data[p] * 4;
        if ((s->frame_type[i] & 2) && p + 8 <= end) total += packed ? le32(s->data + p + 4) : le32(s->data + p) - 4;
    }
    if (!total || total > 256u * 1024 * 1024) return;
    s->audio = xmalloc((size_t)total);
    uint32_t o = 0;
    for (int i = 0; i < s->frames; i++) {
        size_t p = s->frame_off[i], end = p + s->frame_size[i];
        if (s->frame_type[i] & 1) p += (size_t)s->data[p] * 4;
        if (!(s->frame_type[i] & 2) || p + 4 > end) continue;
        uint32_t len = le32(s->data + p);
        if (len < 4 || p + len > end) continue;
        if (packed) o += unpack_audio(s->data, p + 4, p + len, s->audio + o, (uint32_t)total - o);
        else { uint32_t n = len - 4; if (n > total - o) n = (uint32_t)total - o; memcpy(s->audio + o, s->data + p + 4, n); o += n; }
    }
    s->audio_bytes = o;
}

/* ---------------------------------------------------------------- open */
Smk *smk_open_buffer(uint8_t *b, size_t size) {
    if (size < 104 || (memcmp(b, "SMK2", 4) && memcmp(b, "SMK4", 4))) { free(b); return NULL; }
    Smk *s = xcalloc(1, sizeof *s);
    s->data = b; s->size = size;
    s->v4 = b[3] == '4';
    s->w = (int)le32(b + 4); s->h = (int)le32(b + 8); s->frames = (int)le32(b + 12);
    int32_t rate = (int32_t)le32(b + 16);
    s->ms_per_frame = rate > 0 ? rate : rate < 0 ? -rate / 100.0 : 100;
    uint32_t trees_size = le32(b + 52), sizes[4] = { le32(b + 56), le32(b + 60), le32(b + 64), le32(b + 68) };
    for (int i = 0; i < 7; i++) s->audio_rate[i] = le32(b + 72 + 4 * i);
    if (s->w <= 0 || s->h <= 0 || s->w > 4096 || s->h > 4096 || s->frames <= 0 || s->frames > 100000) { smk_close(s); return NULL; }
    size_t p = 104;
    if (p + (size_t)s->frames * 5 + trees_size > size) { smk_close(s); return NULL; }
    s->frame_off = xmalloc(sizeof(uint32_t) * (size_t)s->frames);
    s->frame_size = xmalloc(sizeof(uint32_t) * (size_t)s->frames);
    s->frame_type = xmalloc((size_t)s->frames);
    for (int i = 0; i < s->frames; i++, p += 4) s->frame_size[i] = le32(b + p) & ~3u;
    for (int i = 0; i < s->frames; i++, p++) s->frame_type[i] = b[p];
    Bits bs; bits_init(&bs, b, p, p + trees_size);
    if (big_build(&bs, &s->mmap, sizes[0]) || big_build(&bs, &s->mclr, sizes[1]) ||
        big_build(&bs, &s->full, sizes[2]) || big_build(&bs, &s->type, sizes[3])) { log_msg("smk: bad trees"); smk_close(s); return NULL; }
    p += trees_size;
    for (int i = 0; i < s->frames; i++) {
        s->frame_off[i] = (uint32_t)p;
        if (p + s->frame_size[i] > size) s->frame_size[i] = p < size ? (uint32_t)(size - p) : 0;
        p += s->frame_size[i];
    }
    s->pixels = xcalloc((size_t)s->w * (size_t)s->h, 1);
    decode_audio(s);
    return s;
}

Smk *smk_open(const char *path) {
    size_t n; uint8_t *b = read_file(path, &n);
    if (!b) return NULL;
    return smk_open_buffer(b, n);
}

void smk_close(Smk *s) {
    if (!s) return;
    free(s->data); free(s->frame_off); free(s->frame_size); free(s->frame_type);
    free(s->mmap.tbl); free(s->mclr.tbl); free(s->full.tbl); free(s->type.tbl);
    free(s->pixels); free(s->audio);
    free(s);
}

/* ---------------------------------------------------------------- frames */
static size_t read_palette(Smk *s, size_t p) {
    const uint8_t *b = s->data;
    uint8_t old[768]; memcpy(old, s->pal, 768);
    size_t end = p + (size_t)b[p] * 4, q = p + 1;
    if (end > s->size) end = s->size;
    int sz = 0, o = 0;
    while (sz < 256 && q < end) {
        int t = b[q++];
        if (t & 0x80) { int n = (t & 0x7F) + 1; sz += n; o += n * 3; }
        else if (t & 0x40) {
            int n = (t & 0x3F) + 1, off = b[q++] * 3;
            while (n-- && sz < 256 && off + 2 < 768) { s->pal[o++] = old[off++]; s->pal[o++] = old[off++]; s->pal[o++] = old[off++]; sz++; }
        } else {
            s->pal[o++] = SMK_PAL[t & 0x3F]; s->pal[o++] = SMK_PAL[b[q++] & 0x3F]; s->pal[o++] = SMK_PAL[b[q++] & 0x3F]; sz++;
        }
        if (o > 765) o = 765;
    }
    return end;
}

static void decode_video(Smk *s, size_t start, size_t end) {
    Bits bs; bits_init(&bs, s->data, start, end);
    int w = s->w, bw = w >> 2, blocks = bw * (s->h >> 2);
    uint8_t *out = s->pixels;
    last_reset(&s->mmap); last_reset(&s->mclr); last_reset(&s->full); last_reset(&s->type);
    int blk = 0;
    while (blk < blocks) {
        uint32_t type = get_code(&bs, &s->type);
        int run = block_run((int)((type >> 2) & 0x3F));
        switch (type & 3) {
        case 0:     /* mono: two colours and a 16-bit mask */
            while (run-- && blk < blocks) {
                uint32_t clr = get_code(&bs, &s->mclr), map = get_code(&bs, &s->mmap);
                uint8_t hi = (uint8_t)(clr >> 8), lo = (uint8_t)clr;
                uint8_t *o = out + (size_t)(blk / bw) * 4 * (size_t)w + (size_t)(blk % bw) * 4;
                for (int r = 0; r < 4; r++, o += w) {
                    o[0] = map & 1 ? hi : lo; o[1] = map & 2 ? hi : lo; o[2] = map & 4 ? hi : lo; o[3] = map & 8 ? hi : lo;
                    map >>= 4;
                }
                blk++;
            }
            break;
        case 1: {   /* full: 16 pixels (SMK4 also has doubled modes) */
            int mode = 0;
            if (s->v4) { if (bit(&bs)) mode = 1; else if (bit(&bs)) mode = 2; }
            while (run-- && blk < blocks) {
                uint8_t *o = out + (size_t)(blk / bw) * 4 * (size_t)w + (size_t)(blk % bw) * 4;
                if (mode == 0) {
                    for (int r = 0; r < 4; r++, o += w) {
                        uint32_t px = get_code(&bs, &s->full); o[2] = (uint8_t)px; o[3] = (uint8_t)(px >> 8);
                        px = get_code(&bs, &s->full); o[0] = (uint8_t)px; o[1] = (uint8_t)(px >> 8);
                    }
                } else if (mode == 1) {
                    for (int h2 = 0; h2 < 2; h2++) {
                        uint32_t px = get_code(&bs, &s->full);
                        for (int k = 0; k < 2; k++, o += w) { o[0] = o[1] = (uint8_t)px; o[2] = o[3] = (uint8_t)(px >> 8); }
                    }
                } else {
                    for (int r = 0; r < 2; r++) {
                        uint32_t px1 = get_code(&bs, &s->full), px2 = get_code(&bs, &s->full);
                        for (int k = 0; k < 2; k++, o += w) { o[2] = (uint8_t)px1; o[3] = (uint8_t)(px1 >> 8); o[0] = (uint8_t)px2; o[1] = (uint8_t)(px2 >> 8); }
                    }
                }
                blk++;
            }
            break;
        }
        case 2:     /* skip: keep the previous frame */
            blk += run < blocks - blk ? run : blocks - blk;
            break;
        case 3: {   /* fill */
            uint8_t c = (uint8_t)(type >> 8);
            while (run-- && blk < blocks) {
                uint8_t *o = out + (size_t)(blk / bw) * 4 * (size_t)w + (size_t)(blk % bw) * 4;
                for (int r = 0; r < 4; r++, o += w) o[0] = o[1] = o[2] = o[3] = c;
                blk++;
            }
            break;
        }
        }
    }
}

static int decode_one(Smk *s, int i) {
    size_t p = s->frame_off[i], end = p + s->frame_size[i];
    uint8_t ft = s->frame_type[i];
    if (ft & 1) p = read_palette(s, p);
    for (int t = 0; t < 7; t++) if (ft & (2 << t)) { if (p + 4 > end) return -1; p += le32(s->data + p); }
    if (p > end) return -1;
    decode_video(s, p, end);
    s->next = i + 1;
    return 0;
}

int smk_decode(Smk *s, int i) {
    if (i < 0 || i >= s->frames) return -1;
    if (i < s->next) { memset(s->pixels, 0, (size_t)s->w * (size_t)s->h); memset(s->pal, 0, 768); s->next = 0; }
    while (s->next < i) if (decode_one(s, s->next)) return -1;
    return decode_one(s, i);
}

uint32_t smk_crc32(const uint8_t *p, size_t n) {
    static uint32_t T[256]; static int init;
    if (!init) { for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; T[i] = c; } init = 1; }
    uint32_t r = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) r = T[(r ^ p[i]) & 0xFF] ^ (r >> 8);
    return r ^ 0xFFFFFFFFu;
}
