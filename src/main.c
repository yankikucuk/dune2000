/* Entry point: command line, data loading, the mission flow, the frame
   loop and the debugging modes (--self-test, --dump). */
#include "audio/audio.h"
#include "core/building.h"
#include "core/credits.h"
#include "core/game_clock.h"
#include "core/map.h"
#include "core/production.h"
#include "core/save_game.h"
#include "core/skirmish.h"
#include "core/text.h"
#include "core/shroud.h"
#include "core/unit.h"
#include "core/world.h"
#include "data/file_bytes.h"
#include "data/font.h"
#include "data/game_data.h"
#include "data/map_file.h"
#include "data/mission_file.h"
#include "data/ui_resource.h"
#include "data/vqa.h"
#include "difftest/dump_format.h"
#include "difftest/scenario.h"
#include "difftest/scripted_input.h"
#include "difftest/state_dump.h"
#include "interface/config.h"
#include "interface/game_view.h"
#include "interface/globe.h"
#include "interface/hud.h"
#include "interface/tooltip.h"
#include "interface/interface.h"
#include "interface/interface_save.h"
#include "interface/menu.h"
#include "interface/score.h"
#include "platform/sdl_platform.h"
#include "render/framebuffer.h"
#include "render/map_view.h"
#include "render/shade.h"

#include <ctype.h>
#include <errno.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>    /* _mkdir */
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SELF_TEST_TICKS 500
/* Frames per second of the frame loop: interface animations count frames,
   so the rate is fixed whatever the display refreshes at. */
#define FRAME_MILLISECONDS (1000 / 60)
#define LAST_MISSION 9

#define DUMP_CLICKS 16   /* --dump-click may be given this many times */

/* What a --dump-click does (development aid): `X,Y` (or `X,Y,left`) a
   left click (button down one frame, up the next), `X,Y,right` the same
   with the right button, `X,Y,hold` the left button going down and
   staying down through the ticks after it, never released, so the
   held-down pictures and the held-button radar moves show in the dump.
   A fourth field `X,Y,KIND,T` plays T ticks after this click instead of
   --dump-click-ticks (a building to finish before the next click). */
typedef enum DumpClickKind { DUMP_CLICK_LEFT = 0, DUMP_CLICK_RIGHT, DUMP_CLICK_HOLD } DumpClickKind;

typedef struct Options {
    const char *data_directory;
    const char *map_name;             /* a name under maps/ or a path to a .MAP file */
    const char *tileset;
    const char *attributes;
    bool tileset_given, attributes_given;
    const char *mission_path;         /* a .MIS file for a single mission */
    const char *missions_directory;   /* the CD's MISSIONS directory for --campaign */
    const char *music_directory;      /* the CD's MUSIC directory (the .aud tracks) */
    const char *movies_directory;     /* the CD's MOVIES directory (the .vqa films) */
    char campaign_house;              /* 'A', 'H', 'O' or 0 */
    int mission_number;               /* 1..9 */
    const char *dump_path;
    const char *dump_page;            /* with --dump: draw this menu page instead of the map */
    int dump_mouse_x, dump_mouse_y;   /* with --dump: the pointer rests here (tooltips), -1 none */
    bool dump_select;                 /* with --dump: select the player's units and first building */
    int dump_click_x[DUMP_CLICKS], dump_click_y[DUMP_CLICKS];   /* with --dump (development aid): clicks after the ticks */
    DumpClickKind dump_click_kind[DUMP_CLICKS];                 /* left click, right click or left button held */
    int dump_click_after[DUMP_CLICKS];                          /* ticks after the click, -1 for --dump-click-ticks */
    int dump_clicks;                  /* how many --dump-click were given */
    int dump_click_ticks;             /* with --dump-click: ticks played on after each click, each with a drawn frame */
    int dump_ticks;                   /* with --dump: model ticks to run first */
    bool dump_battle;                 /* with --dump: centre the view on the busiest explosion area */
    char dump_side;                   /* with --dump-page: gSideId as 'A', 'H' or 'O' (the globe's house), 0 keeps it */
    int dump_mission;                 /* with --dump-page: gMissionNumber, 0 keeps it */
    int dump_ms;                      /* with --dump-page: milliseconds of menu frames before the picture */
    int depth;                        /* --depth 8 | 16: the starting colour depth (gGameBitsPerPixel), 16 by default */
    bool self_test;
    const char *skirmish_test;        /* --self-test-skirmish: "defaults" or the computer opponents 0..5 */
    const char *ingame_menu_test;     /* --self-test-ingame-menu: "skirmish" or "campaign" */
    bool holds_test;                  /* --self-test-holds: the busy-wait holds of decision 25 */
    bool menu_mode;                   /* no map, mission or campaign given: start at the main menu */
    const char *difftest_path;        /* --difftest: a scenario of the differential test rig */
    const char *difftest_out;         /* --difftest-out: directory for the state dumps */
    Scenario *difftest;               /* the scenario read from difftest_path */
} Options;

static void print_usage(void)
{
    fprintf(stderr,
            "usage: dune2000 --data <Data directory> [--map 2PLAY1 | --map path/to/file.MAP]\n"
            "                [--tileset BLOXBASE] [--attributes TILEATR2] [--mission file.mis]\n"
            "                [--missions <MISSIONS directory> --campaign A|H|O [--mission-number 1]]\n"
            "                [--self-test] [--dump frame.ppm [--dump-page MAINMENU] [--dump-mouse X,Y] [--dump-select] [--dump-ticks N] [--dump-battle]\n"
            "                [--dump-click X,Y[,left|right|hold[,T]] ... [--dump-click-ticks N]]   (development: click there, play N more ticks, up to 16 times)\n"
            "                [--dump-campaign A|H|O,N] [--dump-ms 2000]] [--depth 8|16]\n"
            "                (--dump-page with a map or mission: that page above the game, e.g. INGAME)\n"
            "                [--self-test-skirmish defaults|0..5]   (start a skirmish from its page, headless)\n"
            "                [--self-test-ingame-menu skirmish|campaign]   (walk the in-game menu pages, headless)\n"
            "                [--self-test-holds]   (the outcome speech, score and globe holds, headless)\n"
            "                [--difftest scenario.txt --difftest-out <directory>]   (differential test rig, headless)\n"
            "       dune2000 --data <Data directory> [--missions <MISSIONS directory>] [--music <MUSIC>] [--movies <MOVIES>]   (the menus)\n");
}

/* --difftest: read the scenario and turn it into the options a campaign
   mission or a skirmish map would be started with. The rest of the
   scenario (seed, skirmish options, orders, dumps) is applied in
   load_session, start_mission and run_difftest. */
static bool apply_difftest_scenario(Options *options)
{
    static Scenario scenario;
    char error[512];
    if (!scenario_load(options->difftest_path, &scenario, error, sizeof error)) {
        fprintf(stderr, "%s\n", error);
        return false;
    }
    options->difftest = &scenario;
    options->depth = scenario.depth;    /* the original side starts with -8 for depth 8 */
    if (scenario.mode == SCENARIO_CAMPAIGN) {
        options->campaign_house = (char)toupper((unsigned char)scenario.mission[0]);
        options->mission_number = atoi(scenario.mission + 1);
    } else {
        options->map_name = scenario.map;
    }
    return true;
}

static bool parse_options(int argc, char **argv, Options *options)
{
    memset(options, 0, sizeof *options);
    bool map_given = false, mission_given = false;
    options->map_name = "2PLAY1";
    options->tileset = "BLOXBASE";
    options->attributes = "TILEATR2";
    options->dump_mouse_x = options->dump_mouse_y = -1;
    options->dump_ms = 2000;
    options->mission_number = 1;
    for (int i = 1; i < argc; i++) {
        bool has_value = i + 1 < argc;
        if (strcmp(argv[i], "--data") == 0 && has_value) {
            options->data_directory = argv[++i];
        } else if (strcmp(argv[i], "--map") == 0 && has_value) {
            options->map_name = argv[++i];
            map_given = true;
        } else if (strcmp(argv[i], "--tileset") == 0 && has_value) {
            options->tileset = argv[++i];
            options->tileset_given = true;
        } else if (strcmp(argv[i], "--attributes") == 0 && has_value) {
            options->attributes = argv[++i];
            options->attributes_given = true;
        } else if (strcmp(argv[i], "--mission") == 0 && has_value) {
            options->mission_path = argv[++i];
            mission_given = true;
        } else if (strcmp(argv[i], "--movies") == 0 && has_value) {
            options->movies_directory = argv[++i];
        } else if (strcmp(argv[i], "--music") == 0 && has_value) {
            options->music_directory = argv[++i];
        } else if (strcmp(argv[i], "--missions") == 0 && has_value) {
            options->missions_directory = argv[++i];
        } else if (strcmp(argv[i], "--campaign") == 0 && has_value) {
            options->campaign_house = (char)toupper((unsigned char)argv[++i][0]);
        } else if (strcmp(argv[i], "--mission-number") == 0 && has_value) {
            options->mission_number = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--dump") == 0 && has_value) {
            options->dump_path = argv[++i];
        } else if (strcmp(argv[i], "--depth") == 0 && has_value) {
            options->depth = atoi(argv[++i]);
            if (options->depth != 8 && options->depth != 16) return false;
        } else if (strcmp(argv[i], "--dump-mouse") == 0 && has_value) {
            if (sscanf(argv[++i], "%d,%d", &options->dump_mouse_x, &options->dump_mouse_y) != 2) return false;
        } else if (strcmp(argv[i], "--dump-click") == 0 && has_value) {
            if (options->dump_clicks == DUMP_CLICKS) return false;
            int click = options->dump_clicks++;
            char kind[8] = "left";
            options->dump_click_after[click] = -1;
            int fields = sscanf(argv[++i], "%d,%d,%7[a-z],%d", &options->dump_click_x[click], &options->dump_click_y[click], kind,
                                &options->dump_click_after[click]);
            if (fields < 2) return false;
            if (strcmp(kind, "right") == 0) options->dump_click_kind[click] = DUMP_CLICK_RIGHT;
            else if (strcmp(kind, "hold") == 0) options->dump_click_kind[click] = DUMP_CLICK_HOLD;
            else if (strcmp(kind, "left") == 0) options->dump_click_kind[click] = DUMP_CLICK_LEFT;
            else return false;
        } else if (strcmp(argv[i], "--dump-click-ticks") == 0 && has_value) {
            options->dump_click_ticks = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--dump-ticks") == 0 && has_value) {
            options->dump_ticks = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--dump-battle") == 0) {
            options->dump_battle = true;
        } else if (strcmp(argv[i], "--dump-select") == 0) {
            options->dump_select = true;
        } else if (strcmp(argv[i], "--dump-campaign") == 0 && has_value) {
            if (sscanf(argv[++i], "%c,%d", &options->dump_side, &options->dump_mission) != 2) return false;
            options->dump_side = (char)toupper((unsigned char)options->dump_side);
            if (strchr("AHO", options->dump_side) == NULL) return false;
        } else if (strcmp(argv[i], "--dump-ms") == 0 && has_value) {
            options->dump_ms = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--dump-page") == 0 && has_value) {
            options->dump_page = argv[++i];
        } else if (strcmp(argv[i], "--difftest") == 0 && has_value) {
            options->difftest_path = argv[++i];
        } else if (strcmp(argv[i], "--difftest-out") == 0 && has_value) {
            options->difftest_out = argv[++i];
        } else if (strcmp(argv[i], "--self-test") == 0) {
            options->self_test = true;
        } else if (strcmp(argv[i], "--self-test-skirmish") == 0 && has_value) {
            options->skirmish_test = argv[++i];
            if (strcmp(options->skirmish_test, "defaults") != 0 &&
                (strlen(options->skirmish_test) != 1 || options->skirmish_test[0] < '0' || options->skirmish_test[0] > '5')) {
                return false;
            }
        } else if (strcmp(argv[i], "--self-test-ingame-menu") == 0 && has_value) {
            options->ingame_menu_test = argv[++i];
            if (strcmp(options->ingame_menu_test, "skirmish") != 0 && strcmp(options->ingame_menu_test, "campaign") != 0) {
                return false;
            }
        } else if (strcmp(argv[i], "--self-test-holds") == 0) {
            options->holds_test = true;
        } else {
            return false;
        }
    }
    if ((options->difftest_path == NULL) != (options->difftest_out == NULL)) return false;
    if (options->difftest_path != NULL && !apply_difftest_scenario(options)) return false;
    if (options->campaign_house != 0 && strchr("AHO", options->campaign_house) == NULL) return false;
    options->menu_mode = !map_given && !mission_given && options->campaign_house == 0 && !options->self_test &&
                         options->difftest == NULL &&
                         (options->dump_path == NULL || options->dump_page != NULL);
    return true;
}

static bool directory_exists(const char *path)
{
    struct stat info;
    return stat(path, &info) == 0 && (info.st_mode & S_IFDIR);
}

/* Where the game data lives when the command line does not say: the
   DUNE2000_DATA / DUNE2000_MISSIONS variables, the application's own
   resources (Contents/Resources of the bundle, or next to the executable),
   then the per-user directory (~/Library/Application Support/Dune 2000). */
static void discover_directories(Options *options)
{
    static char data[1024], missions[1024];
    char base[1024], pref[1024];
    platform_base_path(base, sizeof base);
    platform_pref_path(pref, sizeof pref);
    if (options->data_directory == NULL) {
        const char *env = getenv("DUNE2000_DATA");
        if (env != NULL && env[0] && directory_exists(env)) {
            options->data_directory = env;
        } else {
            file_path_join(data, sizeof data, base, "Data");
            if (!directory_exists(data)) file_path_join(data, sizeof data, pref, "Data");
            if (directory_exists(data)) options->data_directory = data;
        }
    }
    if (options->missions_directory == NULL) {
        const char *env = getenv("DUNE2000_MISSIONS");
        if (env != NULL && env[0] && directory_exists(env)) {
            options->missions_directory = env;
        } else {
            file_path_join(missions, sizeof missions, base, "MISSIONS");
            if (!directory_exists(missions)) file_path_join(missions, sizeof missions, pref, "MISSIONS");
            if (!directory_exists(missions) && options->data_directory != NULL) {
                file_path_join(missions, sizeof missions, options->data_directory, "../MISSIONS");
            }
            if (directory_exists(missions)) options->missions_directory = missions;
        }
    }
    /* music: the CD's MUSIC directory next to MISSIONS (RESOURCE.CFG points the retail game
       at the CD), Data/music, the application's resources or the per-user directory */
    if (options->music_directory == NULL) {
        static char music[1024];
        const char *env = getenv("DUNE2000_MUSIC");
        const char *candidates[6][2] = {
            {env, ""},
            {options->missions_directory, "/../MUSIC"},
            {options->data_directory, "/music"},
            {options->data_directory, "/../MUSIC"},
            {base, "MUSIC"},
            {pref, "MUSIC"},
        };
        for (int i = 0; i < 6 && options->music_directory == NULL; i++) {
            if (candidates[i][0] == NULL || candidates[i][0][0] == 0) continue;
            snprintf(music, sizeof music, "%s%s", candidates[i][0], candidates[i][1]);
            if (directory_exists(music)) options->music_directory = music;
        }
    }
    /* movies: the CD's MOVIES directory (RESOURCE.CFG: data\movies\ on the CD) */
    if (options->movies_directory == NULL) {
        static char movies[1024];
        const char *env = getenv("DUNE2000_MOVIES");
        const char *candidates[6][2] = {
            {env, ""},
            {options->missions_directory, "/../MOVIES"},
            {options->data_directory, "/movies"},
            {options->data_directory, "/../MOVIES"},
            {base, "MOVIES"},
            {pref, "MOVIES"},
        };
        for (int i = 0; i < 6 && options->movies_directory == NULL; i++) {
            if (candidates[i][0] == NULL || candidates[i][0][0] == 0) continue;
            snprintf(movies, sizeof movies, "%s%s", candidates[i][0], candidates[i][1]);
            if (directory_exists(movies)) options->movies_directory = movies;
        }
    }
}

