/* In-game tooltips (ToolTips 0x4333a0, drawn by 0x40b3d0; spec 11.5).

   Every frame without an open menu the tooltip is recomputed from the
   mouse position:

   - Over the map view, once the pointer has rested on the same map pixel
     for 18 frames: "Unrevealed Terrain" over fully shrouded cells, the
     name of an own or allied unit or building, "Enemy Unit" / "Neutral
     Unit" / "Enemy Structure" / "Neutral Structure" for the others, or the
     terrain name of the tile (TILEATR text ids, e.g. "Spice") in grey.
   - Over a sidebar icon, at once: the name and the price ("$1000") of the
     building or unit; on the starport page the starport price, on the
     upgrade page the next level's price while an upgrade is possible.
   - Over the Repair, Sell, Guard and Retreat buttons (and MapToggle outside
     the campaign), after the same 18-frame rest: the button's name.
   - Over the power bar, after the rest: "Power 120%".

   The box is black with a frame in the text colour (yellow 230/230/30,
   grey 150/150/150 for terrain), the price in a second box joined below
   the name; both are pushed left of the sidebar column or button they
   describe and kept inside the view. */
#ifndef DUNE2000_INTERFACE_TOOLTIP_H
#define DUNE2000_INTERFACE_TOOLTIP_H

#include "core/world.h"
#include "data/map_file.h"
#include "data/ui_resource.h"
#include "data/uib.h"
#include "interface/hud.h"
#include "interface/interface.h"

#include <stdbool.h>

/* Frames the pointer rests before a map or button tooltip appears (0x5100d4 >= 0x12). */
#define TOOLTIP_REST_FRAMES 18

/* A rectangle with exclusive right / bottom edges. */
typedef struct TooltipBox {
    int left, top, right, bottom;
} TooltipBox;

typedef struct Tooltip {
    bool visible;               /* 0x5100d0 */
    bool terrain;               /* grey text (0x510138) instead of yellow (0x51006c) */
    char text[96];              /* 0x510070 */
    char price[16];             /* 0x510108, "" when there is no price line */
    TooltipBox name_box;        /* 0x5100e8 */
    TooltipBox price_box;       /* 0x510114, used when price[0] != 0 */
    int rest_frames;            /* 0x5100d4: frames the pointer rested */
    int last_map_x, last_map_y; /* 0x5100c8 / 0x5100cc: pointer + scroll of the previous frame */
    bool was_visible;           /* 0x51012c: a tooltip was up the previous frame */
} Tooltip;

/* What the tooltip reads besides the world. */
typedef struct TooltipSources {
    const UiResource *ui;                /* button and power bar rectangles */
    const TileAttributes *attributes;    /* terrain text ids of the tileset */
    const UibTable *text;                /* text.uib */
    const Font *font;                    /* FONT.FNT (font 0): sizes the boxes */
    const uint8_t *font_map;             /* FONT.BIN */
} TooltipSources;

void tooltip_init(Tooltip *tooltip);

/* Recompute the tooltip for this frame (0x4333a0). */
void tooltip_update(Tooltip *tooltip, const Interface *interface, const World *world, const TooltipSources *sources);

/* A menu is open: no tooltip this frame (0x4312ba). */
void tooltip_hide(Tooltip *tooltip);

/* Draw the tooltip (0x40b3d0), after the sidebar and before the cursor. */
void tooltip_draw(Framebuffer *buffer, const Tooltip *tooltip, const HudAssets *assets);

#endif
