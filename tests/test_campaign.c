/* Mission events, conditions, the outcome and saved games (spec 3.4, 3.7, 6.11). */
#include "core/building.h"
#include "core/campaign.h"
#include "core/combat.h"
#include "core/save_game.h"
#include "core/shroud.h"
#include "core/unit.h"
#include "core/world.h"
#include "test_support.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TANK = 0 };
enum { YARD = 0 };

static GameData *make_data(void)
{
    GameData *data = calloc(1, sizeof *data);
    Templates *t = &data->templates;
    t->unit_count = 1;
    UnitTemplate *u = &t->units[TANK];
    u->house_mask = 0xff; u->hit_points = 100; u->speed = 4 << 16; u->primary_weapon = 0xff; u->secondary_weapon = 0xff;
    u->turret_element = -1; u->factory_type = -1; u->second_dependency = -1; u->death_explosion = 0xff; u->sight_range = 2;
    t->building_count = 1;
    BuildingTemplate *b = &t->buildings[YARD];
    b->hit_points = 1000; b->house_mask = 0xff; b->kind = BUILDING_KIND_CONSTRUCTION_YARD; b->footprint = 0x0033; b->solid_mask = 0x0033;
    b->height_px = 64; b->width_px = 64; b->prerequisite1 = -1; b->prerequisite2 = -1; b->death_explosion = 0xff; b->sight_range = 2;
    b->initial_flags = BUILDING_REAL;
    for (int i = 0; i < 86; i++) t->special_ids[i] = 0xff;
    for (int i = 0; i < 8; i++) for (int c = 0; c < 4; c++) data->speed.factor[i][c] = 1.0f;
    data->vars.single_player_delay = 2;
    int offset = 0;
    for (int r = 0; r < 8; r++) {
        data->circles.offset[r] = offset;
        int d = 2 * r + 1;
        for (int row = 0; row < d; row++)
            for (int col = 0; col < d; col++) {
                int dx = col - r, dy = row - r;
                data->circles.pixels[offset + row * d + col] = (dx * dx + dy * dy <= r * r) ? 0 : 0xff;
            }
        offset += d * d;
    }
    return data;
}

static MissionFile *make_mission(void)
{
    MissionFile *mission = calloc(1, sizeof *mission);
    for (int s = 0; s < SIDE_COUNT; s++) {
        mission->tech_level[s] = 3;
        mission->starting_cash[s] = 1000;
        mission->house[s] = (uint8_t)(s % 3);
        for (int o = 0; o < SIDE_COUNT; o++) mission->diplomacy[s][o] = s == o ? 0 : 1;
    }
    mission->opponent[1][1] = 1;                 /* side 1 is computer controlled */
    mission->timer = -1;
    /* conditions: 0 TIMER > 5, 1 FLAG (initially 0), 2 UNITSDESTROYED side 1, 3 INTERVAL 10 x 2 */
    mission->conditions[0].type = CONDITION_TIMER; mission->conditions[0].timer = 5; mission->conditions[0].unit_or_operator = TIMER_GREATER;
    mission->conditions[1].type = CONDITION_FLAG; mission->conditions[1].value = 0;
    mission->conditions[2].type = CONDITION_UNITS_DESTROYED; mission->conditions[2].side = 1;
    mission->conditions[3].type = CONDITION_INTERVAL; mission->conditions[3].timer = 10; mission->conditions[3].timer_copy = 10; mission->conditions[3].value = 2;
    mission->condition_count = 4;
    /* events: 0 IF timer: SETCASH side 0 5000 + SETFLAG; 1 IF flag: SHOWTIMER 100; 2 IF interval: ADDUNITS 1 tank at 5,5; 3 IF units destroyed side 1: WIN */
    MissionEvent *e = mission->events;
    e[0].action = ACTION_SET_CASH; e[0].side = 0; e[0].value = 5000; e[0].condition_count = 1; e[0].condition[0] = 0;
    e[1].action = ACTION_SET_FLAG; e[1].x = 1; e[1].value = 1; e[1].condition_count = 1; e[1].condition[0] = 0;   /* after the timer: flag 1 := 1 */
    e[2].action = ACTION_SHOW_TIMER; e[2].value = 100; e[2].condition_count = 1; e[2].condition[0] = 1;
    e[3].action = ACTION_ADD_UNITS; e[3].side = 0; e[3].x = 5; e[3].y = 5; e[3].unit_count = 1; e[3].unit[0] = TANK; e[3].condition_count = 1; e[3].condition[0] = 3;
    e[4].action = ACTION_WIN; e[4].condition_count = 1; e[4].condition[0] = 2;
    mission->event_count = 5;
    return mission;
}

