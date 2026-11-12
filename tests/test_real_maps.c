/* Terrain classes of every shipped map against the original rule.

   The original (mission start 0x4526b0) copies the whole TILEATR attribute
   word of each cell's tile into the cell flags (0x45272e / 0x452735) and
   then overrides the spice and bloom specials: 1 -> tile 0x319, flags
   0x216000; 2 -> tile 0x2ed, 0x416000; 41..45 -> tile 0x319, 0x217000.
   A cell is infantry-only when walk-on (0x4000) is set and drive-on
   (0x2000) is clear (CanUnitUseSquare 0x4460b2 / 0x4460f8). This test
   computes that model straight from the file bytes and compares it, cell
   by cell, with the port's own loading path (map_file_load,
   map_file_apply_attributes, world_resolve_specials): the fitted tile, the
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
    int spice_cells;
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

/* Thin spice tile by neighbour mask, the 256 words at 0x4dadd0. */
static const uint16_t ORIGINAL_THIN_TILE[256] = {
    794, 794, 765, 765, 794, 794, 765, 765, 767, 767, 753, 763, 767, 767, 753, 763, 766, 766, 752, 752, 766, 766, 762, 762,
    792, 792, 757, 798, 792, 792, 799, 771, 794, 794, 765, 765, 794, 794, 765, 765, 767, 767, 753, 763, 767, 767, 753, 763,
    766, 766, 752, 762, 766, 766, 762, 762, 792, 792, 757, 798, 792, 792, 799, 771, 764, 764, 791, 791, 764, 764, 791, 791,
    751, 751, 755, 777, 751, 751, 755, 777, 750, 750, 754, 754, 750, 750, 776, 776, 756, 756, 790, 780, 756, 756, 781, 788,
    764, 764, 791, 791, 764, 764, 791, 791, 761, 761, 797, 769, 761, 761, 797, 769, 750, 750, 754, 754, 750, 750, 776, 776,
    778, 778, 782, 784, 778, 778, 789, 775, 794, 794, 765, 765, 794, 794, 765, 765, 767, 767, 753, 763, 767, 767, 753, 763,
    766, 766, 752, 752, 766, 766, 762, 762, 792, 792, 757, 798, 792, 792, 799, 771, 794, 794, 765, 765, 794, 794, 765, 765,
    767, 767, 753, 763, 767, 767, 753, 763, 766, 766, 752, 752, 766, 766, 762, 762, 792, 792, 757, 798, 792, 792, 799, 771,
    764, 764, 791, 791, 764, 764, 791, 791, 751, 751, 755, 777, 751, 751, 755, 777, 760, 760, 796, 796, 760, 760, 770, 770,
    779, 779, 783, 786, 779, 779, 787, 774, 764, 764, 791, 791, 764, 764, 791, 791, 761, 761, 797, 769, 761, 761, 797, 769,
    760, 760, 796, 796, 760, 760, 770, 770, 768, 768, 785, 773, 768, 768, 772, 793
};

/* Thick spice tiles, the four words at 0x4dacc8. */
static const uint16_t ORIGINAL_THICK_TILE[4] = {300, 301, 320, 321};

static bool original_has_spice(const uint32_t *flags, int width, int x, int y)
{
    return (flags[y * width + x] & 0x700000u) != 0;
}

/* The original's spice fitting (0x4368e0) over the whole map, written out
   branch by branch as the code reads: level 3 and up takes a thick tile by
   the 8 x 8 pattern, levels 1 and 2 a thin tile by the mask of spice
   neighbours, where a neighbour off the map counts as spice (the left
   column 0x29, the right 0x94, the bottom row 0xe0, the top 0x07). */
static void original_fit_spice(uint16_t *tiles, const uint32_t *flags, int width, int height, const uint8_t *pattern)
{
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            uint32_t level = flags[y * width + x] & 0x700000u;
            if (level > 0x200000u) {
                tiles[y * width + x] = ORIGINAL_THICK_TILE[pattern[(y & 7) * 8 + (x & 7)]];
                continue;
            }
            if (level == 0) continue;
            unsigned mask = 0;
            if (x > 0) {
                if (original_has_spice(flags, width, x - 1, y)) mask = 0x08;
                if (y < height - 1 && original_has_spice(flags, width, x - 1, y + 1)) mask |= 0x20;
                if (y > 0 && original_has_spice(flags, width, x - 1, y - 1)) mask |= 0x01;
            } else {
                mask = 0x29;
            }
            if (x < width - 1) {
                if (original_has_spice(flags, width, x + 1, y)) mask |= 0x10;
                if (y > 0 && original_has_spice(flags, width, x + 1, y - 1)) mask |= 0x04;
                if (y < height - 1 && original_has_spice(flags, width, x + 1, y + 1)) mask |= 0x80;
            } else {
                mask |= 0x94;
            }
            if (y < height - 1) {
                if (original_has_spice(flags, width, x, y + 1)) mask |= 0x40;
            } else {
                mask |= 0xe0;
            }
            if (y > 0) {
                if (original_has_spice(flags, width, x, y - 1)) mask |= 0x02;
            } else {
                mask |= 0x07;
            }
            tiles[y * width + x] = ORIGINAL_THIN_TILE[mask];
        }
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

    static uint16_t tiles[MAP_MAX_SIZE * MAP_MAX_SIZE];
    static uint32_t flags[MAP_MAX_SIZE * MAP_MAX_SIZE];
    for (int i = 0; i < width * height; i++) {
        const uint8_t *entry = map_bytes.bytes + 4 + i * 4;
        original_cell(attributes.bytes, read_u16(entry), read_u16(entry + 2), &tiles[i], &flags[i]);
    }
    original_fit_spice(tiles, flags, width, height, world->spice_pattern);
    int mismatches = 0;
    for (int i = 0; i < width * height; i++) {
        const MapCell *cell = &world->map.cells[i];
        if (cell->tile != tiles[i] || cell->flags != flags[i] || infantry_only(cell->flags) != infantry_only(flags[i])) {
            if (mismatches == 0) {
                fprintf(stderr, "%s: cell %d,%d tile %u/%u flags %08x/%08x (port/original)\n", map_path, i % width,
                        i / width, cell->tile, tiles[i], cell->flags, flags[i]);
            }
            mismatches++;
        }
        if (flags[i] & 0x700000u) run->totals->spice_cells++;
        run->totals->infantry_only += infantry_only(flags[i]);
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
    printf("skirmish: %d maps, %d cells, %d infantry-only, %d spice, %d mismatches\n", skirmish.maps,
           skirmish.cells, skirmish.infantry_only, skirmish.spice_cells, skirmish.mismatches);
    EXPECT(skirmish.maps > 0 && skirmish.mismatches == 0);

    const char *missions = getenv("DUNE2000_MISSIONS");
    if (missions != NULL && missions[0] != 0) {
        MapRun campaign_run = {data, data_directory, missions, NULL, &campaign};
        EXPECT(file_list_directory(missions, ".map", visit_map, &campaign_run));
        printf("campaign: %d maps, %d cells, %d infantry-only, %d spice, %d mismatches\n", campaign.maps,
               campaign.cells, campaign.infantry_only, campaign.spice_cells, campaign.mismatches);
        EXPECT(campaign.maps > 0 && campaign.mismatches == 0);
    } else {
        printf("campaign: DUNE2000_MISSIONS not set, campaign maps not checked\n");
    }
    game_data_free(data);
    free(data);
    return 0;
}
