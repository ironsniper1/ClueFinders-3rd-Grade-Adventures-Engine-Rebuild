/* Smacker (SMK2 / SMK4) movies: video frames, palette and the first audio track.
 * Ported from this project's smacker.js, which was checked frame by frame against the game's own Smackw32.dll
 * (_decomp/tools/SmackRef.ps1 -> _decomp/output/smkref/<movie>.ref.txt; `cf3 --smktest` repeats that check here).
 *
 * File (little-endian): "SMK2"|"SMK4", w, h, frames, frameRate (>0 ms per frame, <0 in 1/100000 s, 0 = 10 fps),
 * flags, audioSize[7], treesSize, mmapSize, mclrSize, fullSize, typeSize, audioRate[7], pad,
 * frameSize[frames] (low 2 bits are flags), frameType[frames] (bit 0 palette, bit 1+i audio track i),
 * Huffman trees (treesSize bytes), frames: [palette chunk] [audio chunk per track: u32 size, data] [video bits]. */
#ifndef CF3_SMK_H
#define CF3_SMK_H
#include <stdint.h>
#include <stddef.h>

typedef struct { uint32_t *tbl; int n; int last[3]; } SmkTree;

typedef struct Smk {
    uint8_t *data; size_t size;
    int w, h, frames, v4;
    double ms_per_frame;
    uint32_t *frame_off, *frame_size;
    uint8_t *frame_type;
    uint32_t audio_rate[7];
    SmkTree mmap, mclr, full, type;
    uint8_t *pixels;            /* w * h palette indexes of the last decoded frame */
    uint8_t pal[768];           /* its palette, 8-bit RGB */
    int next;                   /* next frame to decode */
    /* audio track 0, decoded whole when the movie opens (NULL if it has none) */
    uint8_t *audio; uint32_t audio_bytes; int audio_hz, audio_bits, audio_channels;
} Smk;

Smk *smk_open(const char *path);
Smk *smk_open_buffer(uint8_t *data, size_t size);   /* takes ownership of data (malloc'd) */
void smk_close(Smk *s);
/* Decodes frame i (frames depend on the previous one: going back rewinds to frame 0). 0 on success. */
int smk_decode(Smk *s, int i);
uint32_t smk_crc32(const uint8_t *p, size_t n);

#endif
