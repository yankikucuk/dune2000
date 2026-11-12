#include "interface/menu_palette.h"

#include <string.h>

int menu_palette_named_index(int row)
{
    return row >= 1 && row <= MENU_NAMED_COLOURS ? row : -1;
}

void menu_palette_build(Palette *out, const UibTable *colours)
{
    memset(out, 0, sizeof *out);
    int named = colours != NULL ? (int)colours->count - 1 : 0;
    if (named > MENU_NAMED_COLOURS) named = MENU_NAMED_COLOURS;
    for (int row = 1; row <= named; row++) {
        /* colours.uib packs B, G, R in the low three bytes (spec 11.2) */
        uint32_t packed = colours->entries[row].extra[0];
        out->blue[row] = (uint8_t)(packed & 0xff);
        out->green[row] = (uint8_t)((packed >> 8) & 0xff);
        out->red[row] = (uint8_t)((packed >> 16) & 0xff);
    }
}