/* Everything a session owns: the tables, the interface assets, the current mission and the simulation. */
typedef struct Session {
    const Options *options;
    GameData data;
    Resource tileset;
    Resource tileset16;        /* <tileset>.R16 for 16-bit mode, may be empty */
    TileAttributes attributes;
    MissionFile mission;
    bool has_mission;
    World world;
    ShadeTables shade;
    Palette game_palette;      /* PALETTE.BIN with the house colour blocks in 128..255 (0x44ace0) */
    UiResource ui;
    UiResource ui16;           /* UI_ENG.R16 */
    FileBytes background16;    /* UIBB.R16: 640 x 400 words */
    FileBytes background;      /* UIBB.R8, a raw 640 x 400 frame */
    Font font, font_colour;
    HudAssets hud;
    Interface interface;
    bool clear_input;          /* ClearInputState (0x42a420) is due before the next poll */
    HudKept kept;                     /* what the back buffer and the clock images carry between frames */
    Audio audio;
    int applied_music_volume;  /* GameLoop's last applied gCDVolume (lastMusic, 0x430ba1) */
    char music_page[32];       /* the top page whose music was last applied */
    MenuSystem menu;
    SkirmishOptions skirmish;  /* the game-setup options of a skirmish (3.1 step 4) */
    VqaMovie movie;            /* the film a MOVIE widget asked for */
    bool movie_playing;
    uint16_t *movie_picture;   /* the picture on screen (g_6b2458); movie.pixels holds the frame read ahead */
    int movie_decoded;         /* frames read and drawn into movie.pixels */
    int movie_shown;           /* frames presented: the last shown is movie_shown - 1 */
    long movie_samples_pushed; /* the film's sound handed to the device */
    unsigned movie_clock_ms;   /* without sound: the wall time the clock counts from */
    bool in_game;              /* a world is running (the menus may sit above it) */
    GameClock clock;
    char house;                /* campaign house letter or 0 for skirmish */
    int mission_number;
    int campaign_difficulty;   /* gDifficultyLevel when the campaign mission was started from the menus (0x4e3084) */
    char stem[16];             /* campaign mission stem, e.g. A1V2 */
    char save_directory[1024]; /* GameSave: next to the working directory, or per user for the bundle */
    char config_path[1100];    /* dune2000.cfg: in the working directory, or per user for the bundle */
    GameConfig config;
    Tooltip tooltip;           /* the in-game tooltip (0x4333a0) */
    char mission_path[1024], map_path[1024];
    PointerAnimation pointer;         /* the pointer's frame and draw count (0x50b7c0 / 0x50b7c4), game and menus alike */
    int pending_speed;                /* SetGameSpeed's order (0x4438a0): the new speed, 0 none */
    uint32_t pending_speed_tick;      /* the model tick it takes effect (the order latency later) */
    MenuRequest deferred_start;       /* the start or load waiting behind the LOADING page */
    bool start_deferred;
    bool aborting_shown;              /* the ABORTING page is up for its one frame */
    SpeechDrainStage outcome_drain;   /* GameLoop's drain after the outcome voice (0x431a37, 0x431c38), idle none */
} Session;

static int house_index(char house)
{
    return house == 'H' ? 1 : house == 'O' ? 2 : 0;
}

static void use_palette(Session *session, const Palette *palette);
static void start_movie(Session *session, const char *stem);

/* LoadMission 0x45d5e4..0x45d70c for a campaign stem: the compiled
   mission "<MISSIONS>/_<STEM>.MIS" (byte 0x4e6cc0 is 1, so retail never
   reads the text form) and the map "<MISSIONS>/<STEM>.MAP". */
static bool campaign_paths_for_stem(const Options *options, const char *stem, Session *session)
{
    if (options->missions_directory == NULL) return false;
    snprintf(session->mission_path, sizeof session->mission_path, "%s/_%s.MIS", options->missions_directory, stem);
    FILE *probe = fopen(session->mission_path, "rb");
    if (probe == NULL) return false;
    fclose(probe);
    snprintf(session->map_path, sizeof session->map_path, "%s/%s.MAP", options->missions_directory, stem);
    snprintf(session->stem, sizeof session->stem, "%s", stem);
    return true;
}

static bool campaign_paths(const Options *options, char house, int number, Session *session)
{
    char stem[16];
    snprintf(stem, sizeof stem, "%c%dV1", house, number);
    return campaign_paths_for_stem(options, stem, session);
}

