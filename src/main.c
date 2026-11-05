/* Entry point: command line, data loading, the frame loop and the
   debugging modes (--self-test, --dump). */
#include "core/game_clock.h"
#include "core/map.h"
#include "core/credits.h"
#include "core/shroud.h"
#include "core/world.h"
#include "data/file_bytes.h"
#include "data/game_data.h"
#include "data/map_file.h"
#include "data/mission_file.h"
#include "data/font.h"
#include "data/ui_resource.h"
#include "audio/audio.h"
#include "interface/hud.h"
#include "interface/interface.h"
#include "platform/sdl_platform.h"
#include "render/framebuffer.h"
#include "render/map_view.h"
#include "render/shade.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SCROLL_STEP 20          /* scroll option 0x4e6cf0 */
#define SELF_TEST_TICKS 500
#define INITIAL_REVEAL_RADIUS 7

typedef struct Options {
    const char *data_directory;
    const char *map_name;       /* a name under maps/ or a path to a .MAP file */
    const char *tileset;
    const char *attributes;
    const char *mission_path;   /* optional .MIS file */
    const char *dump_path;
    bool self_test;
} Options;

static void print_usage(void)
{
    fprintf(stderr,
            "usage: dune2000 --data <Data directory> [--map 2PLAY1 | --map path/to/file.MAP]\n"
            "                [--tileset BLOXBASE] [--attributes TILEATR2] [--mission file.mis]\n"
            "                [--self-test] [--dump frame.ppm]\n");
}

static bool parse_options(int argc, char **argv, Options *options)
{
    options->data_directory = NULL;
    options->map_name = "2PLAY1";
    options->tileset = "BLOXBASE";
    options->attributes = "TILEATR2";
    options->mission_path = NULL;
    options->dump_path = NULL;
    options->self_test = false;
    for (int i = 1; i < argc; i++) {
        bool has_value = i + 1 < argc;
        if (strcmp(argv[i], "--data") == 0 && has_value) {
            options->data_directory = argv[++i];
        } else if (strcmp(argv[i], "--map") == 0 && has_value) {
            options->map_name = argv[++i];
        } else if (strcmp(argv[i], "--tileset") == 0 && has_value) {
            options->tileset = argv[++i];
        } else if (strcmp(argv[i], "--attributes") == 0 && has_value) {
            options->attributes = argv[++i];
        } else if (strcmp(argv[i], "--mission") == 0 && has_value) {
            options->mission_path = argv[++i];
        } else if (strcmp(argv[i], "--dump") == 0 && has_value) {
            options->dump_path = argv[++i];
        } else if (strcmp(argv[i], "--self-test") == 0) {
            options->self_test = true;
        } else {
            return false;
        }
    }
    return options->data_directory != NULL;
}

/* Everything a session owns: the tables, the tileset and the simulation. */
typedef struct Session {
    GameData data;
    Resource tileset;
    TileAttributes attributes;
    MissionFile mission;
    bool has_mission;
    World world;
    ShadeTables shade;
    UiResource ui;
    FileBytes background;      /* UIBB.R8, a raw 640 x 400 frame */
    Font font, font_colour;
    HudAssets hud;
    Interface interface;
    Audio audio;
} Session;

static bool load_map(const Options *options, Map *map)
{
    char path[1024];
    if (strchr(options->map_name, '/') != NULL || strchr(options->map_name, '\\') != NULL) {
        snprintf(path, sizeof path, "%s", options->map_name);
    } else {
        char name[256];
        snprintf(name, sizeof name, "maps/%s.MAP", options->map_name);
        file_path_join(path, sizeof path, options->data_directory, name);
    }
    if (!map_file_load(path, map)) {
        fprintf(stderr, "cannot load %s\n", path);
        return false;
    }
    return true;
}

