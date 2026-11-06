/* The in-game screen (spec 4.8, 11.5): sidebar, icons, power bar, credits,
   radar, selection marks, placement cursor, drag box and the mouse cursor. */
#ifndef DUNE2000_INTERFACE_HUD_H
#define DUNE2000_INTERFACE_HUD_H

#include "data/font.h"
#include "data/game_data.h"
#include "data/ui_resource.h"
#include "interface/interface.h"
#include "render/framebuffer.h"
#include "render/shade.h"

#include <stdint.h>

typedef struct HudAssets {
    const UiResource *ui;
    const uint8_t *background;       /* UIBB.R8: a 640 x 400 frame */
    const uint16_t *background16;    /* UIBB.R16: the same in 5:5:5 (16-bit mode), or NULL */
    const Font *font;                /* FONT.FNT, monochrome */
    const Font *font_colour;         /* FONTCOL.FNT with its palette */
    uint8_t font_map[256];           /* FONT.BIN */
    uint8_t font_colour_remap[16];   /* shade -> palette index for the white row of FONTCOL.FPL */
    const ShadeTables *shade;
    const Palette *palette;          /* the palette the frame is shown with */
    const char *player_name;         /* gNetPlayerName, shown on the score panel */
    uint8_t grey_remap[256];         /* BlitClipTImageColoured (0x41a810): palette index -> its grey */
} HudAssets;

/* Fill grey_remap: g = (R + G + B) / 3 + 3 per entry, matched back to the palette. */
void hud_build_grey_remap(HudAssets *assets, const Palette *palette);

/* Draw a string with the monochrome font (BlitFontChar 0x41a0a0). */
void hud_draw_text(Framebuffer *buffer, const HudAssets *assets, int x, int y, const char *text, uint8_t colour);

/* Draw a string with the shaded colour font. */
void hud_draw_text_colour(Framebuffer *buffer, const HudAssets *assets, int x, int y, const char *text);

/* Draw the selection marks and health lines of selected objects (over the map). */
void hud_draw_selection(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data);

/* Draw the placement footprint and the drag rectangle (over the map). */
void hud_draw_overlays(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data);

/* Draw the sidebar, top bar, radar and cursor (after the map). */
void hud_draw_sidebar(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                      const HudAssets *assets);

/* The mouse cursor; `remap` (or NULL) maps its game-palette colours to the shown palette. */
void hud_draw_cursor(Framebuffer *buffer, const Interface *interface, const GameData *data, const uint8_t *remap);

#endif
