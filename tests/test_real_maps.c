/* Terrain classes of every shipped map against the original rule.

   The original (mission start 0x4526b0) copies the whole TILEATR attribute
   word of each cell's tile into the cell flags (0x45272e / 0x452735) and
   then overrides the spice and bloom specials: 1 -> tile 0x319, flags
   0x216000; 2 -> tile 0x2ed, 0x416000; 41..45 -> tile 0x319, 0x217000.
   A cell is infantry-only when walk-on (0x4000) is set and drive-on
   (0x2000) is clear (CanUnitUseSquare 0x4460b2 / 0x4460f8). This test
   computes that model straight from the file bytes and compares it, cell
   by cell, with the port's own loading path (map_file_load,
   map_file_apply_attributes, world_resolve_specials): the tile, the
   infantry-only class and the full flag word.

   Skirmish maps come from DUNE2000_DATA/maps (with the attribute file
   named by _PRAC.MIS); campaign maps from DUNE2000_MISSIONS when set.
   Skipped (exit 77) without DUNE2000_DATA. */
#include "core/world.h"
#include "data/file_bytes.h"
#include "data/game_data.h"
#include "data/map_file.h"
#include "data/mission_file.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

#define ATTRIBUTE_COUNT 800
#define WALK_ON 0x4000u
#define DRIVE_ON 0x2000u

typedef struct Totals {
    int maps;
    int cells;
    int infantry_only;
    int mismatches;
} Totals;

typedef struct MapRun {
    const GameData *data;
    const char *data_directory;
    const char *map_directory;
    const char *fixed_mission;    /* every map uses this .MIS, or NULL: _<stem>.MIS next to the map */
    Totals *totals;
} MapRun;

