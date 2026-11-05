/* Everything loaded from the Data directory at mission start (spec 3.1). */
#ifndef DUNE2000_DATA_GAME_DATA_H
#define DUNE2000_DATA_GAME_DATA_H

#include "data/game_tables.h"
#include "data/mission_file.h"
#include "data/palette.h"
#include "data/resource.h"
#include "data/sprites.h"
#include "data/templates.h"
#include "data/uib.h"

#include <stdbool.h>

typedef struct GameData {
    char directory[1024];
    Palette palette;
    Templates templates;
    ArmourTable armour;
    SpeedTable speed;
    GameVars vars;
    TileData tile_data;
    SmokeEmitters smoke[100];
    StartingUnit starting_units[10][10];
    uint16_t house_colours[8][16];
    uint8_t font_map[256];
    CircleBitmaps circles;
    Resource sprites;          /* DATA.R8 */
    SpriteIndex sprite_index;
    Resource cursors;          /* MOUSE.R8 */
    UibTable text;
    UibTable samples;
    UibTable menus;
    UibTable colours;
    CampaignRecord campaign[30];
} GameData;

/* Load every table of the Data directory. On failure the message names the
   file that could not be read (error buffer of error_size bytes). */
bool game_data_load(GameData *data, const char *directory, char *error, size_t error_size);
void game_data_free(GameData *data);

/* Build "<directory>/<relative>" into out. */
void game_data_path(const GameData *data, const char *relative, char *out, size_t out_size);

#endif
