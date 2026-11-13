/* The 8-bit colour tables (engine-spec-v2 10-render/palettes.md): the
   0x24100-byte '8-bit Palette block' that DoPaletteStuff (0x453920) loads
   from PALETTE.RES or builds from the game palette, the grey map of
   SetPalette (0x4a06c0) and the house remap tables (0x453aa6). The effect
   blitters of the 8-bit frame read these tables. */
#ifndef DUNE2000_RENDER_SHADE_H
#define DUNE2000_RENDER_SHADE_H

#include "data/palette.h"

#include <stdbool.h>
#include <stdint.h>

#define SHADE_LEVELS 32
#define SHADE_CACHE_SIZE 0x24100        /* PALETTE.RES, the whole block */

/* Offsets of the tables inside the block (0x45395b .. 0x45398b). */
#define SHADE_BLOCK_DARKEN 0x00000      /* gDarkenTables_78e090 */
#define SHADE_BLOCK_LIGHTEN 0x02000     /* gBrightenTables_78e094 */
#define SHADE_BLOCK_BLEND 0x04000       /* gBlendTable_78e098 */
#define SHADE_BLOCK_ADDITIVE 0x14000    /* gAddTable_78e08c */
#define SHADE_BLOCK_HALF 0x24000        /* gHalfTable_78e088 */

typedef struct ShadeTables {
    /* The block is one allocation in the original and the blitters index it
       with whole source bytes: a darken or brighten level above 31 reads on
       into the next table (BlitTImageSubtract 0x41b3dc, BlitTImageBrighten
       0x41b871, BlitTImageShade 0x419601). `block` gives those reads the
       same bytes; the named tables are views of it. */
    union {
        uint8_t block[SHADE_CACHE_SIZE];
        struct {
            uint8_t darken[SHADE_LEVELS][256];   /* row k: colour * (31 - k) / 32, row 0 identity (0x419a40) */
            uint8_t lighten[SHADE_LEVELS][256];  /* row k: colour moved k / 32 towards 63, row 0 identity (0x419b00) */
            uint8_t blend[256][256];             /* [j][i]: the 50 % mix; row 0 and column 0 identity (0x419bf0) */
            uint8_t additive[256][256];          /* [j][i]: channel sums saturated at 63 (0x419ca0) */
            uint8_t half[256];                   /* colour at half brightness (0x4199f0) */
        };
    };
    uint8_t grey[256];                   /* gGreyMap_510300: nearest(v, v, v), v = (R8 + G8 + B8) / 6 / 4 + 3 (0x4a074f) */
    uint8_t house[8][256];               /* gHouseRemap_6d1e90: identity, except 240..255 -> 128 + colour * 16 + i */
} ShadeTables;

/* Build every table from the patched 6-bit game palette, as the
   development path of DoPaletteStuff does (0x4539b2 .. 0x453a1c) and
   SetPalette for the grey map: every nearest-colour search covers the
   entries 2..255 (NearestColour 0x419d90 with 0, 0, 1). */
void shade_tables_build(ShadeTables *tables, const Palette *palette);

/* The retail path (0x453a5d): `gUseBinData_4e6cd4` is 1, so the block is
   read from PALETTE.RES as it is. Overwrites the block; false when the file
   is missing or of the wrong size, leaving the built tables. */
bool shade_tables_load_cache(ShadeTables *tables, const char *path);

#endif
