/* The game view of the frame (spec 4.8): the tile pass 0x40b5b0, the view
   hub 0x410480 and the drag rectangle 0x40b4e0, drawn in the original's
   order, with the selection marks drawn record by record inside
   BlitVehicles (0x410600). */
#ifndef DUNE2000_INTERFACE_GAME_VIEW_H
#define DUNE2000_INTERFACE_GAME_VIEW_H

#include "data/game_data.h"
#include "interface/hud.h"
#include "interface/interface.h"
#include "render/framebuffer.h"
#include "render/shade.h"

/** Draws the map view of one frame: tiles with craters; the placement
    marks (mode 1); infantry under vehicles, foundations, sand specks, map
    specials and the sorted display list with each selected record's box;
    explosions and aircraft; bullets; move markers; the shroud; the
    mission banner; then the drag rectangle. Like the original it runs the
    draw-time counters of the records it draws: the target flash of every
    listed building and ground unit goes down by one, a selected
    building's twice (0x41171f, 0x411d41, 0x411d4f). `tiles` is the
    tileset of the frame's depth. */
void game_view_draw(Framebuffer *buffer, Interface *interface, World *world, const GameData *data,
                    const ShadeTables *shade, const Resource *tiles, const HudAssets *assets);

/** The selection box of a listed record (0x4115fe .. 0x411a19) with the
    local side's extra marks; exposed for the tests. The record position
    is the screen position of the display list. */
void game_view_draw_selection(Framebuffer *buffer, const World *world, const GameData *data, const Palette *palette,
                              const ShadeTables *shade, const DisplayRecordInfo *record);

#endif