static World *make_world(GameData *data, const MissionFile *mission)
{
    World *world = calloc(1, sizeof *world);
    world_init(world, data, 3);
    world->map.width = 24;
    world->map.height = 24;
    for (int i = 0; i < 24 * 24; i++) {
        world->map.cells[i].flags = CELL_SAND | CELL_WALK_ON | CELL_DRIVE_ON | CELL_BUILD_ON;
        world->map.cells[i].shroud = SHROUD_INITIAL;
    }
    world_start(world, mission, 0, GAME_CAMPAIGN, 1);
    return world;
}

static void test_events(void)
{
    GameData *data = make_data();
    MissionFile *mission = make_mission();
    World *world = make_world(data, mission);
    EXPECT(world->campaign.event_count == 5 && world->sides[0].cash == 1000 && world->opponents[1].active);
    building_spawn(world, 0, YARD, 2, 2, true, false, true);
    uint16_t enemy = unit_spawn(world, 1, TANK, 20, 20, 20, 20, 0, 0);
    world_activate_opponent(world, 1);
    for (int i = 0; i < 4; i++) world_tick(world);
    EXPECT(world->sides[0].cash == 1000 && world->mission_timer == -1);
    for (int i = 0; i < 4; i++) world_tick(world);
    EXPECT(world->sides[0].cash == 5000);                      /* TIMER > 5 fired SETCASH ... */
    EXPECT(world->campaign.conditions[1].value == 1);          /* ... and SETFLAG */
    EXPECT(world->mission_timer == 100);                       /* SHOWTIMER re-fires every tick while the flag holds */
    for (int i = 0; i < 30; i++) world_tick(world);
    EXPECT(world->sides[0].lists[OBJECT_UNIT].count == 2);     /* INTERVAL 10 x 2 added two tanks */
    EXPECT(!world->won);
    /* killing the enemy's only unit wins through UNITSDESTROYED */
    unit_kill(world, 1, enemy, 0, NO_OBJECT, 13);
    for (int i = 0; i < 200 && !world->won; i++) world_tick(world);
    EXPECT(world->won && !world->lost && world->campaign.result_announced);
    EXPECT(shroud_is_revealed(map_cell(&world->map, 23, 23)));
    EXPECT(world->campaign.end_countdown > 0);
    for (int i = 0; i < 60; i++) world_tick(world);
    EXPECT(world->campaign.end_countdown == 0);
    free(world);
    free(mission);
    free(data);
}

