/* Westwood .AUD files and the IMA ADPCM codec (engine-spec-v2
   11-audio/ima-adpcm.md): a 12-byte header the game never reads, then
   chunks {u16 in, u16 out, u32 0xdeaf, in bytes}, raw 16-bit PCM when
   in == out, IMA ADPCM otherwise. The speech and music streamers in
   src/audio walk the chunks themselves (0x4588e0, 0x458c00). */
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

/* Release the samples of a PcmSound. Safe on a zeroed struct. */
void pcm_free(PcmSound *sound);

/* The IMA ADPCM decoder state kept across chunks (pred_14 and index_22
   of the 0x3c-byte record; InitIma 0x4ac540 clears both). */
typedef struct ImaState {
    int32_t predictor;
    int step_index;
} ImaState;

/* Decode `size` bytes of nibbles (low nibble first) into 2 * size samples. */
void ima_decode(ImaState *state, const uint8_t *data, size_t size, int16_t *out);

/* DecodeIma (0x4ac5a0) for 16-bit mono: `count` output bytes give
   count / 2 little-endian samples at `dest`, the nibbles taken low first
   from `source`. An odd byte of `count` is ignored. With an odd sample
   count the last nibble is the low one of the next byte, which may lie
   past the chunk (faithful: the original reads whatever its buffer
   holds there). Source bytes at or beyond `available` read as 0 (the
   original would read past its buffer). */
void ima_decode_bytes(ImaState *state, const uint8_t *source, size_t available, uint32_t count, uint8_t *dest);

#endif
