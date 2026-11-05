/* .MAP files (spec 3.2) and TILEATR*.BIN attributes. */
#ifndef DUNE2000_DATA_MAP_FILE_H
#define DUNE2000_DATA_MAP_FILE_H

#include "core/map.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Parse a .MAP image (u16 width, u16 height, then width*height cells of u16 tile + u16 special).
   Cell flags are left at zero; apply map_file_apply_attributes afterwards. */
bool map_file_parse(const uint8_t *bytes, size_t size, Map *out);

bool map_file_load(const char *path, Map *out);

typedef struct TileAttributes {
    uint32_t flags[800];   /* attribute word per tile (spec 3.2) */
    int32_t text_id[800];
} TileAttributes;

/* Parse a 6,400-byte TILEATR*.BIN file. */
bool tile_attributes_parse(const uint8_t *bytes, size_t size, TileAttributes *out);

bool tile_attributes_load(const char *path, TileAttributes *out);

/* Copy the terrain bits of each cell's tile attribute into the cell flags:
   build-on, walk-on, drive-on, sand, concrete and the speed type (spec 3.2 / 10.1);
   initialises the shroud to 0x11 (fully hidden). */
void map_file_apply_attributes(Map *map, const TileAttributes *attributes);

#endif
