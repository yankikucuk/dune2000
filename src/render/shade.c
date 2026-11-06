#include "render/shade.h"

#define SEARCH_LIMIT 240   /* house colours 240..255 are excluded from the search */

void shade_tables_build(ShadeTables *tables, const Palette *palette)
{
    for (int c = 0; c < 256; c++) {
        int red = palette->red[c] >> 2;
        int green = palette->green[c] >> 2;
        int blue = palette->blue[c] >> 2;
        tables->darken[0][c] = (uint8_t)c;
        for (int level = 1; level < SHADE_LEVELS; level++) {
            int scale = SHADE_LEVELS - 1 - level;
            tables->darken[level][c] = palette_nearest_in_range(palette, red * scale / SHADE_LEVELS,
                                                                green * scale / SHADE_LEVELS,
                                                                blue * scale / SHADE_LEVELS, 0, SEARCH_LIMIT);
        }
        for (int level = 0; level < SHADE_LEVELS; level++) {
            tables->lighten[level][c] = palette_nearest_in_range(palette, red + (63 - red) * level / SHADE_LEVELS,
                                                                 green + (63 - green) * level / SHADE_LEVELS,
                                                                 blue + (63 - blue) * level / SHADE_LEVELS, 0, SEARCH_LIMIT);
        }
        tables->half[c] = palette_nearest_in_range(palette, red / 2, green / 2, blue / 2, 0, SEARCH_LIMIT);
    }
    /* the sprites keep their house pixels at 240..255; each side colour owns the
       palette block 128 + colour * 16 (0x44ace0 fills it from COLOURS.BIN) */
    for (int colour = 0; colour < 8; colour++) {
        for (int c = 0; c < 256; c++) tables->house[colour][c] = (uint8_t)c;
        for (int i = 0; i < 16; i++) tables->house[colour][240 + i] = (uint8_t)(128 + colour * 16 + i);
    }
}