static bool load_map(const Options *options, const Session *session, Map *map)
{
    char path[1024];
    if (session->map_path[0]) {
        snprintf(path, sizeof path, "%s", session->map_path);
    } else if (strchr(options->map_name, '/') != NULL || strchr(options->map_name, '\\') != NULL) {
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

/* Load the mission (when any), the tileset it names, the map, and start the world (spec 3.1). */
static bool start_mission(Session *session)
{
    const Options *options = session->options;
    char path[1024];
    char name[256];
    session->has_mission = false;
    const char *mission_path = session->mission_path[0] ? session->mission_path : options->mission_path;
    char practice_path[1024];
    bool skirmish = mission_path == NULL;
    if (skirmish) {
        /* every skirmish uses the practice mission file (3.1) */
        file_path_join(practice_path, sizeof practice_path, options->data_directory, "maps/_PRAC.MIS");
        FILE *probe = fopen(practice_path, "rb");
        if (probe != NULL) {
            fclose(probe);
            mission_path = practice_path;
        }
    }
    if (mission_path != NULL) {
        if (!mission_load(mission_path, &session->mission)) {
            fprintf(stderr, "cannot load %s\n", mission_path);
            return false;
        }
        session->has_mission = true;
    }
    const char *tileset = options->tileset;
    const char *attributes = options->attributes;
    if (session->has_mission && !options->tileset_given && session->mission.tileset[0]) tileset = session->mission.tileset;
    if (session->has_mission && !options->attributes_given && session->mission.attributes[0]) attributes = session->mission.attributes;
    resource_free(&session->tileset);
    snprintf(name, sizeof name, "%s.R8", tileset);
    file_path_join(path, sizeof path, options->data_directory, name);
    if (!resource_load_file(path, &session->tileset)) {
        fprintf(stderr, "cannot load %s\n", path);
        return false;
    }
    /* the 16-bit tiles; without them 16-bit mode draws the 8-bit ones through the palette */
    resource_free(&session->tileset16);
    snprintf(name, sizeof name, "%s.R16", tileset);
    file_path_join(path, sizeof path, options->data_directory, name);
    if (!resource_load_file(path, &session->tileset16) || session->tileset16.count != session->tileset.count) {
        resource_free(&session->tileset16);
    }
    snprintf(name, sizeof name, "bin/%s.BIN", attributes);
    file_path_join(path, sizeof path, options->data_directory, name);
    if (!tile_attributes_load(path, &session->attributes)) {
        fprintf(stderr, "cannot load %s\n", path);
        return false;
    }
    /* the differential test rig gives the seed the original's GameLoop
       starts from (its hook sets 0x4e9640 at GameLoop entry) */
    const Scenario *difftest = options->difftest;
    uint32_t seed = difftest != NULL ? difftest->seed : (uint32_t)platform_ticks_ms() + 1;
    world_init(&session->world, &session->data, seed);
    /* SetModelLatency (GameLoop 0x430512) seeds a campaign mission again
       with srand(clock in ms) at 0x42ff65 (a skirmish skips it, 0x42ef85).
       The rig's hook hands the original the scenario seed there instead of
       the clock, so the difftest harness does the same. */
    uint32_t mission_clock = difftest != NULL ? difftest->seed : (uint32_t)platform_ticks_ms();
    world_seed_mission(&session->world, skirmish ? GAME_SKIRMISH : GAME_CAMPAIGN, mission_clock);
    /* GameLoop 0x432328: a skirmish draws its slot colours after
       LoadGraphics' draws (world_init) and before the mission and map */
    if (skirmish) skirmish_choose_colours(&session->world, &session->skirmish);
    if (!load_map(options, session, &session->world.map)) return false;
    map_file_apply_attributes(&session->world.map, &session->attributes);
    GameType type = session->house ? GAME_CAMPAIGN : GAME_SKIRMISH;
    /* the player's side is the house of the campaign (gSideId: A 0, H 1, O 2, LoadMission 0x45d7a5);
       skirmish players take side 0 */
    int local_side = session->house ? house_index(session->house) : 0;
    world_start(&session->world, session->has_mission ? &session->mission : NULL, local_side, type,
                skirmish ? session->skirmish.difficulty : session->campaign_difficulty);
    /* SetupMission 0x452aa9: a campaign mission places every building and
       unit of the map; a skirmish places none of them and sets the players
       up from the flags instead (MCV, starting units and the map's sandworms) */
    if (skirmish) {
        skirmish_setup(&session->world, &session->skirmish);
    } else {
        world_place_map_objects(&session->world);
    }
    palette_apply_house_colours(&session->game_palette, &session->data.palette,
                                (const uint16_t (*)[16])session->data.house_colours);
    use_palette(session, &session->game_palette);
    if (session->menu.data != NULL) menu_set_game_palette(&session->menu, &session->game_palette);
    /* computer control: world_begin_mission runs ActivateAI for every
       record with byte +1 (0x43095a), as the mission file or the skirmish
       set-up left them. A bare map without a mission file (port only,
       the --map option) hands every other side that owns something to the
       computer. */
    World *started = &session->world;
    for (int side = 0; side < SIDE_COUNT && !session->has_mission; side++) {
        bool owns = started->sides[side].lists[OBJECT_UNIT].count > 0 || started->sides[side].lists[OBJECT_BUILDING].count > 0;
        started->opponents[side].active = side != local_side && owns;
    }
    interface_init(&session->interface, &session->world, local_side);
    session->interface.player_name = session->menu.player_name;
    hud_forget_kept(&session->kept);
    tooltip_init(&session->tooltip);
    /* 0x43088c: the initial view is the side's home (GetSideViewOrigin
       0x455e30, nothing selected), and the four view bookmarks start on it
       (0x4308bd) */
    interface_home_view(&session->interface, &session->world, false);
    for (int slot = 0; slot < VIEW_BOOKMARKS; slot++) {
        session->interface.bookmark_x[slot] = session->interface.view.scroll_x;
        session->interface.bookmark_y[slot] = session->interface.view.scroll_y;
    }
    world_begin_mission(&session->world);
    return true;
}

/* GameLoop's music for a new mission (0x430aae..0x430b9c): a campaign
   mission asks for its campaign record's track, a skirmish for
   arakatak.aud, which PlayMusicFile refuses (faithful: no music in a
   skirmish unless a track was picked in the sound options); the name
   becomes the current track either way and gCDVolume is applied to what
   plays. A loaded game plays the current track instead (0x429e34..0x429e6b;
   the port's save does not hold the name, so it is the one current at
   the load). */
static void start_mission_music(Session *session, bool loaded)
{
    Audio *audio = &session->audio;
    audio_set_game(audio, true, session->house != 0, true);
    audio_reset_voice_queues(audio);    /* ResetSpeech 0x43098e / 0x429e34 */
    session->applied_music_volume = audio->music_volume;    /* lastMusic (0x430ba1) */
    if (loaded) {
        if (audio->music_stem[0] == 0) {
            audio_stop_music(audio);
        } else {
            char stem[sizeof audio->music_stem];
            snprintf(stem, sizeof stem, "%s", audio->music_stem);
            audio_play_music_file(audio, stem);
        }
        return;
    }
    const char *stem = session->house != 0
                     ? session->data.campaign[house_index(session->house) * 10 + session->mission_number].music
                     : "arakatak";
    audio_play_music_file(audio, stem);
    audio_set_track(audio, stem);
    audio_set_music_volume(audio, audio->music_volume);
}

/* Rebuild everything derived from the shown palette: shade tables, the grey
   copy of icons and the colour font remap (white row 15 of FONTCOL.FPL). */
static void use_palette(Session *session, const Palette *palette)
{
    shade_tables_build(&session->shade, palette);
    char cache[1200];    /* the shipped tables replace the rebuilt ones (0x453a87) */
    file_path_join(cache, sizeof cache, session->options->data_directory, "PALETTE.RES");
    shade_tables_load_cache(&session->shade, cache);
    session->hud.palette = palette;
    hud_build_grey_remap(&session->hud, palette);
    /* LoadFontPalette (0x4162e0): the first 16 colours of FONTCOL.FPL, in
       8-bit the nearest of entries 2..255, in 16-bit ColourToPixel16 */
    for (int entry = 0; entry < 16; entry++) {
        int red = session->font_colour.palette_red[entry], green = session->font_colour.palette_green[entry];
        int blue = session->font_colour.palette_blue[entry];
        session->hud.font_colour_remap[entry] = palette_nearest_index(palette, red >> 2, green >> 2, blue >> 2);
        session->hud.font_colour_ramp16[entry] = rgb15(red, green, blue);
    }
}

/* The difficulty and the skirmish page's options of a differential test
   scenario (the globals its original-side hook sets, game_addresses.h). */
static void apply_difftest_options(const Scenario *scenario, Session *session)
{
    session->campaign_difficulty = scenario->difficulty;
    session->skirmish.difficulty = scenario->difficulty;
    session->skirmish.player_house = scenario->player_house;
    session->skirmish.player_colour = scenario->player_colour;
    session->skirmish.opponents = scenario->opponents;
    session->skirmish.credits = scenario->credits;
    session->skirmish.starting_units = scenario->start_units;
    session->skirmish.tech_level = scenario->tech_level;
    session->skirmish.crates = scenario->crates != 0;
    session->skirmish.worms = scenario->worms;
}

static bool load_session(Session *session)
{
    const Options *options = session->options;
    char error[512];
    if (!game_data_load(&session->data, options->data_directory, error, sizeof error)) {
        fprintf(stderr, "%s\n", error);
        return false;
    }
    session->house = options->campaign_house;
    session->mission_number = options->mission_number;
    skirmish_options_default(&session->skirmish);
    if (options->difftest != NULL) {
        apply_difftest_options(options->difftest, session);
        if (session->house && !campaign_paths_for_stem(options, options->difftest->mission, session)) {
            fprintf(stderr, "no mission %s in %s\n", options->difftest->mission, options->missions_directory);
            return false;
        }
    } else if (session->house && !campaign_paths(options, session->house, session->mission_number, session)) {
        fprintf(stderr, "no mission %c%d in %s\n", session->house, session->mission_number, options->missions_directory);
        return false;
    }
    char path[1024];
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
    /* 16-bit interface (optional) */
    file_path_join(path, sizeof path, options->data_directory, "UI_ENG.R16");
    if (!ui_resource_load(path, &session->ui16)) memset(&session->ui16, 0, sizeof session->ui16);
    file_path_join(path, sizeof path, options->data_directory, "UIBB.R16");
    if (!file_bytes_read(path, &session->background16) || session->background16.size < (size_t)SCREEN_WIDTH * SCREEN_HEIGHT * 2) {
        file_bytes_free(&session->background16);
    }
    session->hud.background16 = session->background16.bytes != NULL ? (const uint16_t *)(const void *)session->background16.bytes : NULL;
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
    use_palette(session, &session->data.palette);
    session->hud.player_name = session->menu.player_name;
    if (!options->menu_mode && !start_mission(session)) return false;
    audio_init(&session->audio, &session->data, options->data_directory, options->menu_mode ? 0 : session->world.sides[session->world.local_side].house);
    if (options->music_directory != NULL) audio_set_music_directory(&session->audio, options->music_directory);
    if (!menu_init(&session->menu, &session->data, options->data_directory, &session->hud)) return false;
    if (!options->menu_mode) menu_set_game_palette(&session->menu, &session->game_palette);
    char base[1024];
    platform_base_path(base, sizeof base);
    bool bundled = strstr(base, ".app/") != NULL;
    if (bundled) {
        char pref[1024];
        platform_pref_path(pref, sizeof pref);
        file_path_join(session->save_directory, sizeof session->save_directory, pref, "GameSave");
        file_path_join(session->config_path, sizeof session->config_path, pref, "dune2000.cfg");
    } else {
        text_copy(session->save_directory, sizeof session->save_directory, "GameSave");
        text_copy(session->config_path, sizeof session->config_path, "dune2000.cfg");
    }
    /* LoadConfig (0x460d90) from the CUIManager constructor; --depth stands
       for the original's 8-bit / 16-bit command-line flags (0x794144, 0x794148),
       which override the file */
    config_defaults(&session->config);
    config_default_player_name(&session->config, &session->data.text);
    /* the headless skirmish test starts from a new file's values, whatever was saved */
    if (options->skirmish_test == NULL) config_read(session->config_path, &session->config);
    if (options->depth != 0) session->config.bits_per_pixel = options->depth;
    config_to_menu(&session->config, &session->menu);
    /* a map given on the command line is a skirmish (gGameType 1) */
    if (!options->menu_mode && !session->house) menu_set_int(&session->menu, "gGameType", GAME_TYPE_SKIRMISH);
    snprintf(session->menu.save_directory, sizeof session->menu.save_directory, "%s", session->save_directory);
    snprintf(session->menu.music_directory, sizeof session->menu.music_directory, "%s", session->audio.music_directory);
    session->menu.playing_track = session->audio.music_stem;
    session->in_game = !options->menu_mode;
    return true;
}

static void free_session(Session *session)
{
    menu_free(&session->menu);
    resource_free(&session->tileset);
    resource_free(&session->tileset16);
    ui_resource_free(&session->ui);
    if (session->ui16.bytes != NULL) ui_resource_free(&session->ui16);
    file_bytes_free(&session->background16);
    file_bytes_free(&session->background);
    font_free(&session->font);
    font_free(&session->font_colour);
    audio_free(&session->audio);
    game_data_free(&session->data);
}

/* Prepare a frame in the depth shown: the menus without a game underneath
   are always 16-bit (the menu loop sets the display to 16 bits, 0x42a460;
   GameLoop restores gGameBitsPerPixel, 0x4303fa), the game and the pages
   above it use gGameBitsPerPixel (spec 4.7). 16-bit draws the .R16
   pictures, 8-bit the .R8 ones; `palette` is the palette the frame is
   shown with. */
static void begin_frame(Framebuffer *buffer, Session *session, const Palette *palette, bool game_shown)
{
    buffer->true_colour = !game_shown || menu_get_int(&session->menu, "gGameBitsPerPixel") == 16;
    framebuffer_set_palette(buffer, palette);
    session->hud.ui = buffer->true_colour && session->ui16.bytes != NULL ? &session->ui16 : &session->ui;
}

/* The frame of the game: the map view (interface/game_view.c, which also
   runs the original's draw-time counters, hence the mutable session), the
   sidebar, the tooltip and the cursor. */
static void draw_frame(Framebuffer *buffer, Session *session, bool with_cursor)
{
    const Resource *tiles = buffer->true_colour && session->tileset16.count > 0 ? &session->tileset16 : &session->tileset;
    framebuffer_clear(buffer, 0);
    /* GameLoop draws the game view and the sidebar's power bar only while
       no page is open (0x430e0e); the bar's draw is what stores the ratio
       the power messages compare with (DrawPowerBar 0x40d070) */
    if (session->menu.page_count == 0) production_power_bar_drawn(&session->world.sides[session->world.local_side]);
    game_view_draw(buffer, &session->interface, &session->world, &session->data, &session->shade, tiles, &session->hud);
    hud_draw_sidebar(buffer, &session->interface, &session->world, &session->data, &session->hud, &session->kept,
                     session->menu.page_count > 0);
    tooltip_draw(buffer, &session->tooltip, &session->hud);
    if (with_cursor) {
        hud_draw_pointer(buffer, &session->pointer, session->interface.cursor_id, session->interface.hover_x,
                         session->interface.hover_y, &session->data, &session->hud, true);
    }
}

/* Write the frame buffer through the palette as a binary PPM (debugging aid). */
static bool write_ppm(const char *path, const Framebuffer *buffer, const Palette *palette)
{
    FILE *stream = fopen(path, "wb");
    if (stream == NULL) return false;
    fprintf(stream, "P6\n%d %d\n255\n", SCREEN_WIDTH, SCREEN_HEIGHT);
    for (int i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT; i++) {
        uint8_t rgb[3];
        if (buffer->true_colour) {
            uint16_t v = buffer->rgb[i];
            rgb[0] = (uint8_t)(((v >> 10) & 31) << 3);
            rgb[1] = (uint8_t)(((v >> 5) & 31) << 3);
            rgb[2] = (uint8_t)((v & 31) << 3);
        } else {
            uint8_t index = buffer->pixels[i];
            rgb[0] = palette->red[index];
            rgb[1] = palette->green[index];
            rgb[2] = palette->blue[index];
        }
        fwrite(rgb, 1, 3, stream);
    }
    fclose(stream);
    return true;
}

/* Development aid for --dump-click: a click (one frame with the button
   going down, one with it coming up; the left button unless the click says
   right) at the given point, or for a hold only the frame with the left
   button going down, then the click's ticks (its fourth field, else
   --dump-click-ticks) with the pointer
   resting there (the left button still down for a hold), each with an
   interface pass and a drawn frame, as the frame loop runs them, so what
   carries over between frames (the radar area) shows as in play. */
static void dump_click(Framebuffer *frame, Session *session, int click)
{
    const Options *options = session->options;
    DumpClickKind kind = options->dump_click_kind[click];
    bool right = kind == DUMP_CLICK_RIGHT;
    InputState input = {0};
    input.mouse_x = options->dump_click_x[click];
    input.mouse_y = options->dump_click_y[click];
    input.left_press_x = input.left_release_x = input.mouse_x;    /* the latches the press and the release keep */
    input.left_press_y = input.left_release_y = input.mouse_y;
    begin_frame(frame, session, &session->game_palette, true);
    draw_frame(frame, session, false);
    if (right) input.right_pressed = input.right_held = true;
    else input.left_pressed = input.left_held = true;
    interface_update(&session->interface, &session->world, &input, session->hud.ui);
    draw_frame(frame, session, false);
    input.left_pressed = input.right_pressed = false;
    if (kind != DUMP_CLICK_HOLD) {
        input.left_held = input.right_held = false;
        if (right) input.right_released = true;
        else input.left_released = true;
        interface_update(&session->interface, &session->world, &input, session->hud.ui);
        draw_frame(frame, session, false);
        input.left_released = input.right_released = false;
    }
    int ticks = options->dump_click_after[click] >= 0 ? options->dump_click_after[click] : options->dump_click_ticks;
    for (int t = 0; t < ticks; t++) {
        world_tick(&session->world);
        interface_update(&session->interface, &session->world, &input, session->hud.ui);
        draw_frame(frame, session, false);
    }
}

static int run_dump(Session *session, const char *path)
{
    Framebuffer *frame = calloc(1, sizeof *frame);
    const char *page = session->options->dump_page;
    if (page != NULL && session->in_game) {
        /* with a map or mission: the page opened above the running game, as
           ESC opens the in-game menu, drawn in the game's depth (--depth) */
        MenuSystem *menu = &session->menu;
        menu->over_game = true;
        if (!menu_open(menu, page)) return 1;
        InputState input = {0};
        begin_frame(frame, session, &session->game_palette, true);
        for (unsigned t = 0; t < (unsigned)session->options->dump_ms; t += 16) {
            menu_update(menu, &input, t);
            draw_frame(frame, session, false);
            menu_draw(menu, frame);
        }
        bool written = write_ppm(path, frame, &session->game_palette);
        free(frame);
        return written ? 0 : 1;
    }
    if (page != NULL) {
        /* the page above the main menu, after --dump-ms of animation (two seconds) */
        MenuSystem *menu = &session->menu;
        if (session->options->dump_side != 0) menu_set_int(menu, "gSideId", (int)(strchr("AHO", session->options->dump_side) - "AHO"));
        if (session->options->dump_mission > 0) menu_set_int(menu, "gMissionNumber", session->options->dump_mission);
        menu_open(menu, "MAINMENU");
        if (strcmp(page, "MAINMENU") != 0 && !menu_open(menu, page)) return 1;
        InputState input = {0};
        /* every frame is drawn too: the page draws run the credits scroller (0x425630) */
        begin_frame(frame, session, &session->menu.palette, false);
        for (unsigned t = 0; t < (unsigned)session->options->dump_ms; t += 16) {
            menu_update(menu, &input, t);
            framebuffer_clear(frame, 0);
            menu_draw(menu, frame);
        }
    } else {
        for (int t = 0; t < session->options->dump_ticks; t++) world_tick(&session->world);
        if (session->options->dump_battle) {
            int explosions = 0, bullets = 0;
            for (int s = 0; s < SIDE_COUNT; s++) {
                explosions += session->world.sides[s].lists[OBJECT_EXPLOSION].count;
                bullets += session->world.sides[s].lists[OBJECT_BULLET].count;
            }
            int worms = 0, hunting = 0;
            for (int s = 0; s < SIDE_COUNT; s++) {
                const Side *side = &session->world.sides[s];
                for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(side, i)->next) {
                    const Unit *unit = &side_object_const(side, i)->as.unit;
                    if (session->data.templates.units[unit->template_index].special_kind != KIND_SANDWORM) continue;
                    worms++;
                    hunting += unit->state == UNIT_STATE_WORM_HUNT;
                }
            }
            fprintf(stderr, "dump: %d explosions, %d bullets, %d sand specks, %d worms (%d hunting)\n", explosions, bullets,
                    session->world.particles.count, worms, hunting);
            /* centre the view on the first explosion over explored ground */
            bool centred = false;
            for (int s = 0; s < SIDE_COUNT && !centred; s++) {
                const Side *side = &session->world.sides[s];
                for (uint16_t i = side_first(side, OBJECT_EXPLOSION); i != NO_OBJECT && !centred;
                     i = side_object_const(side, i)->next) {
                    const Explosion *explosion = &side_object_const(side, i)->as.explosion;
                    int tile_x = (explosion->x >> 16) / TILE_PIXELS, tile_y = (explosion->y >> 16) / TILE_PIXELS;
                    if (!map_contains(&session->world.map, tile_x, tile_y)) continue;
                    if (!shroud_is_revealed(&session->world.map.cells[tile_y * session->world.map.width + tile_x])) continue;
                    session->interface.view.scroll_x = (explosion->x >> 16) - VIEW_WIDTH / 2;
                    session->interface.view.scroll_y = (explosion->y >> 16) - VIEW_HEIGHT / 2;
                    map_view_clamp(&session->interface.view, &session->world.map);
                    centred = true;
                }
            }
        }
        if (session->options->dump_select) {
            /* every unit of the player and the first building, to check the selection boxes
               (the boxes follow the objects' own selected bytes) */
            Side *side = &session->world.sides[session->world.local_side];
            for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(side, i)->next) {
                side_object(side, i)->as.unit.selected = 1;
            }
            uint16_t building = side_first(side, OBJECT_BUILDING);
            if (building != NO_OBJECT) side_object(side, building)->as.building.selected = 1;
        }
        for (int click = 0; click < session->options->dump_clicks; click++) dump_click(frame, session, click);
        if (session->options->dump_mouse_x >= 0) {
            /* the pointer rests long enough for the map and button tooltips */
            /* one interface pass with the pointer there picks its cursor
               (an edge scrolls the view and shows the scroll arrow) */
            InputState pointer = {0};
            pointer.mouse_x = session->options->dump_mouse_x;
            pointer.mouse_y = session->options->dump_mouse_y;
            interface_update(&session->interface, &session->world, &pointer, session->hud.ui);
            session->interface.hover_x = session->options->dump_mouse_x;
            session->interface.hover_y = session->options->dump_mouse_y;
            const TooltipSources sources = {session->hud.ui, &session->attributes, &session->data.text, &session->font,
                                            session->data.font_map};
            for (int f = 0; f <= TOOLTIP_REST_FRAMES; f++) {
                tooltip_update(&session->tooltip, &session->interface, &session->world, &sources);
            }
        }
        begin_frame(frame, session, &session->game_palette, true);
        draw_frame(frame, session, session->options->dump_mouse_x >= 0);
    }
    bool written = write_ppm(path, frame, page != NULL ? &session->menu.palette : &session->game_palette);
    free(frame);
    return written ? 0 : 1;
}

/* Cells whose occupancy bits (0x3f8) no live unit or building explains, and
   building cells whose owner bits lost their building: they block concrete
   and placement although they look empty. */
static int count_stale_cells(const World *world)
{
    static uint8_t claimed[MAP_MAX_SIZE * MAP_MAX_SIZE];
    memset(claimed, 0, sizeof claimed);
    for (int s = 0; s < SIDE_COUNT; s++) {
        const Side *side = &world->sides[s];
        for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(side, i)->next) {
            const Unit *unit = &side_object_const(side, i)->as.unit;
            if (unit->tile_x < world->map.width && unit->tile_y < world->map.height) {
                claimed[unit->tile_y * world->map.width + unit->tile_x] = 1;
                if (unit->flags & UNIT_BLOCK_TO_MARKED) claimed[unit->next_tile_y * world->map.width + unit->next_tile_x] = 1;
            }
        }
    }
    int stale = 0;
    for (int y = 0; y < world->map.height; y++) {
        for (int x = 0; x < world->map.width; x++) {
            uint32_t flags = world->map.cells[y * world->map.width + x].flags;
            /* building bits whose owner side no longer names a building there */
            bool orphan_building = (flags & CELL_BUILDING) && building_on_cell((World *)world, x, y, NULL) == NULL;
            if (orphan_building || ((flags & 0x3e8u) && !(flags & CELL_BUILDING) && !claimed[y * world->map.width + x])) {
                if (stale < 5) fprintf(stderr, "stale occupancy %#x at %d,%d\n", flags & 0x3ffu, x, y);
                stale++;
            }
        }
    }
    return stale;
}

/* A scenario order as the port's order record (core/orders.h); the
   fields are those of the original's 0xa8-byte record the hook builds. */
static Order difftest_order(const ScenarioOrder *source)
{
    Order order;
    memset(&order, 0, sizeof order);
    order.type = source->kind;
    order.side = source->side;
    order.target_side = source->target_side;
    order.building_x = source->building_x;
    order.building_y = source->building_y;
    order.tile_x = source->x;
    order.tile_y = source->y;
    order.target_index = source->target_slot;
    order.count = source->count;
    for (int i = 0; i < source->count && i < ORDER_MAX_ENTRIES; i++) order.list[i] = (int16_t)source->list[i];
    return order;
}

static void play_interface_speech(Session *session);
static void play_speech_now(Session *session);
static void play_tick_sounds(Session *session);
static bool step_frame(Session *session, const InputState *input, unsigned now, bool *quit);
static const Palette *compose_frame(Framebuffer *buffer, Session *session, bool menus_open, bool *pointer_shown);
static void count_game_frame(Session *session);
static void begin_outcome_drain(Session *session, bool announced_before);
static void hold_without_window(Session *session, unsigned *now, bool *quit);

/* The rig's speech (both difftest loops): requests end the moment they
   start, as the hook makes the original's speech behave; the log file
   receives every request taken. */
