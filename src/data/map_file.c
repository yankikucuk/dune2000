#include "data/map_file.h"
#include "data/file_bytes.h"

#include <string.h>

static uint16_t read_u16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t read_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

bool map_file_parse(const uint8_t *bytes, size_t size, Map *out)
{
    if (size < 4) {
        return false;
    }
    int width = read_u16(bytes);
    int height = read_u16(bytes + 2);
    if (width <= 0 || height <= 0 || width > MAP_MAX_SIZE || height > MAP_MAX_SIZE) {
        return false;
    }
    size_t expected = 4 + (size_t)width * (size_t)height * 4;
    if (size != expected) {
        return false;
    }
    memset(out, 0, sizeof *out);
    out->width = width;
    out->height = height;
    const uint8_t *cursor = bytes + 4;
    for (int i = 0; i < width * height; i++) {
        out->cells[i].tile = read_u16(cursor);
        out->cells[i].special = read_u16(cursor + 2);
        out->cells[i].shroud = 0x11;
        cursor += 4;
    }
    return true;
}

bool map_file_load(const char *path, Map *out)
{
    FileBytes file;
    if (!file_bytes_read(path, &file)) {
        return false;
    }
    bool ok = map_file_parse(file.bytes, file.size, out);
    file_bytes_free(&file);
    return ok;
}

bool tile_attributes_parse(const uint8_t *bytes, size_t size, TileAttributes *out)
{
    if (size != 6400) {
        return false;
    }
    for (int i = 0; i < 800; i++) {
        out->flags[i] = read_u32(bytes + i * 4);
        out->text_id[i] = (int32_t)read_u32(bytes + 3200 + i * 4);
    }
    return true;
}

bool tile_attributes_load(const char *path, TileAttributes *out)
{
    FileBytes file;
    if (!file_bytes_read(path, &file)) {
        return false;
    }
    bool ok = tile_attributes_parse(file.bytes, file.size, out);
    file_bytes_free(&file);
    return ok;
}

void map_file_apply_attributes(Map *map, const TileAttributes *attributes)
{
    /* The attribute word already uses the cell flag bit positions for
       build-on 0x8000, walk-on 0x4000, drive-on 0x2000, sand 0x10000,
       concrete 0x800 and the speed type in bits 29..31 (spec 3.2). */
    const uint32_t terrain_mask = CELL_BUILD_ON | CELL_WALK_ON | CELL_DRIVE_ON | CELL_SAND |
                                  CELL_CONCRETE | (7u << CELL_SPEED_TYPE_SHIFT);
    for (int i = 0; i < map->width * map->height; i++) {
        MapCell *cell = &map->cells[i];
        uint32_t attribute = cell->tile < 800 ? attributes->flags[cell->tile] : 0;
        cell->flags = (cell->flags & ~terrain_mask) | (attribute & terrain_mask);
        cell->shroud = 0x11;
    }
}
