/* Sound mixer (see snd.h). */
#include "snd.h"
#include "grp.h"
#include "platform.h"
#include "common.h"
#include <string.h>

#define RATE 22050
#define NCH 16

typedef struct {
    int handle;
    const uint8_t *data; uint32_t frames;
    int bits, channels, loop, volume, paused;
    uint32_t step;          /* 16.16 source frames per output frame */
    uint64_t pos;           /* 16.16 */
} Chan;

static Chan ch[NCH];
static int next_handle = 1, started, headless;
static int clocked;       /* no audio device mixing (headless, or none opened): positions move with the clock */

static int sample(const Chan *c, uint32_t i, int side) {
    int k = c->channels == 2 ? side : 0;
    if (c->bits == 8) return ((int)c->data[i * c->channels + (uint32_t)k] - 128) << 8;
    const uint8_t *p = c->data + 2 * (i * c->channels + (uint32_t)k);
    return (int16_t)le16(p);
}

static void mix(int16_t *out, int frames, void *user) {
    (void)user;
    for (int f = 0; f < frames; f++) {
        int l = 0, r = 0;
        for (int i = 0; i < NCH; i++) {
            Chan *c = &ch[i];
            if (!c->handle || c->paused) continue;
            uint32_t idx = (uint32_t)(c->pos >> 16);
            if (idx >= c->frames) {
                if (c->loop && c->frames) { c->pos = 0; idx = 0; } else { c->handle = 0; continue; }
            }
            l += sample(c, idx, 0) * c->volume >> 8;
            r += sample(c, idx, 1) * c->volume >> 8;
            c->pos += c->step;
        }
        out[2 * f] = (int16_t)(l > 32767 ? 32767 : l < -32768 ? -32768 : l);
        out[2 * f + 1] = (int16_t)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
    }
}

void snd_init(void) {
    if (started) return;
    started = 1;
    headless = plat_running_headless();
    clocked = headless;
    if (!headless && plat_audio_start(RATE, mix, NULL) != 0) {
        log_msg("snd: no audio device; sounds are silent");
        clocked = 1;            /* movies and waits follow the sounds' positions: keep them moving */
    }
}

/* RIFF WAV: finds fmt and data */
static int parse_wav(const uint8_t *d, uint32_t n, const uint8_t **pcm, uint32_t *bytes, int *rate, int *bits, int *chans) {
    if (n < 12 || memcmp(d, "RIFF", 4) || memcmp(d + 8, "WAVE", 4)) return -1;
    uint32_t p = 12; int have_fmt = 0;
    while (p + 8 <= n) {
        uint32_t len = le32(d + p + 4);
        if (!memcmp(d + p, "fmt ", 4) && len >= 16) {
            *chans = le16(d + p + 10); *rate = (int)le32(d + p + 12); *bits = le16(d + p + 22); have_fmt = 1;
        } else if (!memcmp(d + p, "data", 4)) {
            if (!have_fmt) return -1;
            *pcm = d + p + 8; *bytes = len > n - p - 8 ? n - p - 8 : len;
            return 0;
        }
        p += 8 + len + (len & 1);
    }
    return -1;
}

int snd_play_pcm(const uint8_t *data, uint32_t bytes, int rate, int bits, int channels, int loop, int volume) {
    snd_init();
    if ((bits != 8 && bits != 16) || channels < 1 || channels > 2 || rate <= 0) return 0;
    plat_audio_lock(1);
    int slot = -1;
    for (int i = 0; i < NCH; i++) if (!ch[i].handle) { slot = i; break; }
    if (slot < 0) slot = 0;                         /* all busy: replace the oldest slot */
    Chan *c = &ch[slot];
    c->data = data; c->bits = bits; c->channels = channels;
    c->frames = bytes / (uint32_t)(bits / 8 * channels);
    c->loop = loop; c->volume = volume;
    c->step = (uint32_t)(((uint64_t)rate << 16) / RATE);
    c->pos = 0; c->paused = 0;
    c->handle = next_handle++;
    int h = c->handle;
    plat_audio_lock(0);
    return h;
}

int snd_play(uint32_t id, int loop, int volume) {
    const Res *r = grp_find(T_WAVE, id);
    if (!r) { log_msg("snd: WAVE %u not found", id); return 0; }
    const uint8_t *pcm; uint32_t bytes; int rate, bits, chans;
    if (parse_wav(r->data, r->size, &pcm, &bytes, &rate, &bits, &chans) != 0) { log_msg("snd: WAVE %u: not a WAV", id); return 0; }
    return snd_play_pcm(pcm, bytes, rate, bits, chans, loop, volume);
}

uint32_t snd_length_ms(uint32_t id) {
    const Res *r = grp_find(T_WAVE, id);
    const uint8_t *pcm; uint32_t bytes; int rate, bits, chans;
    if (!r || parse_wav(r->data, r->size, &pcm, &bytes, &rate, &bits, &chans) != 0) return 0;
    return (uint32_t)((uint64_t)bytes * 1000 / ((uint32_t)rate * (uint32_t)(bits / 8 * chans)));
}

void snd_stop(int h) {
    if (h <= 0) return;
    plat_audio_lock(1);
    for (int i = 0; i < NCH; i++) if (ch[i].handle == h) ch[i].handle = 0;
    plat_audio_lock(0);
}

int snd_playing(int h) {
    if (h <= 0) return 0;
    for (int i = 0; i < NCH; i++) if (ch[i].handle == h) return 1;
    return 0;
}

void snd_stop_all(void) {
    plat_audio_lock(1);
    for (int i = 0; i < NCH; i++) ch[i].handle = 0;
    plat_audio_lock(0);
}

void snd_advance(uint32_t ms) {
    if (!clocked) return;
    for (int i = 0; i < NCH; i++) {
        Chan *c = &ch[i];
        if (!c->handle || c->paused) continue;
        c->pos += (uint64_t)c->step * RATE * ms / 1000;
        if ((uint32_t)(c->pos >> 16) >= c->frames) { if (c->loop && c->frames) c->pos %= ((uint64_t)c->frames << 16); else c->handle = 0; }
    }
}

/* pauses nest (a dialog over a movie): a sound remembers the level that paused it, and comes back with that level */
static int pause_level;
void snd_pause_all(void) {
    plat_audio_lock(1);
    pause_level++;
    for (int i = 0; i < NCH; i++) if (ch[i].handle && !ch[i].paused) ch[i].paused = pause_level;
    plat_audio_lock(0);
}

void snd_resume_all(void) {
    plat_audio_lock(1);
    for (int i = 0; i < NCH; i++) if (ch[i].paused >= pause_level) ch[i].paused = 0;
    if (pause_level > 0) pause_level--;
    plat_audio_lock(0);
}

int64_t snd_pos_ms(int h) {
    if (h <= 0) return -1;
    int64_t r = -1;
    plat_audio_lock(1);
    for (int i = 0; i < NCH; i++)
        if (ch[i].handle == h) { r = (int64_t)(((ch[i].pos >> 16) * 1000) / (uint64_t)(((uint64_t)ch[i].step * RATE) >> 16 ? ((uint64_t)ch[i].step * RATE) >> 16 : 1)); break; }
    plat_audio_lock(0);
    return r;
}