static FILE *open_speech_log(Session *session, const char *out)
{
    Audio *audio = &session->audio;
    audio->instant_speech = true;
    audio_set_game(audio, true, session->house != 0, true);
    char log_path[1200];
    snprintf(log_path, sizeof log_path, "%s/speech_log.txt", out);
    FILE *speech_log = fopen(log_path, "w");
    if (speech_log == NULL) fprintf(stderr, "difftest: cannot write %s\n", log_path);
    return speech_log;
}

/* UpdateSpeech of the frame (0x430dcf) as the rig runs it. */
static void take_speech(Session *session, FILE *speech_log)
{
    int spoken;
    if (audio_take_speech_instantly(&session->audio, &spoken)) {
        fprintf(speech_log, "%u %d\n", (unsigned)session->world.ticks, spoken);
    }
}

/* The interface's PlaySpeech calls of this frame (play_interface_speech)
   at the game tick the original makes them at: the audio module stamps
   repeat-delayed requests with its tick (PlaySpeech 0x45879a reads
   gGameTicks). */
static void play_speech_now(Session *session)
{
    session->audio.tick = session->world.ticks;
    play_interface_speech(session);
}

/* The sound calls a model tick makes in the original: AddMessage with its
   PlayHouseSpeech (0x40cf30, the message voices), then the world's other
   sound events, with the view for the on-screen tests. */
static void play_tick_sounds(Session *session)
{
    interface_drain_announcements(&session->interface, &session->world);
    play_speech_now(session);
    audio_update(&session->audio, &session->world, session->interface.view.scroll_x, session->interface.view.scroll_y,
                 VIEW_WIDTH, VIEW_HEIGHT);
}

static int run_difftest_with_input(Session *session);

/* --difftest: run the scenario headless. Each pass is one frame of the
   original's GameLoop with the rig's hook, in its order: the frame draw's
   model part (the power bar's store, DrawPowerBar 0x40d070 at 0x430ee7;
   no page is ever open), then the input step where the hook queues the
   orders due after the current tick (0x4316c2; on the first frame it also
   writes `dump 0`), then one model tick, then the dump when the scenario
   asks for this tick (after the tick's last call, 0x431e59). The message
   lines follow the original's order: added inside the tick (the port takes
   the tick's announcements right after it), the oldest expired one dropped
   by the next frame's draw (0x40cf09). */
static int run_difftest(Session *session)
{
    const Scenario *scenario = session->options->difftest;
    if (scenario->input_count > 0) return run_difftest_with_input(session);
    World *world = &session->world;
    const char *out = session->options->difftest_out;
    int next_order = 0;
    bool first_frame = true;
    DumpSources sources = {
        .message_lines = &session->interface.message_lines,
        .depth = scenario->depth,
        .game_palette = &session->game_palette,
        .tiles = scenario->depth == 16 && session->tileset16.count > 0 ? &session->tileset16 : &session->tileset,
        .shade = &session->shade,
        .audio = &session->audio,
    };
    FILE *speech_log = open_speech_log(session, out);
    if (speech_log == NULL) return 1;
    int result = 0;
    unsigned now = 0;
    bool quit = false;
    while (world->ticks < scenario->last_tick) {
        /* the hook pins the original's measured ticks per second (MTPS
           0x6b2398) before every tick; the harness uses the same value */
        world->measured_ticks_per_second = DUMP_TICKS_PER_SECOND;
        take_speech(session, speech_log);
        production_power_bar_drawn(&world->sides[world->local_side]);
        interface_expire_message_line(&session->interface, world->ticks);    /* DrawClockAndMessages 0x40cf09 */
        if (first_frame && scenario_dumps_at(scenario, 0) && !state_dump_write(world, &sources, out)) {
            result = 1;
            break;
        }
        first_frame = false;
        while (next_order < scenario->order_count && scenario->orders[next_order].tick <= world->ticks) {
            Order order = difftest_order(&scenario->orders[next_order++]);
            if (!orders_queue(world, &order)) fprintf(stderr, "difftest: order queue full at tick %u\n", (unsigned)world->ticks);
        }
        bool announced = world->campaign.outcome_announced;
        world_tick(world);
        play_tick_sounds(session);
        begin_outcome_drain(session, announced);
        hold_without_window(session, &now, &quit);    /* zero-length under the instant speech */
        if (scenario_dumps_at(scenario, world->ticks) && !state_dump_write(world, &sources, out)) {
            result = 1;
            break;
        }
    }
    fclose(speech_log);
    if (result != 0) {
        fprintf(stderr, "difftest: cannot write a dump into %s\n", out);
        return result;
    }
    printf("difftest %s: %u ticks, %d orders, %d dumps\n", scenario->name, (unsigned)world->ticks, next_order,
           scenario->dump_count);
    return 0;
}

/* --difftest with player input (round 4): the window loop's frame without
   a window, as the original runs under the hook with the scenario's
   window messages. Each frame: the speech step (UpdateSpeech 0x430dcf),
   the message pump with the input events due in this frame (0x431488;
   the frame's index among the frames of its tick counts the frames of a
   paused game), dump 0 on the first frame, the scenario's orders (while
   no page is open: the hook queues them where HandleGameLoopEvents runs,
   before it), then step_frame (the interface pass, the in-game menu, the
   forced tick: the hook sets 0x510534), the dump after a tick, and the
   draw (compose_frame: the power bar's store and the frame's draw-time
   state). A frame limit stops a scenario that
   never reaches its last tick (a menu left open). */
static int run_difftest_with_input(Session *session)
{
    const Scenario *scenario = session->options->difftest;
    World *world = &session->world;
    const char *out = session->options->difftest_out;
    DumpSources sources = {
        .message_lines = &session->interface.message_lines,
        .depth = scenario->depth,
        .game_palette = &session->game_palette,
        .tiles = scenario->depth == 16 && session->tileset16.count > 0 ? &session->tileset16 : &session->tileset,
        .shade = &session->shade,
        .audio = &session->audio,
        .interface = &session->interface,
    };
    FILE *speech_log = open_speech_log(session, out);
    if (speech_log == NULL) return 1;
    Framebuffer *buffer = calloc(1, sizeof *buffer);
    if (buffer == NULL) {
        fclose(speech_log);
        return 1;
    }
    game_clock_init(&session->clock);
    session->clock.forced = true;
    /* the globals the menus hold in a running mission (the hook enters
       GameLoop with gGameState 2; the in-game pages read them) */
    MenuSystem *menu = &session->menu;
    menu_set_int(menu, "gGameState", GAME_STATE_MAIN_LOOP);
    menu_set_int(menu, "gGameType", session->house ? GAME_TYPE_CAMPAIGN : GAME_TYPE_SKIRMISH);
    menu_set_int(menu, "gSideId", world->local_side);
    InputState input;
    memset(&input, 0, sizeof input);
    unsigned now = 0;
    uint32_t frame_tick = UINT32_MAX, frame_in_tick = 0;
    int next_input = 0, next_order = 0;
    bool first_frame = true, quit = false;
    int result = 0;
    const long frame_limit = 4L * scenario->last_tick + 100000;
    long frames = 0;
    while (world->ticks < scenario->last_tick && !quit && frames++ < frame_limit) {
        now += FRAME_MILLISECONDS;
        session->clock.measured_ticks_per_second = DUMP_TICKS_PER_SECOND;
        take_speech(session, speech_log);
        /* the message pump: this frame's events */
        if (world->ticks == frame_tick) {
            frame_in_tick++;
        } else {
            frame_tick = world->ticks;
            frame_in_tick = 0;
        }
        scripted_input_begin_frame(&input);
        while (next_input < scenario->input_count &&
               scenario_input_due(&scenario->inputs[next_input], world->ticks, frame_in_tick)) {
            scripted_input_apply(&input, &scenario->inputs[next_input++]);
        }
        scripted_input_end_frame(&input);
        /* dump 0: the original writes it after the first frame's draw */
        if (first_frame && scenario_dumps_at(scenario, 0)) {
            interface_draw_steps(&session->interface, world);
            if (!state_dump_write(world, &sources, out)) {
                result = 1;
                break;
            }
        }
        first_frame = false;
        bool page_open = session->menu.page_count > 0 || session->menu.pending != NAV_NONE;
        while (!page_open && next_order < scenario->order_count && scenario->orders[next_order].tick <= world->ticks) {
            Order order = difftest_order(&scenario->orders[next_order++]);
            if (!orders_queue(world, &order)) fprintf(stderr, "difftest: order queue full at tick %u\n", (unsigned)world->ticks);
        }
        uint32_t ticks_before = world->ticks;
        bool menus_open = step_frame(session, &input, now, &quit);
        hold_without_window(session, &now, &quit);    /* zero-length under the instant speech */
        if (session->clear_input) {
            platform_clear_input(&input);
            session->clear_input = false;
        }
        if (world->ticks != ticks_before && scenario_dumps_at(scenario, world->ticks) &&
            !state_dump_write(world, &sources, out)) {
            result = 1;
            break;
        }
        compose_frame(buffer, session, menus_open, NULL);
        count_game_frame(session);
    }
    free(buffer);
    fclose(speech_log);
    if (result != 0) {
        fprintf(stderr, "difftest: cannot write a dump into %s\n", out);
        return result;
    }
    printf("difftest %s: %u ticks, %d orders, %d input events, %d dumps, %ld frames\n", scenario->name,
           (unsigned)world->ticks, next_order, next_input, scenario->dump_count, frames);
    return world->ticks < scenario->last_tick ? 1 : 0;
}

static int run_self_test(Session *session)
{
    World *world = &session->world;
    for (int i = 0; i < SELF_TEST_TICKS; i++) world_tick(world);
    int objects = 0, specials = 0, units = 0, buildings = 0;
    for (int s = 0; s < SIDE_COUNT; s++) {
        objects += SIDE_POOL_SIZE - world->sides[s].free_count;
        units += world->sides[s].lists[OBJECT_UNIT].count;
        buildings += world->sides[s].lists[OBJECT_BUILDING].count;
    }
    for (int i = 0; i < SPECIAL_COUNT; i++) specials += world->specials.entries[i].active ? 1 : 0;
    printf("units: %d alive, buildings: %d, player (side %d) credits %d (power %d %%), events %d, conditions %d, won %d lost %d\n",
           units, buildings, world->local_side, credits_total(&world->sides[world->local_side]), world->sides[world->local_side].power_ratio,
           world->campaign.event_count,
           world->campaign.condition_count, world->won, world->lost);
    printf("stale occupied cells: %d\n", count_stale_cells(world));
    printf("world: %d x %d, %d pre-placed objects, %d flags, %d specials, %d live objects after %d ticks\n",
           world->map.width, world->map.height, world->preplaced_count, world->flag_count, specials, objects, SELF_TEST_TICKS);
    printf("tables: %d units, %d buildings, %d bullets, %d explosions, %zu sprites, %zu texts\n",
           session->data.templates.unit_count, session->data.templates.building_count,
           session->data.templates.bullet_count, session->data.templates.explosion_count,
           session->data.sprites.count, session->data.text.count);
    return 0;
}

/* ---- saved-game slots of the menus (11.7): GameSave/S<n>.SAV campaign, P<n>.SAV skirmish ---- */

static void slot_path(const Session *session, int slot, char *out, size_t out_size)
{
    bool skirmish = menu_get_int((MenuSystem *)&session->menu, "gGameType") == GAME_TYPE_SKIRMISH;
    int written = snprintf(out, out_size, "%s/%c%d.SAV", session->save_directory, skirmish ? 'P' : 'S', slot);
    /* a save folder too long for the buffer names no file rather than a cut-off one */
    if (written < 0 || (size_t)written >= out_size) out[0] = '\0';
}

/* Whether a save file of the slot can be opened (ResFopen "r"). */
static bool slot_exists(const Session *session, int slot)
{
    char path[256];
    slot_path(session, slot, path, sizeof path);
    FILE *file = fopen(path, "rb");
    if (file == NULL) return false;
    fclose(file);
    return true;
}

static void ensure_save_directory(const Session *session)
{
#ifdef _WIN32
    _mkdir(session->save_directory);
#else
    if (mkdir(session->save_directory, 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "GameSave directory does not exist - Creating it now.\n");
    }
#endif
}

/* UISaveGame's files (0x45d178..0x45d344): a new save (`chosen` -1)
   moves every save up one slot, an old slot is removed and the newer
   saves move up into its place; the save is written to slot 0, so slot 0
   is always the newest. There is no limit on the number of saves. */
static void save_to_slot(Session *session, int chosen, const char *description)
{
    ensure_save_directory(session);
    char from[256], to[256];
    if (chosen >= 0) {
        slot_path(session, chosen, from, sizeof from);
        remove(from);
    }
    int highest = chosen;
    if (chosen < 0) {
        highest = 0;
        while (slot_exists(session, highest)) highest++;
    }
    for (int i = highest - 1; i >= 0; i--) {
        slot_path(session, i, from, sizeof from);
        slot_path(session, i + 1, to, sizeof to);
        rename(from, to);
    }
    SaveHeader header;
    memset(&header, 0, sizeof header);
    interface_save_state(&session->interface, &header);
    snprintf(header.description, sizeof header.description, "%s", description);
    snprintf(header.mission_stem, sizeof header.mission_stem, "%s", session->stem);
    header.house = (uint8_t)session->house;
    header.mission_number = (uint8_t)session->mission_number;
    slot_path(session, 0, to, sizeof to);
    save_game_write(to, &session->world, &header);
}

/* DeleteGame's files (0x45e2e8..0x45e3ec): the slot goes, every later
   file moves down one until a slot cannot be opened. */
static void delete_slot(Session *session, int chosen)
{
    char from[256], to[256];
    slot_path(session, chosen, from, sizeof from);
    remove(from);
    for (int i = chosen + 1; slot_exists(session, i); i++) {
        slot_path(session, i, from, sizeof from);
        slot_path(session, i - 1, to, sizeof to);
        rename(from, to);
    }
}

/* The mission of a save and the save itself (LoadGame 0x4299c0). */
static bool load_slot_file(Session *session, const char *path, SaveHeader header)
{
    session->house = (char)header.house;
    session->mission_number = header.mission_number;
    if (session->house) {
        if (!campaign_paths_for_stem(session->options, header.mission_stem, session)) return false;
    } else {
        session->mission_path[0] = session->map_path[0] = 0;
    }
    if (!start_mission(session)) return false;     /* the tileset and tables of the mission */
    if (!save_game_read(path, &session->world, &header)) return false;
    session->world.data = &session->data;
    /* the save restores gDifficultyLevel itself (0x429abf), so the next missions keep the saved difficulty */
    session->campaign_difficulty = session->world.difficulty;
    menu_set_int(&session->menu, "gDifficultyLevel", session->world.difficulty);
    interface_init(&session->interface, &session->world, session->world.local_side);
    session->interface.player_name = session->menu.player_name;
    hud_forget_kept(&session->kept);
    tooltip_init(&session->tooltip);
    interface_restore_state(&session->interface, &header);    /* 0x429bab, 0x429bb8..0x429bc2 */
    return true;
}

static bool load_from_slot(Session *session, int slot)
{
    char path[256];
    slot_path(session, slot, path, sizeof path);
    SaveHeader header;
    if (!save_game_read_header(path, &header)) return false;
    /* from the in-game menu (0x45da51) the back buffer and the buttons'
       drawn states carry over (hud_keep_after_menu_load) */
    HudKept *before = NULL;
    if (session->in_game) {
        before = malloc(sizeof *before);
        if (before != NULL) *before = session->kept;
    }
    bool loaded = load_slot_file(session, path, header);
    if (loaded && before != NULL) hud_keep_after_menu_load(&session->kept, before);
    free(before);
    return loaded;
}

/* ---- the mission flow driven by the menus ---- */

