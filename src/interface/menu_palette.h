/* The colour table of the menu pages. The original shows the menus in
   16-bit colour whatever depth the game uses (the menu loop sets the
   display to 16 bits, 0x42a460..0x42a485), so the pictures draw their own
   5:5:5 colours. Widget colours are colours.uib rows; the port keeps them
   as palette indexes: index 0 black, index r the colour of row r, so the
   frame buffer's 16-bit lookup turns them into the exact colour. */
#ifndef DUNE2000_INTERFACE_MENU_PALETTE_H
#define DUNE2000_INTERFACE_MENU_PALETTE_H

#include "data/palette.h"
#include "data/uib.h"

/* Named colours occupy 1 .. MENU_NAMED_COLOURS (colours.uib row r at index r). */
#define MENU_NAMED_COLOURS 255

/* Build `out` from the named colours of colours.uib; other entries are black. */
void menu_palette_build(Palette *out, const UibTable *colours);

/* The palette index of colours.uib row `row` (1 .. MENU_NAMED_COLOURS), -1 outside that range. */
int menu_palette_named_index(int row);

#endif
