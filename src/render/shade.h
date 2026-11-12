/* Shade lookup tables (spec 4.4, PALETTE.RES rebuilt from the palette by
   DoPaletteStuff 0x453920): used by the shade blits of the 8-bit renderer. */
#ifndef DUNE2000_RENDER_SHADE_H
#define DUNE2000_RENDER_SHADE_H

#include "data/palette.h"

#include <stdbool.h>
#include <stdint.h>

#define SHADE_LEVELS 32
#define SHADE_CACHE_SIZE 0x24100        /* PALETTE.RES */

typedef struct ShadeTables {
    uint8_t darken[SHADE_LEVELS][256];   /* row i: nearest(c * (31 - i) / 32), row 0 identity */
    uint8_t lighten[SHADE_LEVELS][256];  /* nearest(c + (63 - c) * i / 32) */
    uint8_t half[256];                   /* nearest(c / 2), shadows */
    uint8_t grey[256];                   /* nearest(g, g, g), g = (R + G + B) / 3 + 3 (0x510300, 0x41a810) */
    uint8_t blend[256][256];             /* [a][b]: nearest((pal[a] + pal[b]) / 2); [0][b] = b, [a][0] = a (0x419bf0) */
    uint8_t additive[256][256];          /* [a][b]: nearest(min(63, pal[a] + pal[b])) per channel (0x419ca0) */
    uint8_t house[8][256];               /* identity, except 240..255 -> 128 + colour * 16 + i (DoPaletteStuff 0x6d1e90) */
} ShadeTables;

/* Build the tables; nearest-colour searches cover the first 240 entries. */
void shade_tables_build(ShadeTables *tables, const Palette *palette);

/* The retail game loads darken, lighten, blend, additive and half from the
   shipped cache PALETTE.RES (0x453a87: 0x4e6cd4 is set, so it never
   rebuilds them; the rebuilt tables differ in thousands of entries).
   Overwrites those five tables; false when the file is missing or of the
   wrong size, leaving the rebuilt ones. */
bool shade_tables_load_cache(ShadeTables *tables, const char *path);

#endif
