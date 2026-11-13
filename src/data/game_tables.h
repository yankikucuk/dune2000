/* The small fixed tables of Data\bin (spec 2.2 .. 2.7): ARMOUR.BIN, SPEED.BIN,
   VARS.BIN, TILEDATA.BIN, BUILEXP.BIN, TECHPOS.BIN, COLOURS.BIN, FONT.BIN, CIRCLES.BIN. */
#ifndef DUNE2000_DATA_GAME_TABLES_H
#define DUNE2000_DATA_GAME_TABLES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* ARMOUR.BIN (2,702 bytes, spec 2.2). */
typedef struct ArmourTable {
    uint8_t percent[30][12];    /* damage percent of warhead against armour class */
    int32_t radius[30];
    uint8_t infantry_death[30];
    char warhead_name[30][50];
    char class_name[12][50];
    int warhead_count;
    int class_count;
} ArmourTable;

bool armour_parse(const uint8_t *bytes, size_t size, ArmourTable *out);

/* SPEED.BIN (384 bytes, ReadSpeed 0x4545b0): factor[speed row][movement
   class] (float[8][4], 0x80 bytes), then the eight 0x20-byte class names
   of gSpeedClassNames_4ddef0 (0x100 bytes; four are empty). */
typedef struct SpeedTable {
    float factor[8][4];
    char class_name[8][32];
} SpeedTable;

bool speed_parse(const uint8_t *bytes, size_t size, SpeedTable *out);

/* VARS.BIN (80 bytes, spec 2.7). */
typedef struct GameVars {
    int32_t harvest_unload_delay, harvest_blob_value, harvest_load_spice_delay;
    int32_t starport_update_delay, starport_stock_increase_delay, starport_stock_increase_prob;
    int32_t starport_cost_variation_percent, starport_frigate_delay;
    int32_t refinery_explosion_offset_x, refinery_explosion_offset_y;
    int32_t harvester_drive_distance, repair_drive_distance;
    int32_t building_repair_value, unit_repair_value, single_player_delay;
    uint8_t number_of_fremen, sandworm_appetite, sandworm_initial_sleep, sandworm_fed_sleep;
    uint8_t sandworm_shot_sleep, number_of_crates, crates_per_player, devastator_explode_delay;
    int32_t ignore_distance, crate_cash;
    uint8_t show_warnings, death_hand_accuracy;
} GameVars;

bool vars_parse(const uint8_t *bytes, size_t size, GameVars *out);

/* TILEDATA.BIN (4,000 bytes, spec 2.4): what a tile index places. */
typedef struct TileData {
    uint32_t entry[1000];   /* 0xffffffff none; bit 31 building type; else (value << 16) | unit type */
} TileData;

bool tile_data_parse(const uint8_t *bytes, size_t size, TileData *out);
static inline bool tile_data_is_building(uint32_t e) { return e != 0xffffffffu && (e & 0x80000000u) != 0; }
static inline bool tile_data_is_unit(uint32_t e) { return e != 0xffffffffu && (e & 0x80000000u) == 0; }

/* BUILEXP.BIN (3,300 bytes, spec 2.5): smoke emitters per building template. */
typedef struct SmokeEmitters {
    uint8_t count;
    int8_t x[8], y[8];
    uint8_t explosion[8];
    uint8_t period[8];
} SmokeEmitters;

bool smoke_parse(const uint8_t *bytes, size_t size, SmokeEmitters out[100]);

/* TECHPOS.BIN (500 bytes, spec 2.6): starting units per tech level. */
typedef struct StartingUnit {
    uint8_t template_by_house[3];   /* Atreides, Harkonnen, Ordos; 0xff empty */
    int8_t dx, dy;
} StartingUnit;

bool techpos_parse(const uint8_t *bytes, size_t size, StartingUnit out[10][10]);

/* COLOURS.BIN (256 bytes): 8 house colour rows x 16 shades, RGB555. */
bool colours_parse(const uint8_t *bytes, size_t size, uint16_t out[8][16]);

/* FONT.BIN (256 bytes): character to glyph remap. */
bool font_map_parse(const uint8_t *bytes, size_t size, uint8_t out[256]);

/* CIRCLES.BIN (680 bytes): eight selection circle bitmaps of (2r+1)^2 bytes. */
typedef struct CircleBitmaps {
    uint8_t pixels[680];
    int offset[8];      /* start of circle r in pixels */
} CircleBitmaps;

bool circles_parse(const uint8_t *bytes, size_t size, CircleBitmaps *out);

#endif