static bool load_session(const Options *options, Session *session)
{
    char error[512];
    if (!game_data_load(&session->data, options->data_directory, error, sizeof error)) {
        fprintf(stderr, "%s\n", error);
        return false;
    }
    char path[1024];
    char name[256];
    snprintf(name, sizeof name, "%s.R8", options->tileset);
    file_path_join(path, sizeof path, options->data_directory, name);
    if (!resource_load_file(path, &session->tileset)) {
        fprintf(stderr, "cannot load %s\n", path);
        return false;
    }
    snprintf(name, sizeof name, "bin/%s.BIN", options->attributes);
    file_path_join(path, sizeof path, options->data_directory, name);
    if (!tile_attributes_load(path, &session->attributes)) {
        fprintf(stderr, "cannot load %s\n", path);
        return false;
    }
    session->has_mission = false;
    if (options->mission_path != NULL) {
        if (!mission_load(options->mission_path, &session->mission)) {
            fprintf(stderr, "cannot load %s\n", options->mission_path);
            return false;
        }
        session->has_mission = true;
    }
    shade_tables_build(&session->shade, &session->data.palette);
    file_path_join(path, sizeof path, options->data_directory, "UI_ENG.R8");
    if (!ui_resource_load(path, &session->ui)) {
        fprintf(stderr, "cannot load %s\n", path);
        return false;
    }
    file_path_join(path, sizeof path, options->data_directory, "UIBB.R8");
    if (!file_bytes_read(path, &session->background) || session->background.size < (size_t)SCREEN_WIDTH * SCREEN_HEIGHT) {
        fprintf(stderr, "cannot load %s\n", path);
        return false;
    }
    char fpl[1024];
    file_path_join(path, sizeof path, options->data_directory, "FONT.FNT");
    if (!font_load(path, NULL, &session->font)) {
        fprintf(stderr, "cannot load %s\n", path);
        return false;
    }
    file_path_join(path, sizeof path, options->data_directory, "FONTCOL.FNT");
    file_path_join(fpl, sizeof fpl, options->data_directory, "FONTCOL.FPL");
    if (!font_load(path, fpl, &session->font_colour)) {
        fprintf(stderr, "cannot load %s\n", path);
        return false;
    }
    session->hud.ui = &session->ui;
    session->hud.background = session->background.bytes;
    session->hud.font = &session->font;
    session->hud.font_colour = &session->font_colour;
    session->hud.shade = &session->shade;
    memcpy(session->hud.font_map, session->data.font_map, 256);
    for (int shade = 0; shade < 16; shade++) {
        /* the white row (15) of FONTCOL.FPL, 8-bit channels to 6-bit */
        int entry = 15 * 16 + shade;
        session->hud.font_colour_remap[shade] = palette_nearest_in_range(&session->data.palette,
            session->font_colour.palette_red[entry] >> 2, session->font_colour.palette_green[entry] >> 2,
            session->font_colour.palette_blue[entry] >> 2, 0, 240);
    }
    world_init(&session->world, &session->data, 1);
    if (!load_map(options, &session->world.map)) {
        return false;
    }
    map_file_apply_attributes(&session->world.map, &session->attributes);
    world_start(&session->world, session->has_mission ? &session->mission : NULL, 0, GAME_SKIRMISH, 1);
    world_place_buildings(&session->world);
    world_place_units(&session->world);
    /* computer control: the mission's opponent records, or every other side that owns something */
    for (int side = 1; side < SIDE_COUNT; side++) {
        World *world = &session->world;
        bool owns = world->sides[side].lists[OBJECT_UNIT].count > 0 || world->sides[side].lists[OBJECT_BUILDING].count > 0;
        if ((session->has_mission && world->opponents[side].active) || (!session->has_mission && owns)) {
            world_activate_opponent(world, side);
        }
    }
    interface_init(&session->interface, &session->world, 0);
    audio_init(&session->audio, &session->data, options->data_directory, session->world.sides[0].house);
    return true;
}

static void free_session(Session *session)
{
    resource_free(&session->tileset);
    ui_resource_free(&session->ui);
    file_bytes_free(&session->background);
    font_free(&session->font);
    font_free(&session->font_colour);
    audio_free(&session->audio);
    game_data_free(&session->data);
}

