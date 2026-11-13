/* Westwood VQA films as the retail movie code reads them (engine-spec-v2
   13-movies/vqa-format.md): IFF "FORM" / "WVQA" with a VQHD header,
   640 x 400 pictures in 4 x 4 or 4 x 2 blocks of 15-bit colour, 15 frames
   per second, 22,050 Hz mono IMA ADPCM sound. Per frame: [VQFL] SN2J SND2
   VQFR. SN2J sets the IMA index and predictor (SetImaState 0x4ac586), SND2
   is decoded with DecodeIma (0x4ac5a0). A codebook (CBFZ) read in a VQFL
   is the codebook of its own frame (LoadFrame 0x4a4e0f / 0x4a5049), as is
   the CBFZ of the first VQFR. The pointer stream (VPRZ packed, VPTR plain)
   is drawn by DrawBlocksRle4x4 0x4abca0 / DrawBlocksRle4x2 0x4ac1a0.
   Packed parts use Decompress_4ac9d4 (LCW), with relative copies when the
   first byte is 0. */
#ifndef DUNE2000_DATA_VQA_H
#define DUNE2000_DATA_VQA_H

#include "data/aud.h"
#include "data/file_bytes.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct VqaMovie {
    FileBytes file;
    size_t offset;                 /* the next top-level chunk */
    int width, height;
    int block_width, block_height;
    int fps;
    int frame_count;
    int audio_rate;                /* 0 without sound */
    uint8_t *codebook;             /* block_width * block_height 15-bit pixels per entry */
    size_t codebook_size;
    uint8_t *pending_codebook;     /* from the frame's VQFL, used by that frame's VQFR */
    size_t pending_size;
    uint8_t *scratch;              /* decompressed commands */
    size_t scratch_capacity;
    uint16_t *pixels;              /* the current picture, 15-bit RGB (0RRRRRGGGGGBBBBB) */
    ImaState ima;
    int16_t *audio;                /* the sound of the last frame, mono */
    int audio_samples;
    int audio_capacity;
    int frame;                     /* frames decoded */
} VqaMovie;

/* LCW / Format80 into dst; returns the bytes written (0 on a malformed stream). */
size_t lcw_decompress(const uint8_t *source, size_t source_size, uint8_t *destination, size_t capacity);

bool vqa_open(const char *path, VqaMovie *out);
/* Decode the next frame (and the sound in front of it); false at the end. */
bool vqa_next_frame(VqaMovie *movie);
void vqa_close(VqaMovie *movie);

/* FrameTiming (0x4a82a0): the movie clock tick (1/60 s, GetClock 0x4aa360)
   from which frame `frame` (0 first) may be shown: frame * 60 / fps. */
long vqa_frame_due(int frame, int fps);

/* SoundClock (0x401000): the film's sound played so far as movie clock
   ticks, so the picture follows the sound. */
long vqa_sound_clock(long played_samples, int rate);

#endif
