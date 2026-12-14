/* ASEQ animations and RRGB palettes.
 * ASEQ: i16 nSeqs | i16 nCels | u8 fps | u8 order (1 = big-endian) | i16 | i16
 *   i32 celOffset[nCels] (from CEL BASE)
 *   nSeqs x 4 bytes registration point: x = b0 | (b2&0x0F)<<8, y = b1 | (b2&0xF0)<<4, >0x800 negative; b3 flags
 *   nSeqs x { i16 nSteps ; nSteps x { i16 x, i16 y, i16 cel, i16 extra } }
 *   CEL BASE: per cel u16 type | i16 w | i16 h | RLE rows (FF c n = run, 00 n = skip, k = k literal bytes)
 * step cel: >=0 show cel; -1 end; -2 loop; -4 pause; -101 sound (extra = WAVE id); <= -500 script event
 * RRGB: 256 x { u16 r, u16 g, u16 b } big-endian (high byte used). */
#ifndef CF3_ASEQ_H
#define CF3_ASEQ_H
#include <stdint.h>

typedef struct { int16_t x, y, cel; uint16_t extra; } AseqStep;
typedef struct { int rx, ry, flags; int nsteps; AseqStep *steps; } AseqSeq;
typedef struct { int w, h; const uint8_t *rle; uint32_t rle_size; } AseqCel;

typedef struct {
    uint32_t id;
    int nseqs, ncels, fps;
    AseqSeq *seqs;
    AseqCel *cels;
} Aseq;

/* Parses an ASEQ resource; the cels point into data, which must stay alive. Returns 0 on success. */
int aseq_parse(const uint8_t *data, uint32_t size, Aseq *out);
void aseq_free(Aseq *a);

/* Draws a cel into an 8-bit frame (colour 0 / skips are transparent), clipped to the clip rectangle.
 * mirror_x flips horizontally. */
typedef struct { int x0, y0, x1, y1; } Clip;
void cel_draw(uint8_t *fb, int pitch, const Clip *clip, const AseqCel *c, int x, int y, int mirror_x);
/* while set, cel_draw maps every pixel through this 256-entry table (OMAnimation's colour swaps: the exe's
 * uses_OMAnimation_canvas_RowPointer, a list of (from, to) palette index pairs) */
extern const uint8_t *cel_remap;

/* RRGB -> 768-byte RGB palette */
void rrgb_to_pal(const uint8_t *data, uint32_t size, uint8_t pal[768]);

#endif
