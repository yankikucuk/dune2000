/* Westwood .AUD files (spec 5.2): IMA ADPCM chunks decoded to 16-bit PCM. */
#ifndef DUNE2000_DATA_AUD_H
#define DUNE2000_DATA_AUD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct PcmSound {
    int16_t *samples;       /* interleaved when stereo */
    size_t frame_count;
    int sample_rate;
    int channels;
} PcmSound;

/* Decode a whole .AUD image. Returns false on a bad header or chunk marker. */
bool aud_decode(const uint8_t *bytes, size_t size, PcmSound *out);
bool aud_load(const char *path, PcmSound *out);
void pcm_free(PcmSound *sound);

/* The IMA ADPCM decoder state kept across chunks (0x4ac5a0). */
typedef struct ImaState {
    int32_t predictor;
    int step_index;
} ImaState;

/* Decode `size` bytes of nibbles (low nibble first) into 2 * size samples. */
void ima_decode(ImaState *state, const uint8_t *data, size_t size, int16_t *out);

#endif
