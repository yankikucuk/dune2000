#include "render/shade.h"
#include "data/file_bytes.h"

#include <string.h>

/* NearestColour (0x419d90) as every table builder calls it: (r, g, b,
   palette, 0, 0, 1), so the candidates are the entries 2..255 and a tie
   keeps the lower index. */
static uint8_t nearest(const Palette *palette, int red, int green, int blue)
{
    return palette_nearest_in_range(palette, red & 0xff, green & 0xff, blue & 0xff, 2, 256);
}

/* The 6-bit channels of an entry (gPalette_794170 holds 6-bit values; the
   port keeps them shifted left by two). */
static int red6(const Palette *palette, int i) { return palette->red[i] >> 2; }
static int green6(const Palette *palette, int i) { return palette->green[i] >> 2; }
static int blue6(const Palette *palette, int i) { return palette->blue[i] >> 2; }

/* MakeHalfTable (0x4199f0). */
static void build_half(ShadeTables *tables, const Palette *palette)
{
    for (int i = 0; i < 256; i++) {
        tables->half[i] = nearest(palette, red6(palette, i) >> 1, green6(palette, i) >> 1, blue6(palette, i) >> 1);
    }
}

/* MakeDarkenTables (0x419a40) with 32 levels: row 0 is the identity, row k
   scales by (32 - 1 - k) / 32, so row 31 is black and 31/32 never occurs. */
static void build_darken(ShadeTables *tables, const Palette *palette)
{
    for (int i = 0; i < 256; i++) tables->darken[0][i] = (uint8_t)i;
    for (int level = 1; level < SHADE_LEVELS; level++) {
        int scale = SHADE_LEVELS - 1 - level;
        for (int i = 0; i < 256; i++) {
            tables->darken[level][i] = nearest(palette, red6(palette, i) * scale / SHADE_LEVELS,
                                               green6(palette, i) * scale / SHADE_LEVELS,
                                               blue6(palette, i) * scale / SHADE_LEVELS);
        }
    }
}

/* MakeBrightenTables (0x419b00) with 32 levels: row k moves each channel
   k / 32 of the way to 63 (the additions are bytes). */
static void build_brighten(ShadeTables *tables, const Palette *palette)
{
    for (int i = 0; i < 256; i++) tables->lighten[0][i] = (uint8_t)i;
    for (int level = 1; level < SHADE_LEVELS; level++) {
        for (int i = 0; i < 256; i++) {
            int red = red6(palette, i), green = green6(palette, i), blue = blue6(palette, i);
            tables->lighten[level][i] = nearest(palette, (uint8_t)(red + (63 - red) * level / SHADE_LEVELS),
                                                (uint8_t)(green + (63 - green) * level / SHADE_LEVELS),
                                                (uint8_t)(blue + (63 - blue) * level / SHADE_LEVELS));
        }
    }
}

/* MakeBlendTable (0x419bf0): the 50 % mix of colours j (row) and i
   (column); then row 0 and column 0 become the identity. */
static void build_blend(ShadeTables *tables, const Palette *palette)
{
    for (int j = 0; j < 256; j++) {
        for (int i = 0; i < 256; i++) {
            tables->blend[j][i] = nearest(palette, (red6(palette, i) + red6(palette, j)) / 2,
                                          (green6(palette, j) + green6(palette, i)) / 2,
                                          (blue6(palette, i) + blue6(palette, j)) / 2);
        }
    }
    for (int i = 0; i < 256; i++) {
        tables->blend[0][i] = (uint8_t)i;
        tables->blend[i][0] = (uint8_t)i;
    }
}

/* MakeAddTable (0x419ca0): channel sums saturated at 63. */
static void build_additive(ShadeTables *tables, const Palette *palette)
{
    for (int j = 0; j < 256; j++) {
        for (int i = 0; i < 256; i++) {
            int red = red6(palette, i) + red6(palette, j);
            int green = green6(palette, j) + green6(palette, i);
            int blue = blue6(palette, i) + blue6(palette, j);
            tables->additive[j][i] = nearest(palette, red >= 63 ? 63 : red, green >= 63 ? 63 : green, blue >= 63 ? 63 : blue);
        }
    }
}

/* The grey map of SetPalette (0x4a074f): from the PALETTEENTRY values
   (6-bit << 2), v = (uint8_t)((red + green + blue) / 6) >> 2, plus 3. */
static void build_grey(ShadeTables *tables, const Palette *palette)
{
    for (int i = 0; i < 256; i++) {
        int sum = palette->red[i] + palette->green[i] + palette->blue[i];
        int value = ((uint8_t)(sum / 6) >> 2) + 3;
        tables->grey[i] = nearest(palette, value, value, value);
    }
}

/* The eight house remap tables and their order (0x453aa6 .. 0x453ae6). */
static void build_house(ShadeTables *tables)
{
    for (int colour = 0; colour < 8; colour++) {
        for (int i = 0; i < 256; i++) tables->house[colour][i] = (uint8_t)i;
        for (int i = 0; i < 16; i++) tables->house[colour][0xf0 + i] = (uint8_t)(((colour + 8) << 4) + i);
    }
}

void shade_tables_build(ShadeTables *tables, const Palette *palette)
{
    build_half(tables, palette);
    build_additive(tables, palette);
    build_darken(tables, palette);
    build_brighten(tables, palette);
    build_blend(tables, palette);
    build_grey(tables, palette);
    build_house(tables);
}

bool shade_tables_load_cache(ShadeTables *tables, const char *path)
{
    FileBytes file;
    if (!file_bytes_read(path, &file)) return false;
    bool fits = file.size == SHADE_CACHE_SIZE;
    if (fits) memcpy(tables->block, file.bytes, SHADE_CACHE_SIZE);
    file_bytes_free(&file);
    return fits;
}
