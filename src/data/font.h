/* Bitmap fonts (spec 4.5): <name>.FNT glyphs, the optional <name>.FPL
   colour palette and the FONT.BIN character map. */
#ifndef DUNE2000_DATA_FONT_H
#define DUNE2000_DATA_FONT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FONT_GLYPH_COUNT 256

typedef struct Glyph {
    int32_t width, height;
    const uint8_t *pixels;     /* 8-bit values: 0 transparent, else a shade (FONT.FNT 1, FONTCOL.FNT 1..14) */
} Glyph;

typedef struct Font {
    uint8_t *bytes;            /* owned copy of the .FNT file */
    uint8_t space_advance;     /* record +1 */
    uint8_t first_character;   /* record +2 */
    uint8_t spacing;           /* record +3 */
    int32_t line_height;       /* record +4 */
    Glyph glyphs[FONT_GLYPH_COUNT];
    bool has_palette;
    uint8_t palette_red[256], palette_green[256], palette_blue[256];   /* .FPL, 8-bit per channel */
} Font;

bool font_parse(const uint8_t *bytes, size_t size, Font *out);
bool font_load(const char *fnt_path, const char *fpl_path_or_null, Font *out);
void font_free(Font *font);

/* FONT.BIN: character -> glyph index. */
bool font_map_parse_file(const char *path, uint8_t out[256]);

/* The glyph of a character through the map; NULL for an empty glyph. */
const Glyph *font_glyph(const Font *font, const uint8_t map[256], unsigned char character);

/* TextWidth (0x4160d0): every character goes through the map; a mapped
   space advances by the space width, any other glyph by its width plus
   the spacing (an empty glyph, a fault in the original, by the spacing). */
int font_string_width(const Font *font, const uint8_t map[256], const char *text);

#endif
