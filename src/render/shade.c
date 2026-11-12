#include "render/shade.h"
#include "data/file_bytes.h"

#include <string.h>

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
        int grey = (red + green + blue) / 3 + 3;
        if (grey > 63) grey = 63;
        tables->grey[c] = palette_nearest_in_range(palette, grey, grey, grey, 0, SEARCH_LIMIT);
    }
    /* the 50 % blend and the additive tables (PALETTE.RES +0x4000 / +0x14000) */
    for (int a = 0; a < 256; a++) {
        int ra = palette->red[a] >> 2, ga = palette->green[a] >> 2, ba = palette->blue[a] >> 2;
        for (int b = a; b < 256; b++) {
            int rb = palette->red[b] >> 2, gb = palette->green[b] >> 2, bb = palette->blue[b] >> 2;
            uint8_t mixed = palette_nearest_in_range(palette, (ra + rb) / 2, (ga + gb) / 2, (ba + bb) / 2, 0, SEARCH_LIMIT);
            tables->blend[a][b] = tables->blend[b][a] = mixed;
            int r = ra + rb > 63 ? 63 : ra + rb, g = ga + gb > 63 ? 63 : ga + gb, bl = ba + bb > 63 ? 63 : ba + bb;
            uint8_t sum = palette_nearest_in_range(palette, r, g, bl, 0, SEARCH_LIMIT);
            tables->additive[a][b] = tables->additive[b][a] = sum;
        }
    }
    for (int c = 0; c < 256; c++) {
        tables->blend[0][c] = (uint8_t)c;
        tables->blend[c][0] = (uint8_t)c;
    }
    /* the sprites keep their house pixels at 240..255; each side colour owns the
       palette block 128 + colour * 16 (0x44ace0 fills it from COLOURS.BIN) */
    for (int colour = 0; colour < 8; colour++) {
        for (int c = 0; c < 256; c++) tables->house[colour][c] = (uint8_t)c;
        for (int i = 0; i < 16; i++) tables->house[colour][240 + i] = (uint8_t)(128 + colour * 16 + i);
    }
}

bool shade_tables_load_cache(ShadeTables *tables, const char *path)
{
    FileBytes file;
    if (!file_bytes_read(path, &file)) return false;
    bool fits = file.size == SHADE_CACHE_SIZE;
    if (fits) {
        memcpy(tables->darken, file.bytes + 0x00000, sizeof tables->darken);
        memcpy(tables->lighten, file.bytes + 0x02000, sizeof tables->lighten);
        memcpy(tables->blend, file.bytes + 0x04000, sizeof tables->blend);
        memcpy(tables->additive, file.bytes + 0x14000, sizeof tables->additive);
        memcpy(tables->half, file.bytes + 0x24000, sizeof tables->half);
    }
    file_bytes_free(&file);
    return fits;
}
