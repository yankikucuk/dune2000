/* dune2000: entry point of the first vertical slice.
   Loads the palette, a tileset and a map from the data directory and shows
   the map view with keyboard scrolling. */
#include "core/game_clock.h"
#include "core/map.h"
#include "data/file_bytes.h"
#include "data/game_data.h"
#include "data/map_file.h"
#include "data/palette.h"
#include "data/resource.h"
#include "platform/sdl_platform.h"
#include "render/framebuffer.h"
#include "render/map_view.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Options {
    const char *data_directory;
    const char *map_name;     /* file stem inside Data/maps */
    const char *tileset;      /* BLOX* stem */
    const char *attributes;   /* TILEATR* stem */
    bool self_test;
    const char *dump_path;   /* write one rendered frame as a binary PPM and exit */
} Options;

static void print_usage(void)
{
    fprintf(stderr,
            "usage: dune2000 --data <Data directory> [--map 2PLAY1] [--tileset BLOXBASE]\n"
            "                [--attributes TILEATR2] [--self-test] [--dump frame.ppm]\n");
}

static bool parse_options(int argc, char **argv, Options *options)
{
    options->data_directory = NULL;
    options->map_name = "2PLAY1";
    options->tileset = "BLOXBASE";
    options->attributes = "TILEATR2";
    options->self_test = false;
    options->dump_path = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--data") == 0 && i + 1 < argc) {
            options->data_directory = argv[++i];
        } else if (strcmp(argv[i], "--map") == 0 && i + 1 < argc) {
            options->map_name = argv[++i];
        } else if (strcmp(argv[i], "--tileset") == 0 && i + 1 < argc) {
            options->tileset = argv[++i];
        } else if (strcmp(argv[i], "--attributes") == 0 && i + 1 < argc) {
            options->attributes = argv[++i];
        } else if (strcmp(argv[i], "--dump") == 0 && i + 1 < argc) {
            options->dump_path = argv[++i];
        } else if (strcmp(argv[i], "--self-test") == 0) {
            options->self_test = true;
        } else {
            return false;
        }
    }
    return options->data_directory != NULL;
}

typedef struct LoadedWorld {
    Palette palette;
    Resource tileset;
    TileAttributes attributes;
    Map map;
} LoadedWorld;

static bool load_world(const Options *options, LoadedWorld *world)
{
    char path[1024];
    char name[256];

    file_path_join(path, sizeof path, options->data_directory, "bin/PALETTE.BIN");
    if (!palette_load_file(path, &world->palette)) {
        fprintf(stderr, "cannot load %s\n", path);
        return false;
    }
    snprintf(name, sizeof name, "%s.R8", options->tileset);
    file_path_join(path, sizeof path, options->data_directory, name);
    if (!resource_load_file(path, &world->tileset)) {
        fprintf(stderr, "cannot load %s\n", path);
        return false;
    }
    snprintf(name, sizeof name, "bin/%s.BIN", options->attributes);
    file_path_join(path, sizeof path, options->data_directory, name);
    if (!tile_attributes_load(path, &world->attributes)) {
        fprintf(stderr, "cannot load %s\n", path);
        return false;
    }
    snprintf(name, sizeof name, "maps/%s.MAP", options->map_name);
    file_path_join(path, sizeof path, options->data_directory, name);
    if (!map_file_load(path, &world->map)) {
        fprintf(stderr, "cannot load %s\n", path);
        return false;
    }
    map_file_apply_attributes(&world->map, &world->attributes);
    return true;
}

/* Write the frame buffer through the palette as a binary PPM (debugging aid). */
static bool write_ppm(const char *path, const Framebuffer *buffer, const Palette *palette)
{
    FILE *stream = fopen(path, "wb");
    if (stream == NULL) {
        return false;
    }
    fprintf(stream, "P6\n%d %d\n255\n", SCREEN_WIDTH, SCREEN_HEIGHT);
    for (int i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT; i++) {
        uint8_t index = buffer->pixels[i];
        uint8_t rgb[3] = {palette->red[index], palette->green[index], palette->blue[index]};
        fwrite(rgb, 1, 3, stream);
    }
    fclose(stream);
    return true;
}

int main(int argc, char **argv)
{
    Options options;
    if (!parse_options(argc, argv, &options)) {
        print_usage();
        return 2;
    }
    LoadedWorld *world = calloc(1, sizeof *world);
    if (world == NULL || !load_world(&options, world)) {
        return 1;
    }
    printf("map %s: %d x %d, tileset %s with %zu entries\n", options.map_name, world->map.width,
           world->map.height, options.tileset, world->tileset.count);
    if (options.dump_path != NULL) {
        Framebuffer *frame = calloc(1, sizeof *frame);
        MapView dump_view = {0, 0};
        framebuffer_clear(frame, 0);
        map_view_draw_tiles(frame, &dump_view, &world->map, &world->tileset, false);
        bool written = write_ppm(options.dump_path, frame, &world->palette);
        free(frame);
        resource_free(&world->tileset);
        free(world);
        return written ? 0 : 1;
    }
    if (options.self_test) {
        /* Load every fixed table the way a mission start does (spec 3.1). */
        GameData *data = calloc(1, sizeof *data);
        char error[512];
        bool loaded = game_data_load(data, options.data_directory, error, sizeof error);
        if (loaded) {
            printf("tables: %d units, %d buildings, %d bullets, %d explosions, %zu sprites, %zu texts\n",
                   data->templates.unit_count, data->templates.building_count,
                   data->templates.bullet_count, data->templates.explosion_count,
                   data->sprites.count, data->text.count);
            game_data_free(data);
        } else {
            fprintf(stderr, "%s\n", error);
        }
        free(data);
        resource_free(&world->tileset);
        free(world);
        return loaded ? 0 : 1;
    }

    Platform *platform = platform_create("Dune 2000", 2);
    if (platform == NULL) {
        return 1;
    }
    Framebuffer *buffer = calloc(1, sizeof *buffer);
    MapView view = {0, 0};
    GameClock clock;
    game_clock_init(&clock);
    InputState input = {0};
    unsigned second_start = platform_ticks_ms();
    int frames_this_second = 0;

    while (!input.quit && !input.key_escape) {
        platform_poll(platform, &input);
        /* Scroll by the original step of 20 pixels (scroll option 0x4e6cf0) per frame. */
        if (input.key_left) view.scroll_x -= 20;
        if (input.key_right) view.scroll_x += 20;
        if (input.key_up) view.scroll_y -= 20;
        if (input.key_down) view.scroll_y += 20;
        map_view_clamp(&view, &world->map);

        if (game_clock_should_tick(&clock)) {
            clock.game_ticks++;
        }
        framebuffer_clear(buffer, 0);
        map_view_draw_tiles(buffer, &view, &world->map, &world->tileset, false);
        platform_present(platform, buffer, &world->palette);

        frames_this_second++;
        unsigned now = platform_ticks_ms();
        if (now - second_start >= 1000) {
            game_clock_second_elapsed(&clock, frames_this_second);
            frames_this_second = 0;
            second_start = now;
        }
    }

    free(buffer);
    platform_destroy(platform);
    resource_free(&world->tileset);
    free(world);
    return 0;
}