static void draw_frame(Framebuffer *buffer, const Session *session, bool with_cursor)
{
    const MapView *view = &session->interface.view;
    framebuffer_clear(buffer, 0);
    map_view_draw_tiles(buffer, view, &session->world.map, &session->tileset, true);
    map_view_draw_buildings(buffer, view, &session->world, &session->data.sprites, &session->data.sprite_index);
    map_view_draw_units(buffer, view, &session->world, &session->data.sprites, &session->data.sprite_index);
    hud_draw_selection(buffer, &session->interface, &session->world, &session->data);
    hud_draw_overlays(buffer, &session->interface, &session->world, &session->data);
    map_view_draw_shroud(buffer, view, &session->world.map, &session->data.sprites, &session->data.sprite_index,
                         &session->shade);
    hud_draw_sidebar(buffer, &session->interface, &session->world, &session->data, &session->hud);
    if (with_cursor) hud_draw_cursor(buffer, &session->interface, &session->data);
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

static int run_dump(Session *session, const char *path)
{
    Framebuffer *frame = calloc(1, sizeof *frame);
    draw_frame(frame, session, false);
    bool written = write_ppm(path, frame, &session->data.palette);
    free(frame);
    return written ? 0 : 1;
}

static int run_self_test(Session *session)
{
    World *world = &session->world;
    for (int i = 0; i < SELF_TEST_TICKS; i++) {
        world_tick(world);
    }
    int objects = 0;
    for (int s = 0; s < SIDE_COUNT; s++) {
        objects += SIDE_POOL_SIZE - world->sides[s].free_count;
    }
    int specials = 0;
    for (int i = 0; i < SPECIAL_COUNT; i++) {
        specials += world->specials.entries[i].active ? 1 : 0;
    }
    int units = 0, buildings = 0;
    for (int s = 0; s < SIDE_COUNT; s++) {
        units += world->sides[s].lists[OBJECT_UNIT].count;
        buildings += world->sides[s].lists[OBJECT_BUILDING].count;
    }
    printf("units: %d alive, buildings: %d, side 0 credits %d (power %d %%)\n", units, buildings,
           credits_total(&world->sides[0]), world->sides[0].power_ratio);
    printf("world: %d x %d, %d pre-placed objects, %d flags, %d specials, %d live objects after %d ticks\n",
           world->map.width, world->map.height, world->preplaced_count, world->flag_count, specials,
           objects, SELF_TEST_TICKS);
    printf("tables: %d units, %d buildings, %d bullets, %d explosions, %zu sprites, %zu texts\n",
           session->data.templates.unit_count, session->data.templates.building_count,
           session->data.templates.bullet_count, session->data.templates.explosion_count,
           session->data.sprites.count, session->data.text.count);
    return 0;
}

static int run_game(Session *session)
{
    Platform *platform = platform_create("Dune 2000", 2);
    if (platform == NULL) {
        return 1;
    }
    Framebuffer *buffer = calloc(1, sizeof *buffer);
    bool sound = platform_audio_open(platform);
    int16_t *mix = calloc(AUDIO_RATE * 2, sizeof *mix);
    audio_play_music(&session->audio, "arakatak");
    GameClock clock;
    game_clock_init(&clock);
    InputState input = {0};
    unsigned second_start = platform_ticks_ms();
    int frames_this_second = 0;

    while (!input.quit && !session->interface.quit_requested) {
        platform_poll(platform, &input);
        interface_update(&session->interface, &session->world, &input, &session->ui);
        if (game_clock_should_tick(&clock)) {
            world_tick(&session->world);
            clock.game_ticks = session->world.ticks;
        }
        draw_frame(buffer, session, true);
        platform_present(platform, buffer, &session->data.palette);
        for (int i = 0; i < session->interface.new_message_count; i++) {
            audio_announce(&session->audio, session->interface.new_messages[i]);
        }
        if (session->interface.response_count > 0) {
            audio_unit_response(&session->audio, &session->world, session->interface.selection.units,
                                session->interface.selection.unit_count, session->interface.response_confirm);
        }
        audio_update(&session->audio, &session->world, session->interface.view.scroll_x, session->interface.view.scroll_y);
        if (sound) {
            int wanted = AUDIO_RATE / 10 - platform_audio_queued_frames(platform);
            if (wanted > 0) {
                audio_mix(&session->audio, mix, wanted);
                platform_audio_push(platform, mix, wanted);
            }
        }

        frames_this_second++;
        unsigned now = platform_ticks_ms();
        if (now - second_start >= 1000) {
            game_clock_second_elapsed(&clock, frames_this_second);
            frames_this_second = 0;
            second_start = now;
        }
    }
    free(mix);
    free(buffer);
    platform_destroy(platform);
    return 0;
}

int main(int argc, char **argv)
{
    Options options;
    if (!parse_options(argc, argv, &options)) {
        print_usage();
        return 2;
    }
    Session *session = calloc(1, sizeof *session);
    if (session == NULL || !load_session(&options, session)) {
        return 1;
    }
    World *world = &session->world;
    printf("map %s: %d x %d, tileset %s with %zu entries\n", options.map_name, world->map.width,
           world->map.height, options.tileset, session->tileset.count);
    /* Until units exist, open the shroud around the first pre-placed object
       or the map centre so the view shows something (spec 6.10). */
    int centre_x = world->preplaced_count > 0 ? world->preplaced[0].x : world->map.width / 2;
    int centre_y = world->preplaced_count > 0 ? world->preplaced[0].y : world->map.height / 2;
    shroud_reveal_circle(&world->map, &session->data.circles, centre_x, centre_y, INITIAL_REVEAL_RADIUS, &world->radar);
    shroud_reveal_circle(&world->map, &session->data.circles, 4, 4, 3, &world->radar);

    int result;
    if (options.dump_path != NULL) {
        result = run_dump(session, options.dump_path);
    } else if (options.self_test) {
        result = run_self_test(session);
    } else {
        result = run_game(session);
    }
    free_session(session);
    free(session);
    return result;
}
