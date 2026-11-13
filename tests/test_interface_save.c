/* The interface state across a saved game: the port's counterparts of the
   original's interface block 0x50efa0..0x50eff3 (written at 0x42977c,
   read back at 0x429bab) and the radar fade counter the load sets to 1
   (0x429bc2). */
#include "core/save_game.h"
#include "interface/interface.h"
#include "interface/interface_save.h"
#include "interface_support.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

static const char *const SAVE_PATH = "dune2000-interface-save.sav";

/* Just enough data for interface_init and an interface pass. */
static GameData *make_data(void)
{
    GameData *data = calloc(1, sizeof *data);
    for (int i = 0; i < 86; i++) data->templates.special_ids[i] = 0xff;
    for (int i = 0; i < 8; i++) for (int c = 0; c < 4; c++) data->speed.factor[i][c] = 1.0f;
    return data;
}

/* A sand map without buildings: the local side has no outpost, so its
   radar is offline. */
static World *make_world(GameData *data)
{
    World *world = calloc(1, sizeof *world);
    world_init(world, data, 5);
    world->map.width = 32;
    world->map.height = 32;
    for (int i = 0; i < 32 * 32; i++) world->map.cells[i].flags = CELL_SAND | CELL_WALK_ON | CELL_DRIVE_ON | CELL_BUILD_ON;
    world_start(world, NULL, 0, GAME_SKIRMISH, 1);
    return world;
}

/* One interface pass with the mouse resting over the map. */
static void interface_frame(Interface *interface, World *world)
{
    static UiResource ui;
    InputState input = {0};
    input.mouse_x = 200;
    input.mouse_y = 200;
    step_interface(interface, world, &input, &ui);
}

/* Every saved variable of the block comes back as written, through the
   file; the fade counter comes back as 1 whatever it was. */
static void test_round_trip(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    Interface *before = calloc(1, sizeof *before);
    interface_init(before, world, 0);
    before->view.scroll_x = 64;
    before->view.scroll_y = 96;
    before->sidebar_page = PAGE_STARPORT;          /* 0x50efa0 */
    before->cursor_mode = CURSOR_MODE_PLACE;       /* 0x50efa8 */
    before->place_type = 7;
    before->map_toggle = true;                     /* 0x50efac */
    before->placement_valid = true;                /* 0x50efad */
    before->building_scroll = 3;                   /* 0x50efb0 */
    before->unit_scroll = 2;                       /* 0x50efb4 */
    before->building_scroll_drawn = 4;             /* 0x50efb8 */
    before->unit_scroll_drawn = 1;                 /* 0x50efbc */
    before->drag_x = 40;                           /* 0x50efc0 */
    before->drag_y = 50;                           /* 0x50efc4 */
    before->dragging = true;                       /* 0x50efc8 */
    before->radar_fade_next = 37;                  /* 0x50efec: not kept */
    for (int b = 0; b < UI_BUTTON_COUNT; b++) before->button_state[b] = (uint8_t)(b % 3);    /* 0x50ee4c + 0x18 * b */

    SaveHeader header;
    memset(&header, 0, sizeof header);
    interface_save_state(before, &header);
    EXPECT(save_game_write(SAVE_PATH, world, &header));
    SaveHeader listed;
    EXPECT(save_game_read_header(SAVE_PATH, &listed) && listed.version == SAVE_GAME_VERSION);
    SaveHeader loaded;
    EXPECT(save_game_read(SAVE_PATH, world, &loaded));
    world->data = data;

    Interface *after = calloc(1, sizeof *after);
    interface_init(after, world, 0);
    interface_restore_state(after, &loaded);
    EXPECT(after->view.scroll_x == 64 && after->view.scroll_y == 96);
    EXPECT(after->sidebar_page == PAGE_STARPORT && after->cursor_mode == CURSOR_MODE_PLACE && after->place_type == 7);
    EXPECT(after->map_toggle && after->placement_valid && after->dragging);
    EXPECT(after->building_scroll == 3 && after->unit_scroll == 2);
    EXPECT(after->building_scroll_drawn == 4 && after->unit_scroll_drawn == 1);
    EXPECT(after->drag_x == 40 && after->drag_y == 50);
    for (int b = 0; b < UI_BUTTON_COUNT; b++) EXPECT(after->button_state[b] == (uint8_t)(b % 3));    /* 0x429bcc */
    EXPECT(after->radar_fade_next == 1 && after->radar_fade_step == -1);    /* 0x429bc2 */

    /* a save of the previous version is neither listed nor loaded */
    FILE *stream = fopen(SAVE_PATH, "r+b");
    SaveHeader stale;
    EXPECT(stream != NULL && fread(&stale, sizeof stale, 1, stream) == 1);
    stale.version = SAVE_GAME_VERSION - 1;
    fseek(stream, 0, SEEK_SET);
    fwrite(&stale, sizeof stale, 1, stream);
    fclose(stream);
    EXPECT(!save_game_read_header(SAVE_PATH, &listed));
    EXPECT(!save_game_read(SAVE_PATH, world, &loaded));
    world->data = data;
    remove(SAVE_PATH);
    free(after);
    free(before);
    free(world);
    free(data);
}

/* After the load the radar area starts over from counter 1: with the map
   toggle saved on, the score panel keeps it at 1 (redrawn on ticks with
   bit 4 clear, 0x40d468 / 0x40d78d); with it off and the radar offline the
   house emblem fades in from the first step (0x40d7a0) instead of the
   step the save was made at. */
static void test_radar_fade_after_load(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    Interface *interface = calloc(1, sizeof *interface);
    SaveHeader header;
    memset(&header, 0, sizeof header);
    interface_init(interface, world, 0);
    interface->radar_fade_next = 65;    /* the emblem had faded in fully */
    interface->map_toggle = true;
    interface_save_state(interface, &header);

    interface_init(interface, world, 0);
    interface_restore_state(interface, &header);
    world->ticks = 0x10;
    interface_frame(interface, world);
    EXPECT(interface->map_toggle && interface->radar_fade_next == 1 && interface->radar_fade_step == -1);

    header.interface.map_toggle = 0;
    interface_init(interface, world, 0);
    interface_restore_state(interface, &header);
    interface_frame(interface, world);
    EXPECT(!interface->map_toggle && interface->radar_fade_step == 1 && interface->radar_fade_next == 2);
    free(interface);
    free(world);
    free(data);
}

int main(void)
{
    test_enter_output_directory();
    test_round_trip();
    test_radar_fade_after_load();
    return 0;
}
