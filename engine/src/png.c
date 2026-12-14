/* Minimal PNG writer for 8-bit paletted frames (stored deflate blocks, no zlib needed). */
#include "png.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t crc_table[256];
static void crc_init(void) {
    if (crc_table[1]) return;
    for (uint32_t n = 0; n < 256; n++) { uint32_t c = n; for (int k = 0; k < 8; k++) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1; crc_table[n] = c; }
}
static uint32_t crc(uint32_t c, const uint8_t *b, size_t n) { c ^= 0xffffffffu; while (n--) c = crc_table[(c ^ *b++) & 0xff] ^ (c >> 8); return c ^ 0xffffffffu; }
static void put32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }

static void chunk(FILE *f, const char *type, const uint8_t *data, uint32_t n) {
    uint8_t h[8]; put32(h, n); memcpy(h + 4, type, 4);
    fwrite(h, 1, 8, f);
    if (n) fwrite(data, 1, n, f);
    uint32_t c = crc(0, (const uint8_t *)type, 4); c = crc(c, data, n);
    uint8_t t[4]; put32(t, c); fwrite(t, 1, 4, f);
}

int png_write8(const char *path, int w, int h, const uint8_t *px, int pitch, const uint8_t pal[768]) {
    crc_init();
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    static const uint8_t sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    fwrite(sig, 1, 8, f);
    uint8_t ihdr[13]; put32(ihdr, w); put32(ihdr + 4, h); ihdr[8] = 8; ihdr[9] = 3; ihdr[10] = ihdr[11] = ihdr[12] = 0;
    chunk(f, "IHDR", ihdr, 13);
    chunk(f, "PLTE", pal, 768);
    size_t raw_n = (size_t)(w + 1) * h;
    uint8_t *raw = malloc(raw_n);
    for (int y = 0; y < h; y++) { raw[(size_t)y * (w + 1)] = 0; memcpy(raw + (size_t)y * (w + 1) + 1, px + (size_t)y * pitch, w); }
    size_t nblk = (raw_n + 65534) / 65535;
    size_t zn = 2 + raw_n + nblk * 5 + 4;
    uint8_t *z = malloc(zn), *o = z;
    *o++ = 0x78; *o++ = 0x01;
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < raw_n; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
    for (size_t pos = 0; pos < raw_n || pos == 0;) {
        size_t n = raw_n - pos > 65535 ? 65535 : raw_n - pos;
        *o++ = pos + n >= raw_n;
        *o++ = n & 0xff; *o++ = n >> 8; *o++ = ~n & 0xff; *o++ = (~n >> 8) & 0xff;
        memcpy(o, raw + pos, n); o += n; pos += n;
        if (!n) break;
    }
    put32(o, b << 16 | a); o += 4;
    chunk(f, "IDAT", z, (uint32_t)(o - z));
    chunk(f, "IEND", NULL, 0);
    free(raw); free(z);
    return fclose(f);
}