static void enter_game(Session *session, bool loaded)
{
    session->in_game = true;
    session->clear_input = true;    /* 0x430a64: GameLoop clears the input after the mission set-up */
    menu_close_all(&session->menu);
    session->menu.over_game = false;
    /* the mission start rebuilds the schedule from the stored speed (0x42ef6d) */
    game_clock_init(&session->clock);
    session->clock.speed_percent = menu_get_int(&session->menu, "gLimitedModelPct");
    game_clock_rebuild_schedule(&session->clock);
    session->pending_speed = 0;
    session->audio.local_house = session->world.sides[session->world.local_side].house;
    start_mission_music(session, loaded);
}

/* MENU_REQUEST_START_MISSION: a campaign stem ("a1v2"), a skirmish map name, or the globe's choice. */
static bool start_from_menu(Session *session, const MenuRequest *request)
{
    MenuSystem *menu = &session->menu;
    if (request->value == 1 || menu_get_int(menu, "gGameType") == GAME_TYPE_SKIRMISH) {
        session->house = 0;
        session->mission_path[0] = session->map_path[0] = 0;
        session->stem[0] = 0;
        Options *options = (Options *)session->options;
        options->map_name = request->text[0] ? strdup(request->text) : "2PLAY1";
        SkirmishOptions *setup = &session->skirmish;
        setup->starting_units = menu_get_int(menu, "gNetUnitCount");
        setup->tech_level = menu_get_int(menu, "gNetTechLevel");
        setup->credits = menu_get_int(menu, "gNetStartingCredits");
        setup->opponents = menu_get_int(menu, "gNetAIPlayers");
        setup->player_house = menu_get_int(menu, "gNetPlayerSide");
        setup->player_colour = menu_get_int(menu, "gNetPlayerColour");
        setup->difficulty = menu_get_int(menu, "gDifficultyLevel");
        setup->crates = menu_get_int(menu, "gNetCrates") != 0;
        setup->worms = menu_get_int(menu, "gNetWorms");
    } else {
        char stem[16];
        if (request->text[0]) {
            text_copy(stem, sizeof stem, request->text);
        } else {
            snprintf(stem, sizeof stem, "%c%dV1", "AHO"[menu_get_int(menu, "gSideId") % 3], menu_get_int(menu, "gMissionNumber"));
        }
        for (char *p = stem; *p; p++) *p = (char)toupper((unsigned char)*p);
        /* LoadMission 0x45d7a5: the mission number is atoi(name + 1) as a
           byte; the first letter A / H / O sets gSideId, any other keeps it */
        session->mission_number = (uint8_t)atoi(stem + 1);
        bool known_house = stem[0] == 'A' || stem[0] == 'H' || stem[0] == 'O';
        session->house = known_house ? stem[0] : "AHO"[menu_get_int(menu, "gSideId") % 3];
        session->campaign_difficulty = menu_get_int(menu, "gDifficultyLevel");    /* chosen on the DIFFICULTY page */
        menu_set_int(menu, "gSideId", house_index(session->house));
        menu_set_int(menu, "gMissionNumber", session->mission_number);
        if (!campaign_paths_for_stem(session->options, stem, session)) {
            fprintf(stderr, "no mission %s (pass --missions <MISSIONS directory>)\n", stem);
            return false;
        }
    }
    if (!start_mission(session)) return false;
    enter_game(session, false);
    return true;
}

/* The GameLoop epilogue with gGameState 1 (0x432219..0x43227c): every
   page closes and ABORTING shows for one frame, then closes too. Pages a
   page over the game had already opened are lost with it; a navigation
   queued with no page open survives (ABORTING does not run navigations,
   0x41dca8) and the menu loop carries it out on entry (0x42a625). */
static void leave_game(Session *session)
{
    MenuSystem *menu = &session->menu;
    session->in_game = false;
    audio_stop_music(&session->audio);            /* the game ends (0x431edd) */
    audio_reset_voice_queues(&session->audio);    /* 0x431ef1 */
    audio_set_game(&session->audio, false, session->audio.campaign, false);
    menu_close_all(menu);
    menu->over_game = false;
    menu_open(menu, "ABORTING");
    session->aborting_shown = true;
}

static void open_start_pages(Session *session);

/* The frame after ABORTING: the menu loop starts (0x42a5e3). With no
   navigation pending it opens the start-up film page again. */
static void enter_menu_loop(Session *session)
{
    MenuSystem *menu = &session->menu;
    session->aborting_shown = false;
    session->clear_input = true;    /* 0x42a4dc: MenuState clears the input */
    menu_close_all(menu);
    if (menu->pending == NAV_NONE) open_start_pages(session);
}

/* gGameState turned 2 in the menus (0x42a6b8..0x42a790): every page closes
   and LOADING shows with its transition; the start runs on the first frame
   after the transition has ended and the page has been drawn. */
static void show_loading_page(Session *session, const MenuRequest *request)
{
    MenuSystem *menu = &session->menu;
    menu_close_all(menu);
    menu_open(menu, "LOADING");
    session->deferred_start = *request;
    session->start_deferred = true;
}

/* The statistics of the finished mission for the next score page (gathered
   by 0x426d80 when the page opens in the original; the world is gone then
   in the port, so they are taken here). */
static void prepare_score(Session *session)
{
    const World *world = &session->world;
    ScoreStats stats;
    memset(&stats, 0, sizeof stats);
    stats.local_side = world->local_side;
    stats.house = world->sides[world->local_side].house % 3;
    stats.mission_number = session->mission_number;
    stats.lost = world->lost;
    stats.campaign = session->house != 0;
    stats.multiplier = session->house ? session->data.campaign[house_index(session->house) * 10 + session->mission_number].score_multiplier : 1.0f;
    for (int s = 0; s < SIDE_COUNT; s++) {
        const Side *side = &world->sides[s];
        ScoreRecord *record = &stats.records[s];
        record->active = side->active;
        record->house = side->house;
        record->colour = side->colour;
        record->computer = world->opponents[s].active;
        record->place = world->campaign.elimination_order[s];
        record->relation = world->diplomacy[world->local_side][s];
        record->units_lost = side->units_lost;
        record->buildings_lost = side->buildings_lost;
        record->spice_harvested = side->spice_harvested;
        record->units_destroyed = side->enemy_units_destroyed;
        record->buildings_destroyed = side->enemy_buildings_destroyed;
    }
    score_prepare(&session->menu, &stats);
}

/* The wait after the mission's end is over (GameLoop 0x431b37..0x431e2b):
   - a campaign win advances gMissionNumber and shows the score; the win of
     mission 9 sets it to 10 and plays the house's end film first
     (MVE_<HOUSE>_END, whose page jumps to SCORE);
   - a campaign loss sets byte 0x510410 and plays the lose film (MVE_LOSE,
     whose page jumps to LOADMISSION: back to the globe, no score);
   - a skirmish win shows the score; a skirmish loss asks REPLAY_MISSION
     over the stopped game (Yes restarts, No goes to the score).
   The navigation runs through QuitAndJumpToMenu (0xe1), which stacks the
   pages under the target. */
static void finish_mission(Session *session)
{
    MenuSystem *menu = &session->menu;
    const World *world = &session->world;
    bool campaign = session->house != 0;
    prepare_score(session);
    if (!campaign && world->lost) {
        /* 0x431ded: only when REPLAY_MISSION is not already the top page */
        MenuPage *top = menu_top(menu);
        if (top != NULL && strcmp(top->name, "REPLAY_MISSION") == 0) return;
        menu_close_all(menu);              /* 0x459dd0: close every page, open the question */
        menu->over_game = true;
        menu_open(menu, "REPLAY_MISSION");
        return;
    }
    menu_set_int(menu, "gGameState", GAME_STATE_BRIEFING);
    if (campaign && world->lost) {
        menu->mission_failed = true;       /* 0x431c31 */
        menu_navigate(menu, NAV_QUIT_AND_JUMP, "MVE_LOSE", NULL, 0);
    } else if (campaign && session->mission_number == LAST_MISSION) {
        static const char *const END_FILMS[3] = {"MVE_ATREIDES_END", "MVE_HARKONNEN_END", "MVE_ORDOS_END"};
        menu_set_int(menu, "gMissionNumber", LAST_MISSION + 1);
        menu_navigate(menu, NAV_QUIT_AND_JUMP, END_FILMS[house_index(session->house)], NULL, 0);
    } else {
        if (campaign) menu_set_int(menu, "gMissionNumber", session->mission_number + 1);
        menu_navigate(menu, NAV_QUIT_AND_JUMP, "SCORE", NULL, 0);
    }
    leave_game(session);
}

/* Apply the option variables the menus drive (11.3). A new game speed
   (SetGameSpeed 0x4438a0) goes out as an order and takes effect when the
   order runs, the order latency later (0x444d2b); in the menus it waits
   for the next mission start. */
static void apply_options(Session *session)
{
    MenuSystem *menu = &session->menu;
    session->audio.sfx_volume = menu_get_int(menu, "gSFXVolume");
    session->audio.music_volume = menu_get_int(menu, "gCDVolume");
    int speed = menu_get_int(menu, "gLimitedModelPct");
    bool changed = speed != (session->pending_speed != 0 ? session->pending_speed : session->clock.speed_percent);
    if (session->in_game && changed) {
        session->pending_speed = speed;
        session->pending_speed_tick = session->world.ticks + (uint32_t)session->world.order_latency;
    }
}

/* The speed order runs with the model's orders of its tick. */
static void run_speed_order(Session *session)
{
    if (session->pending_speed == 0 || session->world.ticks < session->pending_speed_tick) return;
    session->clock.speed_percent = session->pending_speed;
    session->pending_speed = 0;
    game_clock_rebuild_schedule(&session->clock);
}

/* ---- the original's busy-wait holds (owner's decision 25) ----

   Three places of the original spin in a loop that only calls UpdateSpeech
   or GetTickCount: GameLoop's drain of the outcome voice (0x431a37..,
   0x431c38..), the score's finishing count inside a phase pause (0x427cf2)
   and the globe's speech waits (0x414879, 0x41495f, 0x414a3f, 0x414a00).
   Meanwhile nothing else runs: no model tick, no frame drawn (the screen
   keeps the last presented one), no message pumped (input waits in the
   queue), no music buffer handed over, no second timer. The port holds
   the same way. The window loop keeps presenting the held frame and pumps
   the window events without reading them, so the window stays alive and
   the input arrives after the hold, as the queued messages do. */

/* A busy-wait loop holds the program. */
static bool holding(const Session *session)
{
    return session->outcome_drain != SPEECH_DRAIN_IDLE || session->menu.hold != MENU_HOLD_NONE;
}

/* After a model tick: the tick that queued S_MISSIONWON / S_MISSIONFAILED
   (campaign and skirmish, the game types 0 and 1 of 0x431a05 / 0x431c09)
   starts the drain right there, inside GameLoop's tick. */
static void begin_outcome_drain(Session *session, bool announced_before)
{
    if (announced_before || !session->world.campaign.outcome_announced) return;
    audio_begin_speech_drain(&session->audio, &session->outcome_drain);
}

static bool handle_requests(Session *session, bool *quit);

/* One pass of the held loop at `now`; the speech mixed since the last
   pass has played. The requests the pass made are carried out at once, as
   the original makes its calls inside the loop (the score's PlaySpeech
   per count step); when the loop ends, the rest of the interrupted page
   update has run too (the globe's voice). Returns true while the program
   is still held. */
static bool continue_hold(Session *session, unsigned now, bool *quit)
{
    Audio *audio = &session->audio;
    MenuSystem *menu = &session->menu;
    if (session->outcome_drain != SPEECH_DRAIN_IDLE) return audio_continue_speech_drain(audio, &session->outcome_drain);
    /* the globe's loops are `while (gSpeechPlaying) UpdateSpeech();` */
    if (menu->hold == MENU_HOLD_GLOBE_SPEECH && audio_wait_for_speech(audio)) return true;
    bool held = menu_continue_hold(menu, now, audio->speech_playing);
    handle_requests(session, quit);
    return held;
}

/* A hold outside the window loop (the rig's harnesses): its passes one
   frame apart, each after a frame's worth of mixing, until it ends. Under
   the rig's instant speech the speech holds end in their first pass, as
   the original's do under the rig's hook (no game time passes either
   way). */
static void hold_without_window(Session *session, unsigned *now, bool *quit)
{
    static int16_t mix[2 * (AUDIO_RATE * FRAME_MILLISECONDS / 1000 + 1)];
    while (holding(session)) {
        *now += FRAME_MILLISECONDS;
        audio_mix(&session->audio, mix, AUDIO_RATE * FRAME_MILLISECONDS / 1000);
        continue_hold(session, *now, quit);
    }
}

/* The pointer above the open pages: the one the page asks for (0x7941d0,
   the globe's attack cursor over an offered region). The menu loop shows
   it only while the menus take input (0x42a62a, 0x47addc -> 0x459640);
   GameLoop, which runs while a world is up and draws the pages above it,
   always shows it (0x4312dc). Returns whether it is shown;
   hud_draw_pointer counts the call either way (0x40b388). */
static bool step_menu_cursor(Session *session)
{
    MenuSystem *menu = &session->menu;
    bool shown = menu_pointer_shown(menu, session->in_game);
    session->interface.cursor_id = menu->cursor_id;
    return shown;
}

/* PlayHouseSpeech (0x458840) of a menu page: the local house's S_, H_ or
   O_ variant of `key`, queued as a unique voice. */
static void play_house_voice(Session *session, const char *key)
{
    audio_house_voice(&session->audio, key, true, 0, 0);
}

/* Carry out a start or load request: on failure the menus come back. */
static void run_deferred_start(Session *session, const MenuRequest *request)
{
    MenuSystem *menu = &session->menu;
    if (request->type == MENU_REQUEST_START_MISSION) {
        if (!start_from_menu(session, request)) {
            menu_set_int(menu, "gGameState", GAME_STATE_BRIEFING);
            if (menu->page_count == 0) menu_open(menu, "MAINMENU");
        }
        return;
    }
    if (load_from_slot(session, request->value)) {
        enter_game(session, true);
        if (request->text[0] != 0) play_house_voice(session, request->text);    /* loaded in a mission (0x45da36) */
    } else {
        menu_set_int(menu, "gGameState", GAME_STATE_BRIEFING);
        if (menu->page_count == 0) menu_open(menu, "MAINMENU");
    }
}

static bool handle_requests(Session *session, bool *quit)
{
    MenuSystem *menu = &session->menu;
    MenuRequest requests[MENU_REQUESTS];
    int count = menu_take_requests(menu, requests, MENU_REQUESTS);
    for (int i = 0; i < count; i++) {
        const MenuRequest *request = &requests[i];
        switch (request->type) {
        case MENU_REQUEST_QUIT:
            *quit = true;
            break;
        case MENU_REQUEST_START_MISSION:
            show_loading_page(session, request);
            break;
        case MENU_REQUEST_LOAD_SLOT:
            if (session->in_game) run_deferred_start(session, request);    /* in game a save loads at once */
            else show_loading_page(session, request);
            break;
        case MENU_REQUEST_SAVE_SLOT:
            if (session->in_game) save_to_slot(session, request->value, request->text);
            break;
        case MENU_REQUEST_DELETE_SLOT:
            delete_slot(session, request->value);
            break;
        case MENU_REQUEST_RESTART:
            if (session->in_game && start_mission(session)) enter_game(session, false);
            break;
        case MENU_REQUEST_ABORT:
            if (session->in_game) leave_game(session);
            break;
        case MENU_REQUEST_RESUME:
            break;
        case MENU_REQUEST_MOVIE:
            start_movie(session, request->text);
            break;
        case MENU_REQUEST_MUSIC:
            /* the page stack (0x45b346 ..): PlayMusicFile, the current track name unchanged */
            audio_play_music_file(&session->audio, request->text);
            break;
        case MENU_REQUEST_PLAY_TRACK:
            /* PlayCDTrack 0x45e610: PlayMusic directly (no game-type test,
               volume 0x40), then the name becomes the current track */
            audio_play_music(&session->audio, request->text);
            audio_set_track(&session->audio, request->text);
            break;
        case MENU_REQUEST_STOP_TRACK:
            audio_stop_music(&session->audio);    /* StopCDTrack 0x45e5d0 */
            audio_set_track(&session->audio, "");
            break;
        case MENU_REQUEST_HOUSE_VOICE:
            play_house_voice(session, request->text);
            break;
        case MENU_REQUEST_VOICE:
            audio_queue_voice(&session->audio, audio_sound_id(&session->audio, request->text), false, 0, 0);
            if (request->value == 1) audio_update_speech(&session->audio);    /* the globe's 0x4149f4 */
            break;
        case MENU_REQUEST_SAMPLE:
            audio_play_ui_sample(&session->audio, request->text);    /* PlayUISample 0x45e450 */
            break;
        default:
            break;
        }
    }
    return true;
}

