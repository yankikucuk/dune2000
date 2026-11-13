#include "core/radar.h"

#include <string.h>

/* ColourToPixel16 (0x4174f0) on the port's 5:5:5 frame: the top five bits
   of each 8-bit channel. */
static uint16_t pixel16(int red, int green, int blue)
{
    return (uint16_t)(((red >> 3) << 10) | ((green >> 3) << 5) | (blue >> 3));
}

/* An interface colour of BuildInterfaceColours (0x432aa0): the 8-bit
   index matched with NearestColour (0x419d90, flags 0, 0, 1: entries
   2..255) against the 6-bit levels, the 16-bit pixel from the 8-bit ones. */
static RadarColour interface_colour(const Palette *patched, int red6, int green6, int blue6, int red8, int green8, int blue8)
{
    RadarColour colour = {palette_nearest_in_range(patched, red6, green6, blue6, 2, 256), pixel16(red8, green8, blue8)};
    return colour;
}

void radar_setup(Radar *radar, const Map *map, const Palette *palette, const uint16_t house_ramps[8][16],
                 const uint8_t side_colour[SIDE_COUNT])
{
    /* 0x44b040: two images of map size; the port's planes are cleared */
    radar->width = map->width;
    radar->height = map->height;
    memset(radar->full, 0, sizeof radar->full);
    memset(radar->visible, 0, sizeof radar->visible);
    memset(radar->full16, 0, sizeof radar->full16);
    memset(radar->visible16, 0, sizeof radar->visible16);
    /* 0x432cea ..: the 8-bit matches search gPalette_794170, which
       DoPaletteStuff (0x453920 -> SetupSideColours 0x44ace0) has already
       given the eight house ramps in entries 128..255. The indexes are used
       only in an 8-bit game, and there the ramps arrive as GetColourTables
       left them: an 8-bit surface has no red mask 0x7c00, so the pixel
       format is 0xfbce (0x4a0bbb) and the ramps went through the 5-6-5
       conversion (0x44ae76), which loses each colour's lowest green bit */
    uint16_t ramps_8bit[8][16];
    for (int colour = 0; colour < 8; colour++) {
        for (int i = 0; i < 16; i++) ramps_8bit[colour][i] = (uint16_t)(house_ramps[colour][i] & ~0x20u);
    }
    Palette patched;
    palette_apply_house_colours(&patched, palette, (const uint16_t (*)[16])ramps_8bit);
    radar->colours.spice = interface_colour(&patched, 0x19, 0x19, 0x19, 100, 100, 100);
    radar->colours.sand = interface_colour(&patched, 7, 7, 7, 30, 30, 30);
    radar->colours.drive_on = interface_colour(&patched, 0xf, 0xc, 0xc, 60, 50, 50);
    radar->colours.rock = interface_colour(&patched, 0x11, 0x11, 0x11, 70, 70, 70);
    /* 0x44b090: 16-bit the first word past the eighth of the colour's
       ramp (0x77f798 + colour * 32), 8-bit colour * 16 - 0x78 (mod 256),
       the same ramp entry in the palette */
    for (int side = 0; side < SIDE_COUNT; side++) {
        uint8_t colour = side_colour[side];
        radar->colours.side[side].index = (uint8_t)(colour * 16 - 0x78);
        radar->colours.side[side].pixel = house_ramps[colour & 7][8];
    }
}

RadarColour radar_cell_colour(const Radar *radar, const MapCell *cell)
{
    if (cell->flags & CELL_BUILDING) return radar->colours.side[cell->flags & CELL_OCCUPANT_SIDE_MASK];
    if (cell->flags & CELL_SPICE_MASK) return radar->colours.spice;    /* 0x44b28c */
    if (cell->flags & CELL_SAND) return radar->colours.sand;           /* 0x44b29b */
    if (cell->flags & CELL_DRIVE_ON) return radar->colours.drive_on;   /* 0x44b2aa */
    return radar->colours.rock;
}

void radar_set_pixel_colour(Radar *radar, const Map *map, int x, int y, RadarColour colour)
{
    /* 0x44b0f0 / 0x44b190: the low bytes of the cell; one outside the image
       is the fatal 'Invalid coord' (the port writes nothing) */
    x &= 0xff;
    y &= 0xff;
    if (x >= radar->width || y >= radar->height) return;
    int offset = y * map->width + x;
    radar->full[offset] = colour.index;
    if (map->cells[offset].shroud == 0) radar->visible[offset] = colour.index;    /* shroud byte +0x8 */
    radar->full16[offset] = colour.pixel;
    if (radar->visible16[offset] != 0) radar->visible16[offset] = colour.pixel;  /* not g_510068, black */
}

void radar_set_pixel(Radar *radar, const Map *map, int x, int y)
{
    if (x < 0 || y < 0 || x >= map->width || y >= map->height) return;
    radar_set_pixel_colour(radar, map, x, y, radar_cell_colour(radar, &map->cells[y * map->width + x]));
}

void radar_rebuild(Radar *radar, const Map *map)
{
    radar_clear_visible(radar);    /* ClearTImage(g_6d06e0, 0, 0) */
    for (int y = 0; y < map->height; y++) {
        for (int x = 0; x < map->width; x++) {
            RadarColour colour = radar_cell_colour(radar, &map->cells[y * map->width + x]);
            radar->full[y * radar->width + x] = colour.index;
            radar->full16[y * radar->width + x] = colour.pixel;
        }
    }
}

void radar_copy_visible(Radar *radar, int x, int y)
{
    int offset = y * radar->width + x;
    radar->visible[offset] = radar->full[offset];
    radar->visible16[offset] = radar->full16[offset];
}

void radar_clear_visible(Radar *radar)
{
    memset(radar->visible, 0, sizeof radar->visible);
    memset(radar->visible16, 0, sizeof radar->visible16);
}

void radar_reload(Radar *radar, const Map *map, const Palette *palette, const uint16_t house_ramps[8][16],
                  const uint8_t side_colour[SIDE_COUNT])
{
    radar_setup(radar, map, palette, house_ramps, side_colour);
    radar_rebuild(radar, map);
    for (int y = 0; y < map->height; y++) {
        for (int x = 0; x < map->width; x++) {
            if (map->cells[y * map->width + x].shroud == 0) radar_copy_visible(radar, x, y);    /* 0x429f54 */
        }
    }
}
