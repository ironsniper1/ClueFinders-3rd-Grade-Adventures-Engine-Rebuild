#include "aseq.h"
#include "common.h"
#include <stdlib.h>
#include <string.h>

static int g_be;
static int16_t rd16(const uint8_t *p) { return (int16_t)(g_be ? be16(p) : le16(p)); }
static int32_t rd32(const uint8_t *p) { return (int32_t)(g_be ? be32(p) : le32(p)); }

int aseq_parse(const uint8_t *b, uint32_t size, Aseq *a) {
    memset(a, 0, sizeof *a);
    if (size < 10) return -1;
    g_be = b[5] == 1;
    a->nseqs = rd16(b);
    a->ncels = rd16(b + 2);
    a->fps = b[4];
    if (a->nseqs < 0 || a->nseqs > 64 || a->ncels < 0 || a->ncels > 4096) return -1;
    uint32_t p = 10;
    if (p + 4u * a->ncels + 4u * a->nseqs > size) return -1;
    int32_t *off = xmalloc(sizeof(int32_t) * (a->ncels + 1));
    for (int i = 0; i < a->ncels; i++, p += 4) off[i] = rd32(b + p);
    a->seqs = xcalloc(a->nseqs, sizeof(AseqSeq));
    for (int i = 0; i < a->nseqs; i++, p += 4) {
        int x = b[p] | (b[p + 2] & 0x0f) << 8, y = b[p + 1] | (b[p + 2] & 0xf0) << 4;
        if (x > 0x800) x = 0x800 - x;
        if (y > 0x800) y = 0x800 - y;
        a->seqs[i].rx = x; a->seqs[i].ry = y; a->seqs[i].flags = b[p + 3];
    }
    for (int i = 0; i < a->nseqs; i++) {
        if (p + 2 > size) goto bad;
        int n = rd16(b + p); p += 2;
        if (n < 0 || p + 8u * n > size) goto bad;
        AseqSeq *s = &a->seqs[i];
        s->nsteps = n;
        s->steps = xcalloc(n, sizeof(AseqStep));
        for (int k = 0; k < n; k++, p += 8) {
            s->steps[k].x = rd16(b + p); s->steps[k].y = rd16(b + p + 2);
            s->steps[k].cel = rd16(b + p + 4); s->steps[k].extra = (uint16_t)rd16(b + p + 6);
        }
    }
    uint32_t base = p;
    a->cels = xcalloc(a->ncels, sizeof(AseqCel));
    for (int i = 0; i < a->ncels; i++) {
        uint32_t q = base + (uint32_t)off[i];
        uint32_t end = i + 1 < a->ncels ? base + (uint32_t)off[i + 1] : size;
        if (q + 6 > size || end > size || end < q + 6) goto bad;
        a->cels[i].w = rd16(b + q + 2);
        a->cels[i].h = rd16(b + q + 4);
        a->cels[i].rle = b + q + 6;
        a->cels[i].rle_size = end - q - 6;
    }
    free(off);
    return 0;
bad:
    free(off);
    aseq_free(a);
    return -1;
}

void aseq_free(Aseq *a) {
    if (a->seqs) for (int i = 0; i < a->nseqs; i++) free(a->seqs[i].steps);
    free(a->seqs); free(a->cels);
    memset(a, 0, sizeof *a);
}

const uint8_t *cel_remap;

void cel_draw(uint8_t *fb, int pitch, const Clip *clip, const AseqCel *c, int x0, int y0, int mirror) {
    const uint8_t *q = c->rle, *end = c->rle + c->rle_size;
    const uint8_t *m = cel_remap;
    if (m) {                                    /* the slow path: every pixel through the table */
        for (int y = 0; y < c->h && q < end; y++) {
            int sy = y0 + y, vis = sy >= clip->y0 && sy < clip->y1;
            if (sy >= clip->y1) break;
            uint8_t *row = fb + (ptrdiff_t)sy * pitch;
            int x = 0;
            while (x < c->w && q < end) {
                int k = *q++, col = -1, n;
                if (k == 0) { x += q < end ? *q++ : 0; continue; }
                if (k == 0xff) { if (q + 2 > end) return; col = q[0]; n = q[1]; q += 2; }
                else { if (q + k > end) return; n = k; }
                if (vis) for (int j = 0; j < n; j++) {
                    int sx = mirror ? x0 + c->w - 1 - (x + j) : x0 + x + j;
                    if (sx >= clip->x0 && sx < clip->x1) row[sx] = m[col >= 0 ? col : q[j]];
                }
                if (col < 0) q += k;
                x += n;
            }
        }
        return;
    }
    for (int y = 0; y < c->h && q < end; y++) {
        int sy = y0 + y;
        int vis = sy >= clip->y0 && sy < clip->y1;
        if (sy >= clip->y1) break;
        uint8_t *row = fb + (ptrdiff_t)sy * pitch;
        int x = 0;
        while (x < c->w && q < end) {
            int k = *q++;
            if (k == 0) { x += q < end ? *q++ : 0; continue; }
            if (k == 0xff) {
                if (q + 2 > end) return;
                int col = q[0], n = q[1]; q += 2;
                if (vis) for (int j = 0; j < n; j++) {
                    int sx = mirror ? x0 + c->w - 1 - (x + j) : x0 + x + j;
                    if (sx >= clip->x0 && sx < clip->x1) row[sx] = (uint8_t)col;
                }
                x += n;
                continue;
            }
            if (q + k > end) return;
            if (vis) {
                if (!mirror) {
                    int a = x0 + x, from = 0, n = k;
                    if (a < clip->x0) { from = clip->x0 - a; a = clip->x0; n -= from; }
                    if (a + n > clip->x1) n = clip->x1 - a;
                    if (n > 0) memcpy(row + a, q + from, (size_t)n);
                } else for (int j = 0; j < k; j++) {
                    int sx = x0 + c->w - 1 - (x + j);
                    if (sx >= clip->x0 && sx < clip->x1) row[sx] = q[j];
                }
            }
            q += k; x += k;
        }
    }
}

void rrgb_to_pal(const uint8_t *b, uint32_t size, uint8_t pal[768]) {
    memset(pal, 0, 768);
    for (int i = 0; i < 256 && (uint32_t)i * 6 + 5 < size; i++) {
        pal[i * 3] = b[i * 6]; pal[i * 3 + 1] = b[i * 6 + 2]; pal[i * 3 + 2] = b[i * 6 + 4];
    }
}
