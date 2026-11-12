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