static uint32_t read_u32(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

static uint16_t read_u16(const uint8_t *bytes)
{
    return (uint16_t)(bytes[0] | bytes[1] << 8);
}

static bool infantry_only(uint32_t flags)
{
    return (flags & (WALK_ON | DRIVE_ON)) == WALK_ON;
}

/* The original rule for one cell (0x4526b0). */
static void original_cell(const uint8_t *attributes, uint16_t tile, uint16_t special, uint16_t *out_tile,
                          uint32_t *out_flags)
{
    *out_tile = tile;
    *out_flags = tile < ATTRIBUTE_COUNT ? read_u32(attributes + tile * 4) : 0;
    if (special == 1) {
        *out_tile = 0x319;
        *out_flags = 0x216000;
    } else if (special == 2) {
        *out_tile = 0x2ed;
        *out_flags = 0x416000;
    } else if (special >= 41 && special <= 45) {
        *out_tile = 0x319;
        *out_flags = 0x217000;
    }
}

/* Compare one map; returns the number of differing cells. */
static int compare_map(const MapRun *run, const char *mission_path, const char *map_path)
{
    static MissionFile mission;
    EXPECT(mission_load(mission_path, &mission));
    char attribute_name[256];
    snprintf(attribute_name, sizeof attribute_name, "%s.BIN", mission.attributes);
    char bin_directory[1024];
    file_path_join(bin_directory, sizeof bin_directory, run->data_directory, "bin");
    char attribute_path[1024];
    EXPECT(file_find_nocase(bin_directory, attribute_name, attribute_path, sizeof attribute_path));

    FileBytes attributes, map_bytes;
    EXPECT(file_bytes_read(attribute_path, &attributes) && attributes.size >= ATTRIBUTE_COUNT * 4);
    EXPECT(file_bytes_read(map_path, &map_bytes) && map_bytes.size >= 4);
    int width = read_u16(map_bytes.bytes), height = read_u16(map_bytes.bytes + 2);
    EXPECT(map_bytes.size >= 4 + (size_t)width * (size_t)height * 4);

    static TileAttributes port_attributes;
    EXPECT(tile_attributes_load(attribute_path, &port_attributes));
    World *world = calloc(1, sizeof *world);
    world_init(world, run->data, 1);
    EXPECT(map_file_load(map_path, &world->map));
    EXPECT(world->map.width == width && world->map.height == height);
    map_file_apply_attributes(&world->map, &port_attributes);
    world_resolve_specials(world);

    int mismatches = 0;
    for (int i = 0; i < width * height; i++) {
        const uint8_t *entry = map_bytes.bytes + 4 + i * 4;
        uint16_t tile;
        uint32_t flags;
        original_cell(attributes.bytes, read_u16(entry), read_u16(entry + 2), &tile, &flags);
        const MapCell *cell = &world->map.cells[i];
        if (cell->tile != tile || cell->flags != flags || infantry_only(cell->flags) != infantry_only(flags)) {
            if (mismatches == 0) {
                fprintf(stderr, "%s: cell %d,%d tile %u/%u flags %08x/%08x (port/original)\n", map_path, i % width,
                        i / width, cell->tile, tile, cell->flags, flags);
            }
            mismatches++;
        }
        run->totals->infantry_only += infantry_only(flags);
    }
    run->totals->maps++;
    run->totals->cells += width * height;
    free(world);
    file_bytes_free(&attributes);
    file_bytes_free(&map_bytes);
    return mismatches;
}

/* Visitor for the map files of one directory. */
static bool visit_map(const char *name, void *context)
{
    MapRun *run = context;
    char map_path[1024];
    file_path_join(map_path, sizeof map_path, run->map_directory, name);
    char mission_path[1024];
    if (run->fixed_mission != NULL) {
        snprintf(mission_path, sizeof mission_path, "%s", run->fixed_mission);
    } else {
        char mission_name[300];
        size_t stem = strlen(name) - 4;
        snprintf(mission_name, sizeof mission_name, "_%.*s.MIS", (int)stem, name);
        if (!file_find_nocase(run->map_directory, mission_name, mission_path, sizeof mission_path)) {
            return true;    /* a map without a mission file is not a campaign map */
        }
    }
    run->totals->mismatches += compare_map(run, mission_path, map_path);
    return true;
}

int main(void)
{
    const char *data_directory = getenv("DUNE2000_DATA");
    if (data_directory == NULL || data_directory[0] == 0) {
        fprintf(stderr, "DUNE2000_DATA not set, skipping\n");
        return 77;
    }
    GameData *data = calloc(1, sizeof *data);
    char error[256];
    if (!game_data_load(data, data_directory, error, sizeof error)) {
        fprintf(stderr, "%s\n", error);
        return 1;
    }
    Totals skirmish = {0}, campaign = {0};
    char maps[1024], practice[1024];
    EXPECT(file_find_nocase(data_directory, "maps", maps, sizeof maps));
    EXPECT(file_find_nocase(maps, "_PRAC.MIS", practice, sizeof practice));
    MapRun run = {data, data_directory, maps, practice, &skirmish};
    EXPECT(file_list_directory(maps, ".map", visit_map, &run));
    EXPECT(skirmish.maps > 0 && skirmish.mismatches == 0);
    printf("skirmish: %d maps, %d cells, %d infantry-only, %d mismatches\n", skirmish.maps, skirmish.cells,
           skirmish.infantry_only, skirmish.mismatches);

    const char *missions = getenv("DUNE2000_MISSIONS");
    if (missions != NULL && missions[0] != 0) {
        MapRun campaign_run = {data, data_directory, missions, NULL, &campaign};
        EXPECT(file_list_directory(missions, ".map", visit_map, &campaign_run));
        EXPECT(campaign.maps > 0 && campaign.mismatches == 0);
        printf("campaign: %d maps, %d cells, %d infantry-only, %d mismatches\n", campaign.maps, campaign.cells,
               campaign.infantry_only, campaign.mismatches);
    } else {
        printf("campaign: DUNE2000_MISSIONS not set, campaign maps not checked\n");
    }
    game_data_free(data);
    free(data);
    return 0;
}