static void test_outcome_and_save(void)
{
    GameData *data = make_data();
    World *world = calloc(1, sizeof *world);
    world_init(world, data, 9);
    world->map.width = 16;
    world->map.height = 16;
    for (int i = 0; i < 256; i++) {
        world->map.cells[i].flags = CELL_SAND | CELL_WALK_ON | CELL_DRIVE_ON | CELL_BUILD_ON;
        world->map.cells[i].shroud = SHROUD_INITIAL;
    }
    world_start(world, NULL, 0, GAME_SKIRMISH, 1);
    unit_spawn(world, 0, TANK, 2, 2, 2, 2, 0, 0);
    uint16_t enemy = unit_spawn(world, 1, TANK, 12, 12, 12, 12, 0, 0);
    for (int i = 0; i < 140; i++) world_tick(world);
    EXPECT(!world->won && !world->lost);
    /* a saved game restores the exact state */
    const char *path = "/tmp/dune2000-test.sav";
    SaveHeader header;
    memset(&header, 0, sizeof header);
    header.scroll_x = 123;
    EXPECT(save_game_write(path, world, &header));
    World *copy = calloc(1, sizeof *copy);
    copy->data = data;
    SaveHeader read_header;
    EXPECT(save_game_read(path, copy, &read_header) && read_header.scroll_x == 123 && copy->ticks == world->ticks);
    EXPECT(memcmp(&copy->sides[0], &world->sides[0], sizeof(Side)) == 0 && copy->data == data);
    EXPECT(memcmp(copy, world, sizeof *world) == 0);           /* the whole image */
    /* the loaded game goes on exactly like the one it was saved from */
    World *ahead = calloc(1, sizeof *ahead);
    memcpy(ahead, world, sizeof *world);
    for (int i = 0; i < 300; i++) { world_tick(ahead); world_tick(copy); }
    EXPECT(memcmp(copy, ahead, sizeof *ahead) == 0);
    free(ahead);
    /* a save of another World layout is not offered */
    FILE *stream = fopen(path, "r+b");
    SaveHeader stale = header;
    EXPECT(stream != NULL && fread(&stale, sizeof stale, 1, stream) == 1);
    stale.world_size += 4;
    fseek(stream, 0, SEEK_SET);
    fwrite(&stale, sizeof stale, 1, stream);
    fclose(stream);
    EXPECT(!save_game_read_header(path, &read_header));
    remove(path);
    unit_kill(world, 1, enemy, 0, NO_OBJECT, 13);
    for (int i = 0; i < 200 && !world->won; i++) world_tick(world);
    EXPECT(world->won);
    free(copy);
    free(world);
    free(data);
}

/* ADDUNITS (0x43bcc6): each unit takes the next free walk-and-drive cell
   of the spiral around the event cell (0x4a2ce0, radius 12); the event
   cell itself, infantry-only rock and occupied cells are passed over. */
static void test_add_units_spread(void)
{
    GameData *data = make_data();
    MissionFile *mission = make_mission();
    World *world = make_world(data, mission);
    map_cell(&world->map, 9, 10)->flags &= ~(uint32_t)CELL_DRIVE_ON;    /* infantry only */
    unit_spawn(world, 1, TANK, 9, 11, 9, 11, 0, 0);                      /* taken */
    MissionEvent event;
    memset(&event, 0, sizeof event);
    event.action = ACTION_ADD_UNITS;
    event.side = 0;
    event.x = 10;
    event.y = 10;
    event.unit_count = 8;
    for (int i = 0; i < 8; i++) event.unit[i] = TANK;
    campaign_execute_event(world, &event);
    const Side *side = &world->sides[0];
    EXPECT(side->lists[OBJECT_UNIT].count == 8);
    int xs[8], ys[8], n = 0;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(side, i)->next) {
        const Unit *unit = &side_object_const(side, i)->as.unit;
        EXPECT(!(unit->tile_x == 10 && unit->tile_y == 10));
        EXPECT(!(unit->tile_x == 9 && unit->tile_y == 10) && !(unit->tile_x == 9 && unit->tile_y == 11));
        EXPECT(abs(unit->tile_x - 10) <= 2 && abs(unit->tile_y - 10) <= 2);
        for (int k = 0; k < n; k++) EXPECT(xs[k] != unit->tile_x || ys[k] != unit->tile_y);
        xs[n] = unit->tile_x;
        ys[n] = unit->tile_y;
        n++;
    }
    /* the first free cell of the spiral: west is rock, south-west taken,
       so south */
    bool south = false;
    for (int k = 0; k < n; k++) south |= xs[k] == 10 && ys[k] == 11;
    EXPECT(n == 8 && south);
    free(world);
    free(mission);
    free(data);
}

int main(void)
{
    test_add_units_spread();
    test_events();
    test_outcome_and_save();
    return 0;
}
