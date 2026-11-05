#include "data/aud.h"
#include "data/file_bytes.h"

#include <stdlib.h>
#include <string.h>

#define AUD_HEADER_SIZE 12
#define CHUNK_HEADER_SIZE 8
#define CHUNK_MARKER 0x0000deafu
#define COMPRESSION_IMA 99

static const int16_t STEP_TABLE[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107,
    118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
    6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};
static const int INDEX_TABLE[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

static uint16_t read_u16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t read_u32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

void ima_decode(ImaState *state, const uint8_t *data, size_t size, int16_t *out)
{
    for (size_t i = 0; i < size; i++) {
        for (int half = 0; half < 2; half++) {
            int nibble = half == 0 ? (data[i] & 0x0f) : (data[i] >> 4);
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
            *out++ = (int16_t)state->predictor;
        }
    }
}

bool aud_decode(const uint8_t *bytes, size_t size, PcmSound *out)
{
    memset(out, 0, sizeof *out);
    if (size < AUD_HEADER_SIZE) return false;
    out->sample_rate = read_u16(bytes);
    uint32_t compressed_size = read_u32(bytes + 2);
    uint32_t uncompressed_size = read_u32(bytes + 6);
    uint8_t flags = bytes[10];
    uint8_t compression = bytes[11];
    out->channels = (flags & 1) ? 2 : 1;
    bool sixteen_bit = (flags & 2) != 0;
    if (compression != COMPRESSION_IMA && compression != 0) return false;
    size_t sample_bytes = uncompressed_size + 2;
    int16_t *samples = calloc(sample_bytes / 2 + 2, sizeof *samples);
    if (samples == NULL) return false;
    size_t written = 0;
    size_t cursor = AUD_HEADER_SIZE;
    size_t end = AUD_HEADER_SIZE + compressed_size;
    if (end > size) end = size;
    ImaState state = {0, 0};
    while (cursor + CHUNK_HEADER_SIZE <= end) {
        uint16_t compressed = read_u16(bytes + cursor);
        uint16_t decoded = read_u16(bytes + cursor + 2);
        uint32_t marker = read_u32(bytes + cursor + 4);
        cursor += CHUNK_HEADER_SIZE;
        if (marker != CHUNK_MARKER || cursor + compressed > size) break;
        if (written + decoded > sample_bytes) break;
        if (compressed == decoded) {
            memcpy((uint8_t *)samples + written, bytes + cursor, decoded);
        } else {
            ima_decode(&state, bytes + cursor, compressed, (int16_t *)((uint8_t *)samples + written));
        }
        written += decoded;
        cursor += compressed;
    }
    if (!sixteen_bit) {
        /* 8-bit output is widened in place (no shipped file uses it) */
        for (size_t i = written; i-- > 0;) samples[i] = (int16_t)((((uint8_t *)samples)[i] - 128) << 8);
        out->frame_count = written / (size_t)out->channels;
    } else {
        out->frame_count = written / 2 / (size_t)out->channels;
    }
    out->samples = samples;
    return true;
}

bool aud_load(const char *path, PcmSound *out)
{
    FileBytes file;
    if (!file_bytes_read(path, &file)) return false;
    bool ok = aud_decode(file.bytes, file.size, out);
    file_bytes_free(&file);
    return ok;
}

void pcm_free(PcmSound *sound)
{
    free(sound->samples);
    memset(sound, 0, sizeof *sound);
}
