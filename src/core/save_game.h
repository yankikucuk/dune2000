/* Saved games of this port (ADR 0002): the World and the view written as
   one image with a version header; original .SAV files are not read. */
#ifndef DUNE2000_CORE_SAVE_GAME_H
#define DUNE2000_CORE_SAVE_GAME_H

#include "core/world.h"

#include <stdbool.h>

#define SAVE_GAME_VERSION 2     /* 2: 16-bit route budget and wait of units */

typedef struct SaveHeader {
    char magic[8];              /* "D2KSAVE\0" */
    uint32_t version;
    uint32_t world_size;        /* sizeof(World) of the writer */
    int32_t scroll_x, scroll_y;
    char description[64];
    char mission_stem[16];
    uint8_t house;
    uint8_t mission_number;
} SaveHeader;

bool save_game_write(const char *path, const World *world, const SaveHeader *header);

/* Read only the header (the saved-game lists of the menus); false for a
   save of another version or World layout, which could not be loaded. */
bool save_game_read_header(const char *path, SaveHeader *header);

/* Read a save; the data pointer of the world is restored by the caller. */
bool save_game_read(const char *path, World *world, SaveHeader *header);

#endif
