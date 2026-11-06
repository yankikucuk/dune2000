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

/* Nearest palette entry to a 6-bit RGB value (0x419d90): squared RGB
   distance over the entries first..limit-1, the first minimum wins. */
uint8_t palette_nearest_in_range(const Palette *palette, int red, int green, int blue, int first, int limit);

/* The in-game palette (0x44ace0): a copy of `base` whose entries 128..255 are the
   eight house colour blocks of COLOURS.BIN (RGB555, dark to light). */
void palette_apply_house_colours(Palette *out, const Palette *base, const uint16_t colours[8][16]);

/* The search used by the colour constants of 0x432aa0: entries 2..255. */
uint8_t palette_nearest_index(const Palette *palette, int red, int green, int blue);

#endif
