/* Menu graphics from UI_GFX (spec 4.7, 11.2): 8-bit BMP files with their
   own palette and 16-bit TGA files, both converted to indexes of the game
   palette so the menu pages draw into the same 8-bit frame buffer as the
   game. Colour index 0 is transparent; the artwork marks transparent
   pixels with magenta (255, 0, 255), which the converter maps to 0. */
#ifndef DUNE2000_DATA_UI_IMAGE_H
#define DUNE2000_DATA_UI_IMAGE_H

#include "data/palette.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct UiImage {
    int width, height;
    uint8_t *pixels;        /* game palette indexes, row major, 0 transparent */
} UiImage;

/* The nearest-colour cache of a palette: 15-bit RGB -> index, filled on demand. */
typedef struct PaletteMatcher {
    const Palette *palette;
    uint8_t *lookup;        /* 32768 entries, 0 = not computed yet (index 0 is never returned) */
} PaletteMatcher;

void palette_matcher_init(PaletteMatcher *matcher, const Palette *palette);
void palette_matcher_free(PaletteMatcher *matcher);
/* Nearest palette entry among 1..255 for 8-bit channel values. */
uint8_t palette_matcher_index(PaletteMatcher *matcher, int red, int green, int blue);

/* Decode a BMP (8-bit, uncompressed) or a TGA (16-bit, type 2, or 8-bit colour-mapped type 1). */
bool ui_image_parse(const uint8_t *bytes, size_t size, PaletteMatcher *matcher, UiImage *out);

/* Find "<name>.bmp" or "<name>.tga" under <directory>/UI_GFX, ignoring case,
   trying "<name>-8.bmp" first (the 8-bit title screen ships that way). */
bool ui_image_load(const char *data_directory, const char *name, PaletteMatcher *matcher, UiImage *out);

void ui_image_free(UiImage *image);

#endif
