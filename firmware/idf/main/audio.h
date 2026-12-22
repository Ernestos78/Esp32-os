#pragma once
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

bool audio_init(int sck, int ws, int sd);
float audio_read(int16_t *out, int n);

/* Drop whatever the DMA still holds and reset the DC/AGC state, so every capture
   starts clean (no click, no stale echo of the previous utterance). */
void audio_reset(void);
/* Peak level of the last block, gain applied by the AGC (for diagnostics). */
float audio_gain(void);

bool wake_init(void);
int wake_chunk(void);
bool wake_detect(int16_t *chunk);

int audio_record(int16_t *pcm, int maxSamples, int waitMs, float *noise);
float audio_last_level(void);   // loudness of the last recorded block (for the MIC animation)

#ifdef __cplusplus
}
#endif
