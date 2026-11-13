#include "core/shroud.h"
#include "core/radar.h"
#include "core/building.h"
#include "core/unit.h"
#include "core/world.h"

/* Edge shape by neighbour mask (table 0x4dacd0 of the executable). Mask
   bits: up-left 0x01, up 0x02, up-right 0x04, left 0x08, right 0x10,
   down-left 0x20, down 0x40, down-right 0x80; a set bit is a hidden
   neighbour (off-map counts as hidden). Values: 0 revealed, 1 fully
   hidden, 2..15 the Shroud2 edge columns. */
static const uint8_t EDGE_SHAPE[256] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 13, 0, 0, 0, 13, 0, 0, 0, 0, 0, 0, 12, 12, 0, 0, 0, 13, 0, 0, 12, 3,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 13, 0, 0, 0, 13, 0, 0, 0, 0, 0, 0, 12, 12, 0, 0, 0, 13, 0, 0, 12, 3,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 13, 0, 0, 0, 13, 0, 0, 0, 0, 0, 0, 12, 12, 0, 0, 0, 13, 0, 0, 12, 3,
    0, 0, 0, 0, 0, 0, 0, 0, 11, 11, 11, 5, 11, 11, 11, 5, 0, 0, 0, 0, 0, 0, 12, 12, 11, 11, 11, 5, 11, 11, 15, 2,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 13, 0, 0, 0, 13, 0, 0, 0, 0, 0, 0, 12, 12, 0, 0, 0, 13, 0, 0, 12, 3,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 13, 0, 0, 0, 13, 0, 0, 0, 0, 0, 0, 12, 12, 0, 0, 0, 13, 0, 0, 12, 3,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 13, 0, 0, 0, 13, 10, 10, 10, 10, 10, 10, 6, 6, 10, 10, 10, 14, 10, 10, 6, 4,
    0, 0, 0, 0, 0, 0, 0, 0, 11, 11, 11, 5, 11, 11, 11, 5, 10, 10, 10, 10, 10, 10, 6, 6, 8, 8, 8, 7, 8, 8, 9, 1
};

static bool neighbour_hidden(const Map *map, int x, int y)
{
    if (!map_contains(map, x, y)) {
        return true;
    }
    return !shroud_is_revealed(&map->cells[y * map->width + x]);
}

static uint8_t variant_of(int x, int y)
{
    return (uint8_t)((x & 1) | ((y & 1) << 1));
}

static void recompute_edge(Map *map, MapCell *cell, int x, int y);

/* UpdateShroudEdges 0x4349d0 over the inclusive rectangle, clamped to the map. */
void shroud_recompute_edges(Map *map, int x0, int y0, int x1, int y1, struct Radar *radar)
{
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= map->width) x1 = map->width - 1;
    if (y1 >= map->height) y1 = map->height - 1;
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            MapCell *cell = map_cell(map, x, y);
            if (!shroud_is_revealed(cell)) {
                recompute_edge(map, cell, x, y);
            }
            /* 0x434bd1: every cell of the rectangle whose shape is not 1,
               revealed cells included, has its radar pixel copied */
            if ((cell->shroud & 0xf) != 1 && radar != NULL) {
                radar_copy_visible(radar, x, y);
            }
        }
    }
}

/* The edge shape of one shrouded cell (0x434a79..0x434bc9). */
static void recompute_edge(Map *map, MapCell *cell, int x, int y)
{
    unsigned mask = 0;
    if (neighbour_hidden(map, x - 1, y - 1)) mask |= 0x01;
    if (neighbour_hidden(map, x, y - 1)) mask |= 0x02;
    if (neighbour_hidden(map, x + 1, y - 1)) mask |= 0x04;
    if (neighbour_hidden(map, x - 1, y)) mask |= 0x08;
    if (neighbour_hidden(map, x + 1, y)) mask |= 0x10;
    if (neighbour_hidden(map, x - 1, y + 1)) mask |= 0x20;
    if (neighbour_hidden(map, x, y + 1)) mask |= 0x40;
    if (neighbour_hidden(map, x + 1, y + 1)) mask |= 0x80;
    cell->shroud = (uint8_t)((variant_of(x, y) << 4) | EDGE_SHAPE[mask]);
}

void shroud_reveal_circle(Map *map, const CircleBitmaps *circles, int x, int y, int radius,
                          struct Radar *radar)
{
    if (radius > SHROUD_MAX_RADIUS) {
        radius = SHROUD_MAX_RADIUS;
    }
    if (radius < 0) {
        radius = 0;
    }
    int diameter = 2 * radius + 1;
    const uint8_t *mask = circles->pixels + circles->offset[radius];
    for (int row = 0; row < diameter; row++) {
        int cell_y = y - radius + row;
        for (int column = 0; column < diameter; column++) {
            int cell_x = x - radius + column;
            if (!map_contains(map, cell_x, cell_y)) {
                continue;
            }
            /* RevealCircle 0x436040 only clears the bits; the radar copy is
               UpdateShroudEdges' over the rectangle below */
            map_cell(map, cell_x, cell_y)->shroud &= mask[row * diameter + column];    /* 0 inside the circle */
        }
    }
    shroud_recompute_edges(map, x - radius - 1, y - radius - 1, x + radius + 1, y + radius + 1, radar);
}

void shroud_reveal_all(Map *map, struct Radar *radar)
{
    for (int y = 0; y < map->height; y++) {
        for (int x = 0; x < map->width; x++) {
            map_cell(map, x, y)->shroud = 0;
            if (radar != NULL) {
                radar_copy_visible(radar, x, y);
            }
        }
    }
}

void shroud_reveal_side(World *world, int side_index)
{
    for (int pass = 0; pass < 8; pass++) units_reveal_shroud(world);
    Side *side = &world->sides[side_index];
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Building *building = &side_object(side, i)->as.building;
        building_reveal_shroud(world, building->template_index, building_tile_x(building), building_tile_y(world, building));
    }
}

void shroud_hide_all(Map *map)
{
    for (int i = 0; i < map->width * map->height; i++) {
        map->cells[i].shroud = SHROUD_INITIAL;
    }
}