/* ---- movies (PlayMovie 0x4421c0) ---- */

/* Open <MOVIES>/<stem>.vqa; without the file the page goes on at once. */
static void start_movie(Session *session, const char *stem)
{
    const char *directory = session->options->movies_directory;
    char name[64], path[1200];
    snprintf(name, sizeof name, "%s.vqa", stem);
    if (stem[0] == 0 || directory == NULL || !file_find_nocase(directory, name, path, sizeof path) ||
        !vqa_open(path, &session->movie)) {
        menu_movie_finished(&session->menu);
        return;
    }
    session->movie_picture = calloc((size_t)session->movie.width * (size_t)session->movie.height, sizeof *session->movie_picture);
    if (session->movie_picture == NULL) {
        vqa_close(&session->movie);
        menu_movie_finished(&session->menu);
        return;
    }
    audio_shutdown_for_movie(&session->audio);     /* the film brings its own sound */
    session->movie_playing = true;
    session->movie_decoded = 0;
    session->movie_shown = 0;
    session->movie_samples_pushed = 0;
    session->movie_clock_ms = platform_ticks_ms();
}

static void stop_movie(Session *session)
{
    vqa_close(&session->movie);
    free(session->movie_picture);
    session->movie_picture = NULL;
    audio_restart_after_movie(&session->audio);
    session->movie_playing = false;
    menu_movie_finished(&session->menu);
}

/* The movie clock in 1/60 s (GetClock 0x4aa360). With sound it is the
   film's sound played so far (SoundClock 0x401000: the driver's played
   bytes), so the picture waits for the sound; without sound it is the wall
   time since `movie_clock_ms`. */
static long movie_clock(const Session *session, Platform *platform, bool with_sound)
{
    if (with_sound) return vqa_sound_clock(session->movie_samples_pushed - platform_audio_queued_frames(platform), session->movie.audio_rate);
    return (long)(platform_ticks_ms() - session->movie_clock_ms) * 60 / 1000;
}

/* One pass of the frame loop (VQAClass_Play 0x489e00 -> PlayStep 0x4a3fa0
   mode 1): Escape ends the film (g_79403b; no other key is read); one
   frame is read ahead with its sound (LoadFrame 0x4a4ba0); the frame after
   the last shown one is presented once the clock reaches
   `frame * 60 / fps` (FrameTiming 0x4a82a0). A late frame is still shown,
   one per pass: no frame is dropped; without sound the clock is pulled back
   to the late frame instead. After the last frame the film ends (-2). */
static void play_movie(Session *session, Platform *platform, const InputState *input, bool sound)
{
    if (input->pressed[KEY_ESCAPE]) {
        stop_movie(session);
        return;
    }
    VqaMovie *movie = &session->movie;
    bool with_sound = sound && movie->audio_rate > 0;
    if (session->movie_decoded == session->movie_shown) {
        if (!vqa_next_frame(movie)) {
            stop_movie(session);
            return;
        }
        session->movie_decoded++;
        if (with_sound && movie->audio_samples > 0) {
            static int16_t stereo[2 * 8192];
            int count = movie->audio_samples < 8192 ? movie->audio_samples : 8192;
            for (int i = 0; i < count; i++) stereo[i * 2] = stereo[i * 2 + 1] = movie->audio[i];
            platform_audio_push(platform, stereo, count);
            session->movie_samples_pushed += count;
        }
    }
    long due = vqa_frame_due(session->movie_shown, movie->fps);
    long now = movie_clock(session, platform, with_sound);
    if (session->movie_decoded > session->movie_shown && now >= due) {
        if (!with_sound && now > vqa_frame_due(session->movie_shown + 1, movie->fps)) {
            session->movie_clock_ms = platform_ticks_ms() - (unsigned)(due * 1000 / 60);    /* pulled back */
        }
        memcpy(session->movie_picture, movie->pixels, (size_t)movie->width * (size_t)movie->height * sizeof *movie->pixels);
        session->movie_shown++;
    }
    platform_present_rgb15(platform, session->movie_picture, movie->width, movie->height);
}

/* Start-up (the menu loop 0x42a5f2): the introduction MVE_INTRO1 on the
   first run (it leads to the house choice; the first-run flag of
   dune2000.cfg is cleared), the title film MVE_INTRO3 afterwards; both
   end at the main menu. Without the films the main menu opens at once. */
static void open_start_pages(Session *session)
{
    MenuSystem *menu = &session->menu;
    if (session->options->movies_directory == NULL) {
        menu_open(menu, "MAINMENU");
        return;
    }
    if (session->config.first_run) {
        session->config.first_run = 0;
        menu_open(menu, "MVE_INTRO1");
    } else {
        menu_open(menu, "MVE_INTRO3");
    }
}

/* SaveConfig (0x461110) from the CUIManager destructor (0x459b00) at exit. */
static void save_config(Session *session)
{
    config_from_menu(&session->config, &session->menu);
    if (!config_write(session->config_path, &session->config)) {
        fprintf(stderr, "cannot write %s\n", session->config_path);
    }
}

/* The interface pass's speech calls, in the order the original makes
   them: sample keys and ids through the voice queue (PlaySpeech 0x458760),
   house voices through audio_announce (0x458840) and unit responses over
   the units selected at the call (PlayUnitResponse 0x4874a0). Each
   request is played once. */
static void play_interface_speech(Session *session)
{
    static uint16_t units[SIDE_POOL_SIZE];
    Interface *interface = &session->interface;
    for (int i = 0; i < interface->speech_count; i++) {
        const SpeechRequest *request = &interface->speech[i];
        switch (request->kind) {
        case SPEECH_SAMPLE_KEY:
            audio_queue_voice(&session->audio, audio_sound_id(&session->audio, request->key), false, 0, 0);
            break;
        case SPEECH_SAMPLE_ID:
            audio_queue_voice(&session->audio, request->sample, false, 0, 0);
            break;
        case SPEECH_HOUSE:
            audio_announce(&session->audio, request->message);
            break;
        case SPEECH_UNIT_RESPONSE: {
            int count = interface_response_units(request, units, SIDE_POOL_SIZE);
            audio_unit_response(&session->audio, &session->world, units, count, request->confirm);
            break;
        }
        default:
            break;
        }
    }
    interface->speech_count = 0;
}

/* One frame of the loop's logic, without drawing, sound or the film:
   a deferred start or the frame after ABORTING, then the menus with
   their requests, or the game's interface and tick. Returns whether
   menu pages were open (they are drawn over the frame). */
static bool step_frame(Session *session, const InputState *input, unsigned now, bool *quit)
{
    MenuSystem *menu = &session->menu;
    /* 0x42a705: the LOADING page stays until its transition has ended */
    if (session->start_deferred && !menu->transition.active) {
        session->start_deferred = false;
        menu_close_all(menu);
        run_deferred_start(session, &session->deferred_start);
    } else if (session->aborting_shown) {
        enter_menu_loop(session);
    }
    bool menus_open = menu->page_count > 0 || menu->pending != NAV_NONE;
    if (menus_open) {
        menu->speech_playing = session->audio.speech_playing;    /* gSpeechPlaying_78e16c */
        menu_update(menu, input, now);
        apply_options(session);
        handle_requests(session, quit);
        session->interface.hover_x = input->mouse_x;
        session->interface.hover_y = input->mouse_y;
        tooltip_hide(&session->tooltip);
    } else if (session->in_game) {
        /* GameLoop updates the pages on every frame, none open or not
           (0x43105c): the transition step gives the menus' input back */
        menu_step_transition(menu, now);
        interface_update(&session->interface, &session->world, input, session->hud.ui);
        /* HandleGameLoopEvents' PlaySpeech calls happen before the tick */
        play_speech_now(session);
        const TooltipSources sources = {session->hud.ui, &session->attributes, &session->data.text, &session->font,
                                        session->data.font_map};
        tooltip_update(&session->tooltip, &session->interface, &session->world, &sources);
        if (session->interface.menu_requested) {
            /* ESC opens the in-game menu above the paused game (11.4) */
            session->interface.menu_requested = false;
            menu->over_game = true;
            menu->pressed_outside = false;    /* the options button's press clears 0x790068 */
            /* 0x4315e1: the skirmish has its own page (no Briefing, the multiplayer options) */
            bool skirmish = menu_get_int(menu, "gGameType") == GAME_TYPE_SKIRMISH;
            menu_open(menu, skirmish ? "INGAME_SKIRMISH" : "INGAME");
        } else if (session->interface.continue_requested) {
            session->interface.continue_requested = false;
            finish_mission(session);
        } else if (game_clock_should_tick(&session->clock)) {
            session->world.measured_ticks_per_second = (uint16_t)session->clock.measured_ticks_per_second;
            bool announced = session->world.campaign.outcome_announced;
            world_tick(&session->world);
            session->clock.game_ticks = session->world.ticks;
            run_speed_order(session);
            /* the tick's sound calls (message voices, effects, other
               voices) in the tick itself, as the original makes them */
            play_tick_sounds(session);
            begin_outcome_drain(session, announced);
        }
    } else {
        *quit = true;    /* nothing to show */
    }
    return menus_open;
}

/* The page stack's music (OpenPage 0x45b88b, ClosePage 0x45b2e2,
   CloseTopPageOrQuit 0x45b4c7): whenever the top page changes, MAINMENU
   starts options.aud and a page whose name starts with SCORE starts
   score.aud (PlayMusicFile, so from the start each time); any other page
   in the menu state stops the music (StopMusicIfOn 0x4590c0). */
static void follow_page_music(Session *session)
{
    MenuPage *top = menu_top(&session->menu);
    const char *name = top != NULL ? top->name : "";
    if (strcmp(name, session->music_page) == 0) return;
    text_copy(session->music_page, sizeof session->music_page, name);
    if (top == NULL) return;
    if (strcmp(name, "MAINMENU") == 0) {
        audio_play_music_file(&session->audio, "options");
    } else if (strncmp(name, "SCORE", 5) == 0) {
        audio_play_music_file(&session->audio, "score");
    } else if (!session->in_game) {
        audio_stop_music(&session->audio);
    }
}

/* GameLoop's frame count for the tick pacing (word 0x6b23a0): a frame
   with a menu page over the game clears it (0x430dbb), a frame that draws
   the game view counts (0x430e2e); the menu loop counts nothing, so the
   second's hand-over (0x443880) then ignores the zero. */
static void count_game_frame(Session *session)
{
    if (!session->in_game) return;
    if (session->menu.page_count > 0) {
        session->clock.frames_this_second = 0;
        return;
    }
    game_clock_frame_drawn(&session->clock);
}

/* Draw one frame of the loop into `buffer`: the world (or black) in the
   game's or the menus' colours, the pages above it and the pointer, then
   the screen shake. Returns the palette the frame is shown with; when
   `pointer_shown` is not NULL it receives whether the pointer was drawn.
   The window loop and the headless self-tests share it, so the tests walk
   the same draw path (the page transitions start in menu_draw). */
static const Palette *compose_frame(Framebuffer *buffer, Session *session, bool menus_open, bool *pointer_shown)
{
    MenuSystem *menu = &session->menu;
    /* the game palette while a world is shown, the menus colour table otherwise */
    bool game_shown = session->in_game && (menu->page_count == 0 || menu->over_game);
    const Palette *shown = game_shown ? &session->game_palette : &menu->palette;
    begin_frame(buffer, session, shown, game_shown);
    bool pointer = session->in_game && !menus_open;
    if (session->in_game) draw_frame(buffer, session, !menus_open);
    else framebuffer_clear(buffer, 0);
    if (menus_open) {
        menu_draw(menu, buffer);
        pointer = step_menu_cursor(session);
        hud_draw_pointer(buffer, &session->pointer, session->interface.cursor_id, session->interface.hover_x,
                         session->interface.hover_y, &session->data, &session->hud, pointer);
    }
    if (session->in_game) framebuffer_shift_rows(buffer, session->world.shake_offset);
    if (pointer_shown != NULL) *pointer_shown = pointer;
    return shown;
}

/* The sound calls at the start of a frame: gGameState 2 while a mission
   runs; GameLoop re-applies a changed gCDVolume (0x430d73), then
   UpdateMusic and UpdateSpeech run every frame (0x430d98, 0x430dcf; the
   menu frame 0x47adce); UpdatePages asks NextMusicTrack (0x469870). The
   window loop and the headless loop share it; a hold skips it, as the
   original's busy-wait loops call nothing of it. */
static void frame_sound_step(Session *session)
{
    audio_set_game(&session->audio, session->in_game, session->audio.campaign, session->in_game);
    if (session->in_game && session->audio.music_volume != session->applied_music_volume) {
        audio_set_music_volume(&session->audio, session->audio.music_volume);
        session->applied_music_volume = session->audio.music_volume;
    }
    if (!session->movie_playing) {
        audio_frame(&session->audio);
        audio_next_track(&session->audio, &session->world.rng, session->world.local_side);
    }
}

/* The sound output of the window loop: Miles's mixer, which plays on
   during the holds too. With a device about a tenth of a second stays
   queued; without one the mix runs at the wall clock's pace into nothing,
   so speech still ends after its length and no hold waits forever. */
typedef struct SoundOutput {
    Platform *platform;
    bool device;                /* platform_audio_open succeeded */
    int16_t *mix;               /* AUDIO_RATE stereo frames */
    unsigned silent_mixed_ms;   /* without a device: the time mixed up to */
} SoundOutput;

static void feed_sound(Session *session, SoundOutput *output)
{
    int frames;
    if (output->device) {
        frames = AUDIO_RATE / 10 - platform_audio_queued_frames(output->platform);
    } else {
        unsigned now = platform_ticks_ms();
        unsigned elapsed = now - output->silent_mixed_ms;
        output->silent_mixed_ms = now;
        frames = elapsed >= 1000 ? AUDIO_RATE : (int)(elapsed * AUDIO_RATE / 1000);
    }
    if (frames <= 0) return;
    audio_mix(&session->audio, output->mix, frames);
    if (output->device) platform_audio_push(output->platform, output->mix, frames);
}

/* The frame on screen, kept for presenting it again during a hold. */
typedef struct ShownFrame {
    bool valid;
    Palette palette;            /* the colours it was shown with (8-bit frames) */
} ShownFrame;

static void present_frame(Platform *platform, const Framebuffer *buffer, const Palette *palette, ShownFrame *shown)
{
    if (buffer->true_colour) platform_present_rgb15(platform, buffer->rgb, SCREEN_WIDTH, SCREEN_HEIGHT);
    else platform_present(platform, buffer, palette);
    shown->palette = *palette;
    shown->valid = true;
}

