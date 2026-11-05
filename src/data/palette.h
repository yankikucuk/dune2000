/* PALETTE.BIN reader (spec 4.4): 256 entries of 6-bit RGB. */
#ifndef DUNE2000_DATA_PALETTE_H
#define DUNE2000_DATA_PALETTE_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

typedef struct Palette {
    uint8_t red[256];   /* 0..255 (file values 0..63 shifted left by 2) */
    uint8_t green[256];
    uint8_t blue[256];
} Palette;

/* Parse the 768-byte PALETTE.BIN image. Returns false when the size is wrong. */
bool palette_parse(const uint8_t *bytes, size_t size, Palette *out);

/* Load PALETTE.BIN from disk. */
bool palette_load_file(const char *path, Palette *out);

#endif
