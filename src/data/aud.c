#include "data/aud.h"

#include <stdlib.h>
#include <string.h>

static const int16_t STEP_TABLE[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107,
    118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
    6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};
static const int INDEX_TABLE[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

/* One IMA step: the delta of gImaDelta_4e72bc[index * 16 + nibble] (the
   IMA step rule), the clamp to -0x8000..0x7fff, the next index of
   gImaNext_4e88fc (clamped to 0..88). */
static int16_t ima_step(ImaState *state, int nibble)
{
    int step = STEP_TABLE[state->step_index];
    int diff = step >> 3;
    if (nibble & 1) diff += step >> 2;
    if (nibble & 2) diff += step >> 1;
    if (nibble & 4) diff += step;
    if (nibble & 8) state->predictor -= diff; else state->predictor += diff;
    if (state->predictor > 32767) state->predictor = 32767;
    if (state->predictor < -32768) state->predictor = -32768;
    state->step_index += INDEX_TABLE[nibble & 7];
    if (state->step_index < 0) state->step_index = 0;
    if (state->step_index > 88) state->step_index = 88;
    return (int16_t)state->predictor;
}

void ima_decode_bytes(ImaState *state, const uint8_t *source, size_t available, uint32_t count, uint8_t *dest)
{
    uint32_t samples = count >> 1;
    for (uint32_t i = 0; i < samples; i++) {
        size_t byte_index = i >> 1;
        uint8_t byte = byte_index < available ? source[byte_index] : 0;
        int nibble = (i & 1) == 0 ? (byte & 0x0f) : (byte >> 4);
        uint16_t sample = (uint16_t)ima_step(state, nibble);
        dest[i * 2] = (uint8_t)sample;
        dest[i * 2 + 1] = (uint8_t)(sample >> 8);
    }
}

void ima_decode(ImaState *state, const uint8_t *data, size_t size, int16_t *out)
{
    for (size_t i = 0; i < size; i++) {
        for (int half = 0; half < 2; half++) {
            int nibble = half == 0 ? (data[i] & 0x0f) : (data[i] >> 4);
            *out++ = ima_step(state, nibble);
        }
    }
}

void pcm_free(PcmSound *sound)
{
    free(sound->samples);
    memset(sound, 0, sizeof *sound);
}
