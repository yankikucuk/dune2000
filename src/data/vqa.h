/* Westwood VQA movies as Dune 2000 ships them (spec 4.6): IFF "FORM"/"WVQA"
   with a VQHD header, version 2 "hicolor" frames of 640 x 400 in 4 x 2 or
   4 x 4 blocks of 15-bit colour, 15 frames per second, and 22,050 Hz mono
   IMA ADPCM sound. Per frame: SN2J (ignored) + SND2 sound, then VQFR with
   an optional full codebook (CBFZ) and the block commands (VPRZ, or VPTR
   uncompressed). VQFL chunks carry a replacement codebook that takes
   effect from the next frame. Compressed parts use LCW (Format80), with
   relative copies when the first byte is 0. The block commands follow the
   game's own unpacker (Unvqtblc.cpp 0x488c20). */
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
    uint8_t *pending_codebook;     /* from VQFL, used from the next frame */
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

#endif