/* During a hold the original shows the frame it presented last; the port
   presents it again (the buffer is not drawn into until the hold ends) so
   the window keeps its picture whatever the system does with it. */
static void present_held_frame(Platform *platform, const Framebuffer *buffer, const ShownFrame *shown)
{
    if (!shown->valid) return;
    if (buffer->true_colour) platform_present_rgb15(platform, buffer->rgb, SCREEN_WIDTH, SCREEN_HEIGHT);
    else platform_present(platform, buffer, &shown->palette);
}

static int run_game(Session *session)
{
    Platform *platform = platform_create("Dune 2000", 2);
    if (platform == NULL) return 1;
    Framebuffer *buffer = calloc(1, sizeof *buffer);
    SoundOutput sound = {platform, platform_audio_open(platform), calloc(AUDIO_RATE * 2, sizeof(int16_t)), platform_ticks_ms()};
    MenuSystem *menu = &session->menu;
    game_clock_init(&session->clock);
    if (session->in_game) start_mission_music(session, false);
    else open_start_pages(session);
    InputState input = {0};
    unsigned second_start = platform_ticks_ms();
    bool quit = false;
    bool menus_open = false;
    ShownFrame shown = {0};

    unsigned frame_start = platform_ticks_ms();
    while (!input.quit && !quit) {
        unsigned elapsed = platform_ticks_ms() - frame_start;
        if (elapsed < FRAME_MILLISECONDS) platform_sleep_ms(FRAME_MILLISECONDS - elapsed);
        frame_start = platform_ticks_ms();
        unsigned now;
        if (holding(session)) {
            /* inside a busy-wait loop: the window events are pumped but
               stay queued for the poll after the hold */
            platform_pump_events(platform);
            now = platform_ticks_ms();
            if (continue_hold(session, now, &quit)) {
                present_held_frame(platform, buffer, &shown);
                feed_sound(session, &sound);
                continue;
            }
            /* the loop has ended: the frame it interrupted goes on to its draw */
        } else {
            platform_poll(platform, &input);
            frame_sound_step(session);
            now = platform_ticks_ms();
            if (session->movie_playing) {
                play_movie(session, platform, &input, sound.device);
                continue;
            }
            menus_open = step_frame(session, &input, now, &quit);
            follow_page_music(session);
            if (session->clear_input) {
                platform_clear_input(&input);
                session->clear_input = false;
            }
            if (holding(session)) {
                present_held_frame(platform, buffer, &shown);
                feed_sound(session, &sound);
                continue;
            }
        }
        const Palette *palette = compose_frame(buffer, session, menus_open, NULL);
        present_frame(platform, buffer, palette, &shown);
        menu_remember_screen(menu, buffer);
        count_game_frame(session);
        feed_sound(session, &sound);
        if (now - second_start >= 1000) {
            game_clock_second_elapsed(&session->clock);
            second_start = now;
        }
    }
    save_config(session);
    free(sound.mix);
    free(buffer);
    platform_destroy(platform);
    return 0;
}

/* ---- the headless loop (--self-test-skirmish, --self-test-ingame-menu) ---- */

#define SKIRMISH_TEST_FRAMES 1800    /* half a minute of frames after the start */
/* Idle frames before each check or click: longer than a fade (two halves
   of 10 steps, one per 12 ms or more) plus the 10 checks 0x459610 refuses
   after the input comes back. */
#define SETTLE_FRAMES 40
#define SELF_TEST_SAVE_DIRECTORY "SelfTestSave"    /* the in-game menu walk saves here, never in GameSave */
#define HEADLESS_FRAME_SAMPLES (AUDIO_RATE * FRAME_MILLISECONDS / 1000)    /* the sound of one frame */

/* The window loop without a window: the same step_frame and compose_frame
   as run_game, drawn into an off-screen buffer that is "shown" by keeping
   it for the next page transition. `input` holds this frame's events; the
   one-frame latches clear after each frame, the pointer stays put. */
typedef struct HeadlessLoop {
    Session *session;
    Framebuffer *buffer;
    InputState input;
    unsigned now;
    int frame_count;
    bool pointer_shown;    /* the last frame drew the pointer */
    bool menus_open;       /* the frame a hold interrupted had pages open */
} HeadlessLoop;

/* One frame's time of sound played into nothing, as the window loop's
   device takes it: speech and music move on at the pace of the loop's
   clock, so a hold waiting for speech lasts as many passes as the speech
   lasts frames. */
static void headless_mix(Session *session)
{
    static int16_t mix[2 * HEADLESS_FRAME_SAMPLES];
    audio_mix(&session->audio, mix, HEADLESS_FRAME_SAMPLES);
}

/* One frame, or one pass of a hold (the input stays for the frame after
   it, as queued messages do). Returns false when the loop would end. */
static bool headless_frame(HeadlessLoop *loop)
{
    Session *session = loop->session;
    bool quit = false;
    loop->now += FRAME_MILLISECONDS;
    if (holding(session)) {
        bool held = continue_hold(session, loop->now, &quit);
        headless_mix(session);
        if (held) return !quit;
        /* the loop has ended: the frame it interrupted goes on to its draw */
    } else {
        frame_sound_step(session);
        loop->menus_open = step_frame(session, &loop->input, loop->now, &quit);
        if (session->clear_input) {
            platform_clear_input(&loop->input);
            session->clear_input = false;
        }
        if (holding(session)) {
            headless_mix(session);
            return !quit;
        }
    }
    compose_frame(loop->buffer, session, loop->menus_open, &loop->pointer_shown);
    menu_remember_screen(&session->menu, loop->buffer);
    count_game_frame(session);
    headless_mix(session);
    if (++loop->frame_count % 60 == 0) game_clock_second_elapsed(&session->clock);
    int x = loop->input.mouse_x, y = loop->input.mouse_y;
    memset(&loop->input, 0, sizeof loop->input);
    loop->input.mouse_x = x;
    loop->input.mouse_y = y;
    return !quit;
}

static bool headless_idle(HeadlessLoop *loop, int frames)
{
    for (int i = 0; i < frames; i++) {
        if (!headless_frame(loop)) return false;
    }
    return true;
}

/* Idle frames with the pointer at (x, y), then a press and a release there. */
static bool headless_click(HeadlessLoop *loop, int x, int y)
{
    loop->input.mouse_x = x;
    loop->input.mouse_y = y;
    if (!headless_idle(loop, SETTLE_FRAMES)) return false;
    loop->input.left_pressed = loop->input.left_held = true;
    loop->input.left_press_x = x;
    loop->input.left_press_y = y;
    if (!headless_frame(loop)) return false;
    loop->input.left_released = true;
    loop->input.left_release_x = x;
    loop->input.left_release_y = y;
    if (!headless_frame(loop)) return false;
    return headless_frame(loop);
}

/* Click the centre of a widget of the top page; false when the page has
   no such widget or the loop ends. */
static bool headless_click_widget(HeadlessLoop *loop, const char *name, MenuWidgetType type)
{
    MenuPage *page = menu_top(&loop->session->menu);
    MenuWidget *widget = page != NULL ? menu_find_widget_of_type(page, name, type) : NULL;
    if (widget == NULL) return false;
    return headless_click(loop, widget->x + widget->width / 2, widget->y + widget->height / 2);
}

static bool headless_click_button(HeadlessLoop *loop, const char *name)
{
    return headless_click_widget(loop, name, WIDGET_BUTTON);
}

/* Click the first row of a list box of the top page. */
static bool headless_click_first_row(HeadlessLoop *loop, const char *name)
{
    MenuPage *page = menu_top(&loop->session->menu);
    MenuWidget *list = page != NULL ? menu_find_widget_of_type(page, name, WIDGET_LISTBOX) : NULL;
    if (list == NULL) return false;
    return headless_click(loop, list->x + 20, list->y + 3);
}

/* A key going down for one frame, then one more frame. */
static bool headless_key(HeadlessLoop *loop, int key)
{
    if (!headless_idle(loop, SETTLE_FRAMES)) return false;
    loop->input.pressed[key] = loop->input.held[key] = true;
    if (!headless_frame(loop)) return false;
    return headless_frame(loop);
}

/* Characters typed in one frame (the focused edit box takes them). */
static bool headless_type(HeadlessLoop *loop, const char *text)
{
    text_copy(loop->input.text, sizeof loop->input.text, text);
    return headless_frame(loop);
}

/* The skirmish as a player starts it: the main menu's "Multiplayer Game",
   "Practice" on MULTIPLAYERTYPE, the SKIRMISH page, the first map of the
   list and Start. `name_shown` receives the name edit box's text. False
   when a page or widget is missing. */
static bool headless_start_skirmish(HeadlessLoop *loop, char *name_shown, size_t name_size)
{
    MenuSystem *menu = &loop->session->menu;
    menu_open(menu, "MAINMENU");
    /* StartGame (0x461fc0) starts only a skirmish: the Practice button of
       MULTIPLAYERTYPE sets gNetNetworkType 0 and GameTypeSkirmish */
    if (!headless_click_button(loop, "startMultiplayer")) return false;
    if (menu_top(menu) == NULL || strcmp(menu_top(menu)->name, "MULTIPLAYERTYPE") != 0) return false;
    if (!headless_click_button(loop, "skirmish")) return false;
    if (menu_top(menu) == NULL || strcmp(menu_top(menu)->name, "SKIRMISH") != 0) return false;
    MenuPage *page = menu_top(menu);
    MenuWidget *name_box = menu_find_widget(page, "nameEdit");
    if (name_box == NULL || menu_find_widget(page, "start") == NULL) return false;
    if (!headless_click_first_row(loop, "mapList")) return false;
    const char *map = menu_get_string(menu, "gNetMap");
    printf("skirmish page: name \"%s\", map %s, %d computer opponents\n", name_box->text, map != NULL ? map : "(none)",
           menu_get_int(menu, "gNetAIPlayers"));
    /* the page and its widgets are freed once the game starts, so the edit
       box's text is kept for the caller */
    text_copy(name_shown, name_size, name_box->text);
    return headless_click_button(loop, "start");
}

/* The skirmish start test: the start above, then SKIRMISH_TEST_FRAMES
   frames of play. Passes when the world is still running with the
   computer sides the page asked for, nothing has decided the game and the
   player carries the new file's name. */
static int run_skirmish_test(Session *session, HeadlessLoop *loop)
{
    MenuSystem *menu = &session->menu;
    const char *wanted = session->options->skirmish_test;
    if (strcmp(wanted, "defaults") != 0) menu_set_int(menu, "gNetAIPlayers", wanted[0] - '0');
    char name_shown[MENU_STRING_LENGTH];
    if (!headless_start_skirmish(loop, name_shown, sizeof name_shown)) return 1;
    int opponents = menu_get_int(menu, "gNetAIPlayers");
    if (!headless_idle(loop, SKIRMISH_TEST_FRAMES)) return 1;
    const World *world = &session->world;
    int computer_sides = 0;
    for (int s = 0; s < SIDE_COUNT; s++) computer_sides += world->opponents[s].active ? 1 : 0;
    int expected = opponents < world->flag_count - 1 ? opponents : world->flag_count - 1;
    bool running = session->in_game && menu->page_count == 0 && !world->won && !world->lost && !world->campaign.decided;
    printf("skirmish after %d frames: %s, %d ticks, %d computer sides (expected %d), won %d lost %d, player \"%s\"\n",
           SKIRMISH_TEST_FRAMES, running ? "running" : "not running", (int)world->ticks, computer_sides, expected,
           world->won, world->lost, menu->player_name);
    if (!running && menu->page_count > 0) printf("top page: %s\n", menu_top(menu)->name);
    /* a new file's name (NONAME) fills the edit box and names the player in the game */
    bool named = name_shown[0] != 0 && strcmp(menu->player_name, session->config.player_name) == 0;
    return running && named && opponents >= 1 && computer_sides == expected && world->ticks > 0 ? 0 : 1;
}

/* ---- the in-game menu walk (--self-test-ingame-menu skirmish|campaign) ---- */

/* After the settle frames: the top page is `page` (NULL: none, the game
   runs), the pointer was drawn on the last frame and, with a page open,
   the menus' input flag 0x4e1c60 is on again. Prints one line per step. */
static bool walk_expect(HeadlessLoop *loop, const char *step, const char *page)
{
    if (!headless_idle(loop, SETTLE_FRAMES)) return false;
    MenuSystem *menu = &loop->session->menu;
    MenuPage *top = menu_top(menu);
    bool page_ok = page == NULL ? top == NULL : top != NULL && strcmp(top->name, page) == 0;
    bool input_ok = top == NULL || menu->input_enabled;
    bool ok = page_ok && loop->pointer_shown && input_ok;
    printf("%-44s top %-16s pointer %-6s input %-3s %s\n", step, top != NULL ? top->name : "(game)",
           loop->pointer_shown ? "shown" : "HIDDEN", menu->input_enabled ? "on" : "OFF", ok ? "ok" : "FAILED");
    return ok;
}

/* The Options button of the sidebar (0x42c384): the first screen point
   its hit test takes. */
static bool find_options_button(const Session *session, int *x, int *y)
{
    for (int py = 0; py < SCREEN_HEIGHT; py++) {
        for (int px = 0; px < SCREEN_WIDTH; px++) {
            if (interface_button_hit(&session->interface, session->hud.ui, UI_BUTTON_OPTIONS, px, py)) {
                *x = px + 2;
                *y = py + 2;
                return true;
            }
        }
    }
    return false;
}

/* Every page the in-game menu reaches, as a player walks it with the
   mouse and the keys: each page must come up with the pointer drawn and
   take the next click. The game type decides the menu page (INGAME or
   INGAME_SKIRMISH, 0x4315e1) and the controls page (OPTIONS or
   MP_OPTIONS); the campaign adds the briefing (RECAP). */
