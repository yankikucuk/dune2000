/* Radar images (spec 6.10): one 8-bit pixel per cell, a full image that is
   always written and a visible image that only receives revealed cells. */
#ifndef DUNE2000_CORE_RADAR_H
#define DUNE2000_CORE_RADAR_H

#include "core/map.h"
#include "core/side.h"
#include "data/palette.h"

#include <stdint.h>

/* 8-bit colour indexes chosen by 0x432aa0 (the 8-bit branch picks the
   nearest palette entry to fixed 6-bit RGB values). */
typedef struct RadarColours {
    uint8_t spice;      /* 0x5102e8, nearest to (25, 25, 25) */
    uint8_t sand;       /* 0x5102f4, nearest to (7, 7, 7) */
    uint8_t drive_on;   /* 0x50ff6c, nearest to (15, 12, 12) */
    uint8_t rock;       /* 0x5102f8, nearest to (17, 17, 17) */
    uint8_t side[SIDE_COUNT];   /* 128 + colour * 16 + 8 (0x44b090) */
} RadarColours;

typedef struct Radar {
    int width, height;
    RadarColours colours;
    uint8_t full[MAP_MAX_SIZE * MAP_MAX_SIZE];
    uint8_t visible[MAP_MAX_SIZE * MAP_MAX_SIZE];
} Radar;

/* SetupRadarMap + 0x44b090: size the images and pick the colours. */
void radar_setup(Radar *radar, const Map *map, const Palette *palette, const uint8_t side_colour[SIDE_COUNT]);

/* The colour of one cell: building owner, spice, sand, drive-on or rock. */
uint8_t radar_cell_colour(const Radar *radar, const MapCell *cell);

/* RebuildRadar (0x44b220): repaint every cell. */
void radar_rebuild(Radar *radar, const Map *map);

/* SetPixelOnRadar8 (0x44b0f0): repaint one cell; the visible image only
   when the cell is revealed. */
void radar_set_pixel(Radar *radar, const Map *map, int x, int y);

/* SetPixelOnRadar8 with a given colour (0x44b0f0's colour argument). */
void radar_set_pixel_colour(Radar *radar, const Map *map, int x, int y, uint8_t colour);

/* Copy a cell of the full image to the visible image (a cell became visible). */
void radar_copy_visible(Radar *radar, int x, int y);

#endif
