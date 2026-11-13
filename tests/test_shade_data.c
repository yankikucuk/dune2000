/* The 8-bit colour tables (10-render/palettes.md). Retail loads the block
   from PALETTE.RES (0x453a87); the builders of the development path,
   applied to PALETTE.BIN patched with the exact house colours of
   COLOURS.BIN, give the same block byte for byte. (An 8-bit game's own
   palette holds the ramps without their lowest green bit, SetupSideColours
   0x44ace0 after the 5-6-5 conversion 0x44ae76; the shipped tables were
   made from the exact ramps, and retail loads them as they are.) Runs
   only with DUNE2000_DATA set. */
#include "data/file_bytes.h"
#include "data/game_tables.h"
#include "data/palette.h"
#include "render/shade.h"
#include "test_support.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* PALETTE.BIN with the exact 5-5-5 ramps in entries 128..255: the
   palette the shipped PALETTE.RES was computed from. */
static void apply_exact_house_colours(Palette *out, const Palette *base, const uint16_t colours[8][16])
{
    *out = *base;
    for (int colour = 0; colour < 8; colour++) {
        for (int i = 0; i < 16; i++) {
            uint16_t value = colours[colour][i];
            int index = 128 + colour * 16 + i;
            out->red[index] = (uint8_t)(((value >> 10) & 31) << 3);
            out->green[index] = (uint8_t)(((value >> 5) & 31) << 3);
            out->blue[index] = (uint8_t)((value & 31) << 3);
        }
    }
}

static int count_differences(const uint8_t *expected, const uint8_t *actual, size_t size)
{
    int differences = 0;
    for (size_t i = 0; i < size; i++) differences += expected[i] != actual[i];
    return differences;
}

int main(void)
{
    const char *directory = getenv("DUNE2000_DATA");
    if (directory == NULL) return 77;
    char path[1200];
    file_path_join(path, sizeof path, directory, "bin/PALETTE.BIN");
    Palette base;
    EXPECT(palette_load_file(path, &base));
    file_path_join(path, sizeof path, directory, "bin/COLOURS.BIN");
    FileBytes colours_file;
    EXPECT(file_bytes_read(path, &colours_file));
    uint16_t colours[8][16];
    EXPECT(colours_parse(colours_file.bytes, colours_file.size, colours));
    file_bytes_free(&colours_file);
    Palette palette;
    apply_exact_house_colours(&palette, &base, (const uint16_t (*)[16])colours);

    file_path_join(path, sizeof path, directory, "PALETTE.RES");
    FileBytes res;
    EXPECT(file_bytes_read(path, &res) && res.size == SHADE_CACHE_SIZE);
    ShadeTables *built = calloc(1, sizeof *built);
    shade_tables_build(built, &palette);
    int darken = count_differences(res.bytes + SHADE_BLOCK_DARKEN, &built->darken[0][0], 32 * 256);
    int lighten = count_differences(res.bytes + SHADE_BLOCK_LIGHTEN, &built->lighten[0][0], 32 * 256);
    int blend = count_differences(res.bytes + SHADE_BLOCK_BLEND, &built->blend[0][0], 256 * 256);
    int additive = count_differences(res.bytes + SHADE_BLOCK_ADDITIVE, &built->additive[0][0], 256 * 256);
    int half = count_differences(res.bytes + SHADE_BLOCK_HALF, built->half, 256);
    printf("built from PALETTE.BIN + COLOURS.BIN against PALETTE.RES: darken %d, lighten %d, blend %d, additive %d, half %d\n",
           darken, lighten, blend, additive, half);
    EXPECT(darken == 0 && lighten == 0 && blend == 0 && additive == 0 && half == 0);

    /* the cache is the block as it is */
    ShadeTables *loaded = calloc(1, sizeof *loaded);
    EXPECT(shade_tables_load_cache(loaded, path));
    EXPECT(memcmp(loaded->block, res.bytes, SHADE_CACHE_SIZE) == 0);
    EXPECT(&loaded->half[0] == &loaded->block[SHADE_BLOCK_HALF]);
    free(loaded);
    file_bytes_free(&res);
    free(built);
    return 0;
}
