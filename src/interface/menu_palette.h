/* The colour table of the menu pages. The original shows the menus in
   16-bit colour whatever depth the game uses (the menu loop sets the
   display to 16 bits, 0x42a460..0x42a485), so the pictures draw their own
   5:5:5 colours. The port's 8-bit fallback pictures of the menus are
   matched against this table: index 0 black, index r the colour of
   colours.uib row r. Widget colours do not go through it: the shapes and
   strings draw a row's exact colour (menu_pen, menu.h). */
#ifndef DUNE2000_INTERFACE_MENU_PALETTE_H
#define DUNE2000_INTERFACE_MENU_PALETTE_H

#include "data/palette.h"
#include "data/uib.h"

/* Named colours occupy 1 .. MENU_NAMED_COLOURS (colours.uib row r at index r). */
#define MENU_NAMED_COLOURS 255

/* Build `out` from the named colours of colours.uib; other entries are black. */
void menu_palette_build(Palette *out, const UibTable *colours);

#endif
