/* Radar images (engine-spec-v2 09-interface-ingame/radar.md): one pixel per
   map cell, a full image that every change writes (g_77a994) and a shown
   image that receives a pixel only where the player sees it (g_6d06e0).
   The original keeps them at the game's depth; the port keeps both depths
   side by side, each with the rules of its own mode, so a frame of either
   depth shows what that mode would show. */
#ifndef DUNE2000_CORE_RADAR_H
#define DUNE2000_CORE_RADAR_H

#include "core/map.h"
#include "core/side.h"
#include "data/palette.h"

#include <stdint.h>

/* One radar colour in both depths: the 8-bit palette index and the 16-bit
   (5:5:5) pixel. */
typedef struct RadarColour {
    uint8_t index;
    uint16_t pixel;
} RadarColour;

/* The cell colours of BuildInterfaceColours (0x432aa0) and the side colours
   of SetupRadarSideColours (0x44b090). 8-bit: the nearest of palette
   entries 2..255 of the patched game palette (gPalette_794170) to the
   6-bit levels; 16-bit: ColourToPixel16 (0x4174f0) of the 8-bit levels. */
typedef struct RadarColours {
    RadarColour spice;      /* 0x5102e8 (25, 25, 25) / 0x510400 (100, 100, 100) */
    RadarColour sand;       /* 0x5102f4 (7, 7, 7) / 0x50ff60 (30, 30, 30) */
    RadarColour drive_on;   /* 0x50ff6c (15, 12, 12) / 0x50f130 (60, 50, 50) */
    RadarColour rock;       /* 0x5102f8 (17, 17, 17) / 0x50f0a0 (70, 70, 70) */
    RadarColour side[SIDE_COUNT];   /* 0x77fb30: colour * 16 - 0x78; 0x78e058: house ramp word 8 of the colour */
} RadarColours;

typedef struct Radar {
    int width, height;
    RadarColours colours;
    uint8_t full[MAP_MAX_SIZE * MAP_MAX_SIZE];        /* 8-bit mode */
    uint8_t visible[MAP_MAX_SIZE * MAP_MAX_SIZE];
    uint16_t full16[MAP_MAX_SIZE * MAP_MAX_SIZE];     /* 16-bit mode */
    uint16_t visible16[MAP_MAX_SIZE * MAP_MAX_SIZE];
} Radar;

/* SetupRadarMap (0x44b040), the radar colours of BuildInterfaceColours
   (0x432aa0) and SetupRadarSideColours (0x44b090): size the images to the
   map and pick the colours. `palette` is the game palette before the house
   ramps `house_ramps` (COLOURS.BIN) are written into entries 128..255;
   `side_colour` is each side's colour index (gSideColour_510140). */
void radar_setup(Radar *radar, const Map *map, const Palette *palette, const uint16_t house_ramps[8][16],
                 const uint8_t side_colour[SIDE_COUNT]);

/* The colour RepaintRadarMap gives a cell: occupant side, spice, sand,
   drive-on ground or other ground, in that order. */
RadarColour radar_cell_colour(const Radar *radar, const MapCell *cell);

/* RepaintRadarMap (0x44b220): the shown images go black and the full
   images are painted from the cell flags. */
void radar_rebuild(Radar *radar, const Map *map);

/* SetPixelOnRadar8 (0x44b0f0) and SetPixelOnRadar16 (0x44b190) with the
   cell's own colour. */
void radar_set_pixel(Radar *radar, const Map *map, int x, int y);

/* SetPixelOnRadar8 / SetPixelOnRadar16 with a given colour: the full image
   always; the shown image in 8-bit mode when the cell's shroud byte is 0,
   in 16-bit mode when the shown pixel is not black (g_510068). */
void radar_set_pixel_colour(Radar *radar, const Map *map, int x, int y, RadarColour colour);

/* Copy a cell of the full images to the shown images (UpdateShroudEdges
   0x434bd1, ClearShroudAll's redraw 0x486f75). */
void radar_copy_visible(Radar *radar, int x, int y);

/* ClearTImage of the shown images (the hide crate, 0x487016). */
void radar_clear_visible(Radar *radar);

/* The radar of a loaded game (LoadGame 0x429ebc .. 0x429ffe): set up,
   repainted, then every cell whose shroud byte is 0 copied to the shown
   images. */
void radar_reload(Radar *radar, const Map *map, const Palette *palette, const uint16_t house_ramps[8][16],
                  const uint8_t side_colour[SIDE_COUNT]);

#endif
