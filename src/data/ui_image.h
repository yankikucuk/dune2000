/* Menu graphics from UI_GFX (spec 4.7, 11.2): 16-bit TGA files (what the
   retail menus show) and 8-bit BMP files with their own palette. The source
   colours are kept, and the pixels are indexes of whichever palette the page
   is shown with (the menu palette, or the in-game one for pages over a
   game). Index 0 is transparent; the artwork marks transparent pixels with
   magenta (255, 0, 255, or 0x7c1f in 16-bit files). */
#ifndef DUNE2000_DATA_UI_IMAGE_H
#define DUNE2000_DATA_UI_IMAGE_H

#include "data/palette.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct UiImage {
    int width, height;
    uint8_t *pixels;        /* palette indexes, row major, 0 transparent */
    uint8_t *rgba;          /* the source colours, alpha 0 where transparent */
    uint16_t *rgb15;        /* the source colours in 5:5:5 for 16-bit mode, bit 15 set where transparent */
    uint8_t *indices;       /* an 8-bit BMP's own pixel values (the 8-bit hit test reads 0 as a hole), NULL for a TGA */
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

/* Decode a BMP (8-bit, uncompressed, bottom-up) or a TGA (16-bit 5-5-5 pixels after the
   18-byte header, bottom-up; LoadTGA 0x416780). Other depths are refused. */
bool ui_image_parse(const uint8_t *bytes, size_t size, PaletteMatcher *matcher, UiImage *out);

/* Map the source colours to another palette. */
void ui_image_requantize(UiImage *image, PaletteMatcher *matcher);

/* Load "<name><suffix>" (".tga" or ".bmp") from <directory>/UI_GFX, ignoring case. */
bool ui_image_load_file(const char *data_directory, const char *name, const char *suffix, PaletteMatcher *matcher,
                        UiImage *out);

/* Find "<name>.tga", else "<name>.bmp", else "<name>-8.bmp" under <directory>/UI_GFX, ignoring case. */
bool ui_image_load(const char *data_directory, const char *name, PaletteMatcher *matcher, UiImage *out);

void ui_image_free(UiImage *image);

#endif
