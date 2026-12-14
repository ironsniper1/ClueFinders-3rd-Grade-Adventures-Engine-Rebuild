/* Sound: WAVE resources (RIFF WAV, mostly 8-bit mono 22050 Hz) mixed to the platform's audio stream. */
#ifndef CF3_SND_H
#define CF3_SND_H
#include <stdint.h>

void snd_init(void);
/* Plays WAVE resource id; loop = repeat until stopped. Returns a handle (> 0) or 0 if the sound is missing. */
int snd_play(uint32_t wave_id, int loop, int volume /* 0..256 */);
/* Plays raw PCM (8-bit unsigned or 16-bit signed, mono or stereo); data must stay alive while it plays. */
int snd_play_pcm(const uint8_t *data, uint32_t bytes, int rate, int bits, int channels, int loop, int volume);
void snd_stop(int handle);
int snd_playing(int handle);
/* duration in ms of a WAVE resource (0 if missing) */
uint32_t snd_length_ms(uint32_t wave_id);
void snd_stop_all(void);
/* pauses every sound playing now (sounds started afterwards play); resume restarts them. Movies and dialogs do
 * this; the calls nest, each resume restarting what its own pause stopped. */
void snd_pause_all(void);
void snd_resume_all(void);
/* playback position of a sound in ms of its own data, or -1 when it has ended */
int64_t snd_pos_ms(int handle);
/* headless: advance playback by ms (no audio device there) */
void snd_advance(uint32_t ms);

#endif