static bool walk_ingame_menu(HeadlessLoop *loop, bool campaign)
{
    const char *menu_page = campaign ? "INGAME" : "INGAME_SKIRMISH";
    const char *controls = campaign ? "OPTIONS" : "MP_OPTIONS";
    bool ok = walk_expect(loop, "playing", NULL);
    ok = headless_key(loop, KEY_ESCAPE) && walk_expect(loop, "Escape opens the in-game menu", menu_page) && ok;
    /* save: a new description on the empty slot saves and goes back */
    ok = headless_click_button(loop, "saveMission") && walk_expect(loop, "Save Game", "SAVE") && ok;
    ok = headless_click_widget(loop, "saveEdit", WIDGET_EDITBOX) && headless_type(loop, "selftest") && ok;
    ok = headless_click_button(loop, "saveGame") && walk_expect(loop, "save, back to the menu", menu_page) && ok;
    ok = headless_click_button(loop, "saveMission") && walk_expect(loop, "Save Game again", "SAVE") && ok;
    ok = headless_click_button(loop, "cancel") && walk_expect(loop, "Save Game cancelled", menu_page) && ok;
    /* load: cancel, then load the save made above */
    ok = headless_click_button(loop, "loadMission") && walk_expect(loop, "Load Game", "LOAD") && ok;
    ok = headless_click_button(loop, "cancel") && walk_expect(loop, "Load Game cancelled", menu_page) && ok;
    ok = headless_click_button(loop, "loadMission") && walk_expect(loop, "Load Game again", "LOAD") && ok;
    ok = headless_click_first_row(loop, "loadListBox") && headless_click_button(loop, "loadGame") && ok;
    ok = walk_expect(loop, "loaded, the game runs", NULL) && ok;
    /* the Options button of the sidebar, then a click beside the page closes it (0x45a370) */
    int options_x = 0, options_y = 0;
    ok = find_options_button(loop->session, &options_x, &options_y) && ok;
    ok = headless_click(loop, options_x, options_y) && walk_expect(loop, "Options button", menu_page) && ok;
    ok = headless_click(loop, 20, 380) && walk_expect(loop, "click beside the menu closes it", NULL) && ok;
    /* delete: the confirmation, refused, then accepted */
    ok = headless_key(loop, KEY_ESCAPE) && walk_expect(loop, "Escape again", menu_page) && ok;
    ok = headless_click_button(loop, "deleteMission") && walk_expect(loop, "Delete Game", "DELETEGAME") && ok;
    ok = headless_click_first_row(loop, "deleteListBox") && headless_click_button(loop, "deleteGame") && ok;
    ok = walk_expect(loop, "delete asks", "CONFIRM_DELETE") && ok;
    ok = headless_click_button(loop, "no") && walk_expect(loop, "delete refused", "DELETEGAME") && ok;
    ok = headless_click_first_row(loop, "deleteListBox") && headless_click_button(loop, "deleteGame") && ok;
    ok = walk_expect(loop, "delete asks again", "CONFIRM_DELETE") && ok;
    ok = headless_click_button(loop, "yesDelete") && walk_expect(loop, "deleted", "DELETEGAME") && ok;
    ok = headless_click_button(loop, "cancel") && walk_expect(loop, "Delete Game closed", menu_page) && ok;
    /* the game controls */
    ok = headless_click_button(loop, "gameControls") && walk_expect(loop, "Game Controls", controls) && ok;
    ok = headless_click_button(loop, "done") && walk_expect(loop, "Game Controls done", menu_page) && ok;
    if (campaign) {
        ok = headless_click_button(loop, "briefing") && walk_expect(loop, "Briefing", menu_top(&loop->session->menu)->name) && ok;
        ok = headless_click_button(loop, "cancel") && walk_expect(loop, "Briefing closed", menu_page) && ok;
    }
    /* abort: refused, the restart question refused */
    ok = headless_click_button(loop, "abort") && walk_expect(loop, "Abort", "CONFIRMABORT") && ok;
    ok = headless_click_button(loop, "no") && walk_expect(loop, "Abort refused", menu_page) && ok;
    ok = headless_click_button(loop, "abort") && walk_expect(loop, "Abort again", "CONFIRMABORT") && ok;
    ok = headless_click_button(loop, "restart") && walk_expect(loop, "Restart", "REALLY_RESTART") && ok;
    ok = headless_click_button(loop, "cancel") && walk_expect(loop, "Restart refused", "CONFIRMABORT") && ok;
    ok = headless_click_button(loop, "no") && walk_expect(loop, "Abort refused again", menu_page) && ok;
    /* resume, then Escape on the menu (its BackMenu button) */
    ok = headless_click_button(loop, "resume") && walk_expect(loop, "Resume", NULL) && ok;
    ok = headless_key(loop, KEY_ESCAPE) && walk_expect(loop, "Escape opens it", menu_page) && ok;
    ok = headless_key(loop, KEY_ESCAPE) && walk_expect(loop, "Escape closes it", NULL) && ok;
    /* abort for real: the menu loop takes over */
    ok = headless_key(loop, KEY_ESCAPE) && walk_expect(loop, "Escape before the abort", menu_page) && ok;
    ok = headless_click_button(loop, "abort") && walk_expect(loop, "Abort for the last time", "CONFIRMABORT") && ok;
    ok = headless_click_button(loop, "yesAbort") && headless_idle(loop, SETTLE_FRAMES) && ok;
    MenuPage *after = menu_top(&loop->session->menu);
    ok = !loop->session->in_game && after != NULL && walk_expect(loop, "aborted, the menus", after->name) && ok;
    return ok;
}

/* The campaign's first Atreides mission, started the way the menus start
   it (a START_MISSION request behind the LOADING page). */
static bool headless_start_campaign(HeadlessLoop *loop)
{
    MenuSystem *menu = &loop->session->menu;
    menu_set_int(menu, "gGameType", GAME_TYPE_CAMPAIGN);
    menu_set_int(menu, "gSideId", 0);
    menu_set_int(menu, "gMissionNumber", 1);
    menu_set_int(menu, "gGameState", GAME_STATE_MAIN_LOOP);
    menu_open(menu, "MAINMENU");
    menu_request(menu, MENU_REQUEST_START_MISSION, "A1V1", 0);
    return headless_idle(loop, SETTLE_FRAMES) && loop->session->in_game;
}

/* --self-test-ingame-menu: start a skirmish (or the campaign with the
   MISSIONS directory) and walk the in-game menu. Saves go to
   SELF_TEST_SAVE_DIRECTORY, emptied first. */
static int run_ingame_menu_test(Session *session, HeadlessLoop *loop)
{
    bool campaign = strcmp(session->options->ingame_menu_test, "campaign") == 0;
    if (campaign && session->options->missions_directory == NULL) {
        fprintf(stderr, "no MISSIONS directory (DUNE2000_MISSIONS), skipping\n");
        return 77;
    }
    text_copy(session->save_directory, sizeof session->save_directory, SELF_TEST_SAVE_DIRECTORY);
    text_copy(session->menu.save_directory, sizeof session->menu.save_directory, SELF_TEST_SAVE_DIRECTORY);
    for (int slot = 0; slot < 100; slot++) {
        static const char PREFIXES[2] = {'P', 'S'};    /* skirmish and campaign saves (slot_path) */
        for (int kind = 0; kind < 2; kind++) {
            char path[1100];
            snprintf(path, sizeof path, "%s/%c%d.SAV", session->save_directory, PREFIXES[kind], slot);
            remove(path);
        }
    }
    char name_shown[MENU_STRING_LENGTH];
    bool started = campaign ? headless_start_campaign(loop) : headless_start_skirmish(loop, name_shown, sizeof name_shown);
    if (!started || !headless_idle(loop, 120)) return 1;
    bool ok = walk_ingame_menu(loop, campaign);
    printf("in-game menu walk (%s): %s\n", campaign ? "campaign" : "skirmish", ok ? "passed" : "FAILED");
    return ok ? 0 : 1;
}

/* ---- the busy-wait holds (--self-test-holds, owner's decision 25) ---- */

#define HOLD_TEST_FRAME_LIMIT 6000    /* 100 s of frames: the bound of every wait below */
#define HOLD_TEST_SCORE_TARGET 1000   /* a count far longer than the frames before Escape */

/* Frames until `done` holds for the session; false when the bound or the
   loop ends first. */
static bool headless_until(HeadlessLoop *loop, bool (*done)(Session *session))
{
    for (int i = 0; i < HOLD_TEST_FRAME_LIMIT; i++) {
        if (done(loop->session)) return true;
        if (!headless_frame(loop)) return false;
    }
    return done(loop->session);
}

static bool speech_quiet(Session *session)
{
    return !audio_speech_pending(&session->audio);
}

static bool hold_started(Session *session)
{
    return holding(session);
}

static bool score_page_up(Session *session)
{
    MenuPage *top = menu_top(&session->menu);
    return top != NULL && strncmp(top->name, "SCORE", 5) == 0 && session->menu.score != NULL;
}

/* The outcome speech (GameLoop 0x431a37..0x431a6d): the tick that
   announces the win holds the program while the voice plays, no tick and
   no frame meanwhile, and the game goes on once it has ended. */
static bool test_outcome_hold(HeadlessLoop *loop)
{
    Session *session = loop->session;
    if (!headless_until(loop, speech_quiet)) return false;
    session->world.won = true;    /* as CheckEvents' win; the outcome pass announces it */
    if (!headless_until(loop, hold_started)) return false;
    uint32_t ticks = session->world.ticks;
    int frames = loop->frame_count;
    int passes = 0;
    bool still = true;           /* no tick, no frame, the voice playing while held */
    while (holding(session) && passes < HOLD_TEST_FRAME_LIMIT) {
        if (!headless_frame(loop)) return false;
        passes++;
        if (holding(session)) still = still && loop->frame_count == frames && session->audio.speech_playing;
        still = still && session->world.ticks == ticks;
    }
    bool ended = !holding(session) && !session->audio.speech_playing;
    if (!headless_idle(loop, 10)) return false;
    bool ticking = session->world.ticks > ticks;
    printf("outcome speech: held %d passes at tick %u (%.2f s), still %s, ticks go on %s\n", passes, (unsigned)ticks,
           passes * FRAME_MILLISECONDS / 1000.0, still ? "yes" : "NO", ticking ? "yes" : "NO");
    return passes > 30 && still && ended && ticking;
}

/* The score's finish (0x427c70 / 0x427cf2): Escape in the middle of the
   units count, every pair one short of its target, then the units and the
   buildings step each wait out their two-second pause inside the loop. */
static bool test_score_hold(HeadlessLoop *loop)
{
    Session *session = loop->session;
    if (!headless_until(loop, score_page_up)) {
        MenuPage *top = menu_top(&session->menu);
        printf("score finish: no SCORE page (top %s, in game %s)\n", top != NULL ? top->name : "(none)",
               session->in_game ? "yes" : "no");
        return false;
    }
    ScoreScreen *screen = session->menu.score;
    for (int phase = 0; phase < 3; phase++) {
        screen->our_target[phase] = HOLD_TEST_SCORE_TARGET;
        screen->our_shown[phase] = 0;
        screen->their_target[phase] = screen->their_shown[phase] = 0;
    }
    /* the forced win killed nothing, so its own count may be over already:
       it starts again with the targets above */
    screen->paused = false;
    screen->count_done = false;
    screen->finish_requested = false;
    if (!headless_idle(loop, SETTLE_FRAMES)) return false;
    loop->input.pressed[KEY_ESCAPE] = loop->input.held[KEY_ESCAPE] = true;
    if (!headless_frame(loop)) return false;
    bool entered = session->menu.hold == MENU_HOLD_SCORE_PAUSE;
    int frames = loop->frame_count;
    int passes = 0;
    while (holding(session) && passes < HOLD_TEST_FRAME_LIMIT) {
        if (!headless_frame(loop)) return false;
        passes++;
        if (holding(session) && loop->frame_count != frames) entered = false;
    }
    /* two pauses of SCORE_PAUSE_MS, one pass per frame */
    int expected = 2 * ((SCORE_PAUSE_MS + FRAME_MILLISECONDS - 1) / FRAME_MILLISECONDS);
    bool counted = screen->count_done;
    for (int phase = 0; phase < 3; phase++) counted = counted && screen->our_shown[phase] == HOLD_TEST_SCORE_TARGET;
    printf("score finish: held %d passes (expected %d), counted to the end %s\n", passes, expected, counted ? "yes" : "NO");
    return entered && passes == expected && counted;
}

/* The globe's speech waits (0x4147d0): a voice still speaking when the
   map fade ends stops the reveal in the busy loop before the next region
   (0x414879 / 0x41495f / 0x414a3f) or before its end (0x414a00); nothing
   of the reveal moves and no frame is drawn until the voice has ended. */
static bool test_globe_hold(HeadlessLoop *loop)
{
    Session *session = loop->session;
    MenuSystem *menu = &session->menu;
    menu_close_all(menu);    /* no frame without a page: the loop would end */
    menu_set_int(menu, "gGameType", GAME_TYPE_CAMPAIGN);
    menu_set_int(menu, "gSideId", 0);
    menu_set_int(menu, "gMissionNumber", 2);
    audio_house_voice(&session->audio, "MISSIONWON", true, 0, 0);
    audio_update_speech(&session->audio);
    if (!menu_open(menu, "GLOBE") || menu->globe == NULL) {
        printf("globe reveal: the GLOBE page did not open\n");
        return false;
    }
    int passes = 0;
    bool still = true;
    for (int i = 0; i < HOLD_TEST_FRAME_LIMIT && menu->globe != NULL && menu->globe->reveal.stage != GLOBE_STAGE_DONE; i++) {
        GlobeReveal before = menu->globe->reveal;
        int frames = loop->frame_count;
        bool held_before = holding(session);
        if (!headless_frame(loop)) return false;
        if (!held_before || !holding(session)) continue;
        passes++;
        const GlobeReveal *after = &menu->globe->reveal;
        still = still && loop->frame_count == frames && session->audio.speech_playing && after->counter == before.counter &&
                after->current_region == before.current_region && after->revealed_count == before.revealed_count;
    }
    bool done = menu->globe != NULL && menu->globe->reveal.stage == GLOBE_STAGE_DONE && !holding(session);
    printf("globe reveal: held %d passes, still %s, reveal done %s\n", passes, still ? "yes" : "NO", done ? "yes" : "NO");
    return passes > 0 && still && done;
}

/* --self-test-holds: the first Atreides mission won by force, its score
   page finished with Escape, then the globe of the second mission with a
   voice speaking into its reveal. */
static int run_holds_test(Session *session, HeadlessLoop *loop)
{
    if (session->options->missions_directory == NULL) {
        fprintf(stderr, "no MISSIONS directory (DUNE2000_MISSIONS), skipping\n");
        return 77;
    }
    if (!headless_start_campaign(loop) || !headless_idle(loop, 120)) return 1;
    bool outcome = test_outcome_hold(loop);
    bool score = outcome && test_score_hold(loop);
    bool globe = test_globe_hold(loop);
    bool ok = outcome && score && globe;
    printf("busy-wait holds: %s\n", ok ? "passed" : "FAILED");
    return ok ? 0 : 1;
}

/* Run one of the headless self-tests with its loop. */
static int run_headless_test(Session *session)
{
    HeadlessLoop loop;
    memset(&loop, 0, sizeof loop);
    loop.session = session;
    loop.buffer = calloc(1, sizeof *loop.buffer);
    if (loop.buffer == NULL) return 1;
    int result;
    if (session->options->skirmish_test != NULL) result = run_skirmish_test(session, &loop);
    else if (session->options->holds_test) result = run_holds_test(session, &loop);
    else result = run_ingame_menu_test(session, &loop);
    free(loop.buffer);
    return result;
}

int main(int argc, char **argv)
{
    Options options;
    if (!parse_options(argc, argv, &options)) {
        print_usage();
        return 2;
    }
    /* the headless skirmish test reads real data only when it is named (ctest skips it otherwise) */
    const char *data_variable = getenv("DUNE2000_DATA");
    bool headless_test = options.skirmish_test != NULL || options.ingame_menu_test != NULL || options.holds_test;
    if (headless_test && options.data_directory == NULL && (data_variable == NULL || data_variable[0] == 0)) {
        fprintf(stderr, "DUNE2000_DATA not set, skipping\n");
        return 77;
    }
    discover_directories(&options);
    if (options.campaign_house != 0 && options.missions_directory == NULL) {
        fprintf(stderr, "--campaign needs the MISSIONS directory (--missions or DUNE2000_MISSIONS)\n");
        return 2;
    }
    if (options.data_directory == NULL) {
        char pref[1024];
        platform_pref_path(pref, sizeof pref);
        fprintf(stderr, "no game data found: pass --data <Data directory> or put the Data and MISSIONS directories in %s\n", pref);
        print_usage();
        return 2;
    }
    Session *session = calloc(1, sizeof *session);
    if (session != NULL) session->campaign_difficulty = 1;    /* normal when started from the command line */
    if (session == NULL) return 1;
    session->options = &options;
    if (!load_session(session)) return 1;
    const World *world = &session->world;
    if (!options.menu_mode) {
        printf("map %s: %d x %d, tileset %zu entries%s\n", session->map_path[0] ? session->map_path : options.map_name,
               world->map.width, world->map.height, session->tileset.count, session->house ? " (campaign)" : "");
    }
    int result;
    if (options.difftest != NULL) {
        result = run_difftest(session);
    } else if (options.dump_path != NULL) {
        result = run_dump(session, options.dump_path);
    } else if (options.self_test) {
        result = run_self_test(session);
    } else if (headless_test) {
        result = run_headless_test(session);
    } else {
        result = run_game(session);
    }
    free_session(session);
    free(session);
    return result;
}
