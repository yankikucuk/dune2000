/* Map cells (spec 10.1): tile index, flags and shroud per cell. */
#ifndef DUNE2000_CORE_MAP_H
#define DUNE2000_CORE_MAP_H

#include <stdbool.h>
#include <stdint.h>

#define MAP_MAX_SIZE 128
#define TILE_PIXELS 32   /* pixels per cell */

/* Cell flag bits (spec 10.1). Terrain bits come from TILEATR*.BIN, the rest is runtime state. */
enum CellFlag {
    CELL_OCCUPANT_SIDE_MASK = 0x7,
    CELL_VEHICLE_OR_BUILDING = 1u << 3,
    CELL_BUILDING = 1u << 4,
    CELL_INFANTRY_SLOTS = 0x3e0,          /* five slots, bit 5 + slot */
    CELL_WALL_ORIGIN = 1u << 10,
    CELL_CONCRETE = 1u << 11,
    CELL_SPECIAL = 1u << 12,              /* crate or spice bloom entry */
    CELL_DRIVE_ON = 1u << 13,
    CELL_WALK_ON = 1u << 14,
    CELL_BUILD_ON = 1u << 15,
    CELL_SAND = 1u << 16,
    CELL_CONCRETE_SIDE_SHIFT = 17,
    CELL_SPICE_SHIFT = 20,
    CELL_SPICE_MASK = 0x700000,
    CELL_AIRCRAFT = 1u << 23,             /* an aircraft is over the cell (0x4875d0 / 0x487590) */
    CELL_SANDWORM = 1u << 24,
    CELL_INFANTRY_SIDE_SHIFT = 25,
    CELL_BUILDING_DRIVE_ON = 1u << 28,
    CELL_SPEED_TYPE_SHIFT = 29
};

typedef struct MapCell {
    uint16_t tile;      /* tileset entry */
    uint16_t special;   /* second word of the .MAP file, consumed at mission start (spec 3.2) */
    uint32_t flags;
    uint8_t shroud;     /* low nibble: 0 revealed, 1 hidden, 2..15 edge shape; high nibble variant */
    uint8_t concrete_damage;
} MapCell;

typedef struct Map {
    int width;
    int height;
    MapCell cells[MAP_MAX_SIZE * MAP_MAX_SIZE];
} Map;

static inline MapCell *map_cell(Map *map, int x, int y)
{
    return &map->cells[y * map->width + x];
}

static inline bool map_contains(const Map *map, int x, int y)
{
    return x >= 0 && y >= 0 && x < map->width && y < map->height;
}

static inline unsigned map_spice_level(const MapCell *cell)
{
    return (cell->flags & CELL_SPICE_MASK) >> CELL_SPICE_SHIFT;
}

#endif
