#include "core/save_game.h"

#include <stdio.h>
#include <string.h>

#define MAGIC "D2KSAVE"

/* A header this build can load: the magic, the current SAVE_GAME_VERSION
   and the World size of this build. Saves of older versions (a smaller
   header, another layout) are refused, so the menus do not offer them. */
static bool header_is_current(const SaveHeader *header)
{
    return memcmp(header->magic, MAGIC, 8) == 0 && header->version == SAVE_GAME_VERSION
           && header->world_size == sizeof(World);
}

bool save_game_write(const char *path, const World *world, const SaveHeader *header_in)
{
    FILE *stream = fopen(path, "wb");
    if (stream == NULL) return false;
    SaveHeader header = *header_in;
    memcpy(header.magic, MAGIC, 8);
    header.version = SAVE_GAME_VERSION;
    header.world_size = (uint32_t)sizeof(World);
    bool ok = fwrite(&header, sizeof header, 1, stream) == 1 && fwrite(world, sizeof *world, 1, stream) == 1;
    fclose(stream);
    return ok;
}

bool save_game_read(const char *path, World *world, SaveHeader *header)
{
    FILE *stream = fopen(path, "rb");
    if (stream == NULL) return false;
    bool ok = fread(header, sizeof *header, 1, stream) == 1 && header_is_current(header);
    const GameData *data = world->data;
    if (ok) ok = fread(world, sizeof *world, 1, stream) == 1;
    world->data = data;    /* pointers are not part of the image */
    fclose(stream);
    if (ok && data != NULL) {
        /* LoadGame 0x429ebc .. 0x429ffe: the radar images are set up and
           repainted, and only the cells with shroud byte 0 shown */
        uint8_t side_colour[SIDE_COUNT];
        for (int side = 0; side < SIDE_COUNT; side++) side_colour[side] = world->sides[side].colour;
        radar_reload(&world->radar, &world->map, &data->palette, (const uint16_t (*)[16])data->house_colours, side_colour);
    }
    return ok;
}

bool save_game_read_header(const char *path, SaveHeader *header)
{
    FILE *stream = fopen(path, "rb");
    if (stream == NULL) return false;
    /* a save written by a build with a different World layout cannot be
       read back, so it is not offered either */
    bool ok = fread(header, sizeof *header, 1, stream) == 1 && header_is_current(header);
    fclose(stream);
    return ok;
}
