/* Synthetic .MAP and TILEATR images (spec 3.2). */
#include "data/map_file.h"
#include "test_support.h"

#include <string.h>

int main(void)
{
    uint8_t bytes[4 + 3 * 2 * 4];
    bytes[0] = 3; bytes[1] = 0; bytes[2] = 2; bytes[3] = 0;
    for (int i = 0; i < 6; i++) {
        bytes[4 + i * 4] = (uint8_t)(i * 10); bytes[5 + i * 4] = 0;     /* tile */
        bytes[6 + i * 4] = (uint8_t)i; bytes[7 + i * 4] = 0;            /* special */
    }
    Map *map = calloc(1, sizeof *map);
    EXPECT(map_file_parse(bytes, sizeof bytes, map));
    EXPECT(map->width == 3 && map->height == 2);
    EXPECT(map_cell(map, 2, 1)->tile == 50 && map_cell(map, 2, 1)->special == 5);
    EXPECT(!map_file_parse(bytes, sizeof bytes - 1, map));

    uint8_t attributes[6400];
    memset(attributes, 0, sizeof attributes);
    /* tile 50: walk-on, drive-on, sand, speed type 3 */
    uint32_t word = 0x4000u | 0x2000u | 0x10000u | (3u << 29);
    attributes[200] = (uint8_t)word; attributes[201] = (uint8_t)(word >> 8);
    attributes[202] = (uint8_t)(word >> 16); attributes[203] = (uint8_t)(word >> 24);
    TileAttributes *table = calloc(1, sizeof *table);
    EXPECT(tile_attributes_parse(attributes, sizeof attributes, table));
    map_file_apply_attributes(map, table);
    const MapCell *cell = map_cell(map, 2, 1);
    EXPECT(cell->flags & CELL_WALK_ON);
    EXPECT(cell->flags & CELL_DRIVE_ON);
    EXPECT(cell->flags & CELL_SAND);
    EXPECT((cell->flags >> CELL_SPEED_TYPE_SHIFT) == 3);
    EXPECT(cell->shroud == 0x11);
    free(table);
    free(map);
    return 0;
}
