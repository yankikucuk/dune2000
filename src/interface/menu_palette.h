/* The palette the menu pages are shown with. The retail menus run in 16-bit
   colour; the port keeps one 8-bit frame buffer, so while no game is shown
   it builds a palette for the pages on screen: index 0 black (transparent in
   pictures), indexes 1..N the named colours of colours.uib at fixed places
   (so widget colours never move), and the rest a median-cut reduction of
   the pictures' own colours (ADR 0004). */
#ifndef DUNE2000_INTERFACE_MENU_PALETTE_H
#define DUNE2000_INTERFACE_MENU_PALETTE_H

#include "data/palette.h"
#include "data/ui_image.h"
#include "data/uib.h"

/* Named colours occupy 1 .. MENU_NAMED_COLOURS (colours.uib row r at index r). */
#define MENU_NAMED_COLOURS 63

/* Build `out` from the named colours and the opaque pixels of `images`. */
void menu_palette_build(Palette *out, const UibTable *colours, UiImage *const *images, int image_count);

/* The palette index of colours.uib row `row` (1 .. MENU_NAMED_COLOURS), -1 outside that range. */
int menu_palette_named_index(int row);

#endif
