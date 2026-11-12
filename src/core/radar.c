#include "core/radar.h"
#include "core/shroud.h"

void radar_setup(Radar *radar, const Map *map, const Palette *palette, const uint8_t side_colour[SIDE_COUNT])
{
    radar->width = map->width;
    radar->height = map->height;
    radar->colours.spice = palette_nearest_index(palette, 25, 25, 25);
    radar->colours.sand = palette_nearest_index(palette, 7, 7, 7);
    radar->colours.drive_on = palette_nearest_index(palette, 15, 12, 12);
    radar->colours.rock = palette_nearest_index(palette, 17, 17, 17);
    for (int side = 0; side < SIDE_COUNT; side++) {
        radar->colours.side[side] = (uint8_t)(128 + side_colour[side] * 16 + 8);
    }
    for (int i = 0; i < MAP_MAX_SIZE * MAP_MAX_SIZE; i++) {
        radar->full[i] = 0;
        radar->visible[i] = 0;
    }
}

uint8_t radar_cell_colour(const Radar *radar, const MapCell *cell)
{
    if (cell->flags & CELL_BUILDING) {
        return radar->colours.side[cell->flags & CELL_OCCUPANT_SIDE_MASK];
    }
    if (cell->flags & CELL_SPICE_MASK) {
        return radar->colours.spice;
    }
    if (cell->flags & CELL_SAND) {
        return radar->colours.sand;
    }
    if (cell->flags & CELL_DRIVE_ON) {
        return radar->colours.drive_on;
    }
    return radar->colours.rock;
}

void radar_set_pixel_colour(Radar *radar, const Map *map, int x, int y, uint8_t colour)
{
    const MapCell *cell = &map->cells[y * map->width + x];
    radar->full[y * radar->width + x] = colour;
    if (shroud_is_revealed(cell)) {
        radar->visible[y * radar->width + x] = colour;
    }
}

void radar_set_pixel(Radar *radar, const Map *map, int x, int y)
{
    radar_set_pixel_colour(radar, map, x, y, radar_cell_colour(radar, &map->cells[y * map->width + x]));
}

void radar_rebuild(Radar *radar, const Map *map)
{
    for (int y = 0; y < map->height; y++) {
        for (int x = 0; x < map->width; x++) {
            radar_set_pixel(radar, map, x, y);
        }
    }
}

void radar_copy_visible(Radar *radar, int x, int y)
{
    radar->visible[y * radar->width + x] = radar->full[y * radar->width + x];
}
