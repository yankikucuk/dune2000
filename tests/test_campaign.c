/* Mission events, conditions, the outcome and saved games (spec 3.4, 3.7, 6.11). */
#include "core/building.h"
#include "core/campaign.h"
#include "core/combat.h"
#include "core/delivery.h"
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
    e[1].action = ACTION_SET_FLAG; e[1].side = 1; e[1].value = 1; e[1].condition_count = 1; e[1].condition[0] = 0;   /* after the timer: flag 1 := 1 */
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
    world_begin_mission(world);
    world->measured_ticks_per_second = 20;
    for (int i = 0; i < 4; i++) world_tick(world);
    EXPECT(world->sides[0].starting_cash == 1000 && world->mission_timer == -1);
    for (int i = 0; i < 4; i++) world_tick(world);
    /* TIMER > 5 fired SETCASH, which writes the starting-cash table (0x43bdf6) ... */
    EXPECT(world->sides[0].starting_cash == 5000 && world->sides[0].cash == 1000);
    EXPECT(world->campaign.conditions[1].value == 1);          /* ... and SETFLAG */
    EXPECT(world->mission_timer == 100);                       /* SHOWTIMER re-fires every tick while the flag holds */
    for (int i = 0; i < 30; i++) world_tick(world);
    EXPECT(world->sides[0].lists[OBJECT_UNIT].count == 2);     /* INTERVAL 10 x 2 added two tanks */
    EXPECT(!world->won);
    /* killing the enemy's only unit wins through UNITSDESTROYED */
    unit_kill(world, 1, enemy);
    for (int i = 0; i < 200 && !world->won; i++) world_tick(world);
    EXPECT(world->won && !world->lost && world->campaign.outcome_announced);
    /* outside network games a win does not reveal the map (0x431aee) */
    EXPECT(!shroud_is_revealed(map_cell(&world->map, 23, 23)));
    /* the countdown armed with SinglePlayerDelay 2 x MTPS 20 was counted
       once in the winning tick; the mission ends when the pass sees 0 */
    EXPECT(world->campaign.end_countdown == 39 && !world->campaign.ended);
    for (int i = 0; i < 39; i++) world_tick(world);
    EXPECT(world->campaign.end_countdown == 0 && !world->campaign.ended);
    world_tick(world);
    EXPECT(world->campaign.ended);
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
    /* a base keeps the unarmed-vehicle stalemate rule (0x43bad5) out of the way */
    building_spawn(world, 0, YARD, 4, 4, true, false, true);
    world_begin_mission(world);
    for (int i = 0; i < 140; i++) world_tick(world);
    EXPECT(!world->won && !world->lost);
    /* a saved game restores the exact state */
    const char *path = "dune2000-test.sav";
    SaveHeader header;
    memset(&header, 0, sizeof header);
    header.scroll_x = 123;
    EXPECT(save_game_write(path, world, &header));
    World *copy = calloc(1, sizeof *copy);
    copy->data = data;
    SaveHeader read_header;
    EXPECT(save_game_read(path, copy, &read_header) && read_header.scroll_x == 123 && copy->ticks == world->ticks);
    EXPECT(memcmp(&copy->sides[0], &world->sides[0], sizeof(Side)) == 0 && copy->data == data);
    /* the whole image, but for the radar, which the load repaints and
       shows only on cells with shroud byte 0 (0x429ebc .. 0x429ffe) */
    uint8_t side_colour[SIDE_COUNT];
    for (int side = 0; side < SIDE_COUNT; side++) side_colour[side] = world->sides[side].colour;
    EXPECT(memcmp(copy->radar.full, world->radar.full, sizeof world->radar.full) == 0);
    radar_reload(&world->radar, &world->map, &data->palette, (const uint16_t (*)[16])data->house_colours, side_colour);
    EXPECT(memcmp(copy, world, sizeof *world) == 0);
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
    unit_kill(world, 1, enemy);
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


/* TIMER operators as coded by the parser 0x43a3f9 and evaluated through
   0x43bb64: 0 greater, 1 less, 2 equal, 3 divisible. */
static void test_timer_operators(void)
{
    GameData *data = make_data();
    MissionFile *mission = make_mission();
    World *world = make_world(data, mission);
    MissionCondition timers[4];
    memset(timers, 0, sizeof timers);
    for (int op = 0; op < 4; op++) {
        timers[op].type = CONDITION_TIMER;
        timers[op].timer = 3;
        timers[op].unit_or_operator = (uint8_t)op;
    }
    bool fired[4][7];
    for (int tick = 1; tick <= 7; tick++) {
        for (int op = 0; op < 4; op++) fired[op][tick - 1] = campaign_condition(world, &timers[op]);
    }
    EXPECT(!fired[TIMER_GREATER][2] && fired[TIMER_GREATER][3] && fired[TIMER_GREATER][6]);
    EXPECT(fired[TIMER_LESS][1] && !fired[TIMER_LESS][2]);
    EXPECT(fired[TIMER_EQUAL][2] && !fired[TIMER_EQUAL][3] && !fired[TIMER_EQUAL][1]);
    EXPECT(fired[TIMER_DIVISIBLE][2] && fired[TIMER_DIVISIBLE][5] && !fired[TIMER_DIVISIBLE][3] && !fired[TIMER_DIVISIBLE][6]);
    /* INTERVAL (0x43b70b): fires while the counter is 0, so every timer + 1 calls */
    MissionCondition interval;
    memset(&interval, 0, sizeof interval);
    interval.type = CONDITION_INTERVAL;
    interval.timer = 3;
    interval.value = 2;
    bool interval_fired[10];
    for (int i = 0; i < 10; i++) interval_fired[i] = campaign_condition(world, &interval);
    EXPECT(interval_fired[0] && !interval_fired[1] && !interval_fired[3] && interval_fired[4] && !interval_fired[8]);
    EXPECT(interval.value == 0);
    free(world);
    free(mission);
    free(data);
}

/* CASUALTIES (0x43b799): lost above the value and int(lost * 100 / killed)
   x 0.01 strictly above the ratio; with no kills the lost count itself. */
static void test_casualties(void)
{
    GameData *data = make_data();
    MissionFile *mission = make_mission();
    World *world = make_world(data, mission);
    MissionCondition condition;
    memset(&condition, 0, sizeof condition);
    condition.type = CONDITION_CASUALTIES;
    condition.side = 2;
    condition.value = 4;
    condition.percentage = 2.2f;
    Side *side = &world->sides[2];
    side->units_lost = 5;
    side->enemy_units_destroyed = 2;            /* 250 x 0.01 = 2.5 */
    EXPECT(campaign_condition(world, &condition));
    condition.percentage = 2.5f;                /* strictly greater */
    EXPECT(!campaign_condition(world, &condition));
    condition.percentage = 3.5f;
    side->enemy_units_destroyed = 0;            /* 5 > 3.5 */
    EXPECT(campaign_condition(world, &condition));
    side->units_lost = 4;                       /* not above the value */
    EXPECT(!campaign_condition(world, &condition));
    free(world);
    free(mission);
    free(data);
}

/* SETFLAG writes condition[side byte] (0x43bec2); SHOWMESSAGE plays
   S_CHATMSG and shows the text id at +0x44 (0x43be6f); ALLEGIANCE to
   friendly or neutral drops the targets on that side (0x457a20);
   REINFORCE without a primary starport is dropped (0x43bbab). */
static void test_event_actions(void)
{
    GameData *data = make_data();
    static UibEntry samples[2] = {{"S_MONEYTICK", "x", {0, 0}}, {"S_CHATMSG", "chat", {0, 0}}};
    data->samples.entries = samples;
    data->samples.count = 2;
    MissionFile *mission = make_mission();
    World *world = make_world(data, mission);
    MissionEvent event;
    memset(&event, 0, sizeof event);
    event.action = ACTION_SET_FLAG;
    event.side = 3;
    event.x = 0;
    event.value = 7;
    campaign_execute_event(world, &event);
    EXPECT(world->campaign.conditions[3].value == 7 && world->campaign.conditions[0].value == 0);

    memset(&event, 0, sizeof event);
    event.action = ACTION_SHOW_MESSAGE;
    event.message_id = 597;
    world->sounds.count = 0;
    campaign_execute_event(world, &event);
    EXPECT(world_next_message(world) == MESSAGE_TEXT && world_last_message_text(world) == 597);
    SoundEvent sound;
    EXPECT(sound_events_pop(&world->sounds, &sound) && sound.kind == SOUND_VOICE && sound.sound == 1 && !sound.unique);

    uint16_t tank = unit_spawn(world, 1, TANK, 10, 10, 10, 10, 0, 0);
    uint16_t yard = building_spawn(world, 1, YARD, 14, 14, true, false, true);
    Unit *unit = &side_object(&world->sides[1], tank)->as.unit;
    Building *building = &side_object(&world->sides[1], yard)->as.building;
    unit->target_side = 0;
    unit->target_index = 5;
    building->target_side = 0;
    building->target_index = 6;
    memset(&event, 0, sizeof event);
    event.action = ACTION_ALLEGIANCE;
    event.side = 1;
    event.second_side = 0;
    event.allegiance = 1;                       /* hostile: targets kept */
    campaign_execute_event(world, &event);
    EXPECT(unit->target_index == 5 && building->target_index == 6);
    event.allegiance = 2;                       /* neutral: dropped */
    campaign_execute_event(world, &event);
    EXPECT(world->diplomacy[1][0] == 2 && world->diplomacy[0][1] == 1);
    EXPECT(unit->target_index == NO_OBJECT && unit->target_side == NO_SIDE);
    EXPECT(building->target_index == NO_OBJECT && building->target_side == NO_SIDE);

    memset(&event, 0, sizeof event);
    event.action = ACTION_REINFORCE;
    event.side = 1;
    event.unit_count = 1;
    event.unit[0] = TANK;
    campaign_execute_event(world, &event);
    EXPECT(!world->sides[1].deliveries[0].active);
    event.action = ACTION_DEPLOY;
    campaign_execute_event(world, &event);
    EXPECT(world->sides[1].deliveries[0].active && world->sides[1].deliveries[0].kind == DELIVERY_CARRYALL);
    free(world);
    free(mission);
    free(data);
}

/* CheckEvents refreshes side (tick & 15) >> 1, its units on odd and its
   base on even ticks (0x43b5f4..0x43b624); dying objects still count. A
   campaign is never decided automatically (0x43b9bf). */
static void test_status_schedule(void)
{
    GameData *data = make_data();
    MissionFile *mission = make_mission();
    mission->event_count = 0;
    World *world = make_world(data, mission);
    uint16_t tank = unit_spawn(world, 2, TANK, 10, 10, 10, 10, 0, 0);
    building_spawn(world, 3, YARD, 14, 14, true, false, true);
    world_begin_mission(world);
    EXPECT(world->campaign.has_units[2] && world->campaign.has_base[3] && !world->campaign.has_units[0]);
    /* the player owns nothing, yet a campaign goes on until a LOSE event */
    for (int i = 0; i < 3; i++) world_tick(world);
    EXPECT(!world->won && !world->lost);
    /* removed without the death path: only the status refresh notices */
    side_release(&world->sides[2], tank);
    world->ticks = 15;
    for (int i = 0; i < 5; i++) world_tick(world);    /* ticks 16..20 refresh sides 0 and 1, then side 2's base */
    EXPECT(world->campaign.has_units[2] && world->campaign.elimination_order[2] == 0xff);
    world_tick(world);                                 /* tick 21: units of side 2 */
    EXPECT(!world->campaign.has_units[2] && world->campaign.elimination_order[2] != 0xff);
    EXPECT(!world->won && !world->lost);
    free(world);
    free(mission);
    free(data);
}

/* 0x4305b8 / 0x43bad7: every game starts with the crate limit 0 (only the
   skirmish set-up raises it, 0x4325ee); the unarmed stalemate rule of the
   skirmish outcome applies only while the limit is 0. */
static void test_crate_limit_gates_stalemate(void)
{
    GameData *data = make_data();
    World *world = calloc(1, sizeof *world);
    for (int limit = 0; limit < 2; limit++) {
        world_init(world, data, 9);
        world->map.width = 16;
        world->map.height = 16;
        world_start(world, NULL, 0, GAME_CAMPAIGN, 1);
        EXPECT(world->crate_limit == 0);
        world_init(world, data, 9);
        world->map.width = 16;
        world->map.height = 16;
        world_start(world, NULL, 0, GAME_SKIRMISH, 1);
        EXPECT(world->crate_limit == 0);
        world->crate_limit = (uint8_t)limit;
        /* cells a crate may take, so the spawn of the limit-1 run finds one */
        for (int i = 0; i < 256; i++) map_cell(&world->map, i % 16, i / 16)->flags |= 0x6000u;
        unit_spawn(world, 0, TANK, 2, 2, 2, 2, 0, 0);
        unit_spawn(world, 1, TANK, 12, 12, 12, 12, 0, 0);
        world_begin_mission(world);
        world_tick(world);
        EXPECT(world->campaign.decided == (limit == 0) && world->won == (limit == 0));
    }
    free(world);
    free(data);
}

/* 0x43b9c0: two sides left with nothing but unarmed vehicles end the
   skirmish; the side CheckEvents refreshed in that tick is compared with
   the local side (0x43baf7). A lost skirmish leaves at once once decided
   (0x431d40), a lost campaign counts the whole delay down. */
static void test_automatic_outcome(void)
{
    GameData *data = make_data();
    World *world = calloc(1, sizeof *world);
    world_init(world, data, 9);
    world->map.width = 16;
    world->map.height = 16;
    world_start(world, NULL, 0, GAME_SKIRMISH, 1);
    world->crate_limit = 0;
    unit_spawn(world, 0, TANK, 2, 2, 2, 2, 0, 0);
    unit_spawn(world, 1, TANK, 12, 12, 12, 12, 0, 0);
    world_begin_mission(world);
    EXPECT(world->campaign.category[0] == CATEGORY_NO_FIGHTING_VEHICLE);
    world_tick(world);                          /* tick 1 refreshes side 0 = local */
    EXPECT(world->campaign.decided && world->won);

    world_init(world, data, 9);
    world->map.width = 16;
    world->map.height = 16;
    world_start(world, NULL, 0, GAME_SKIRMISH, 1);
    building_spawn(world, 1, YARD, 4, 4, true, false, true);
    world_begin_mission(world);
    world->measured_ticks_per_second = 20;
    world->campaign.end_countdown = 40;
    world_tick(world);
    EXPECT(world->lost && world->campaign.decided && world->campaign.end_countdown == 0 && !world->campaign.ended);
    world_tick(world);
    EXPECT(world->campaign.ended);
    free(world);

    MissionFile *mission = make_mission();
    mission->event_count = 1;
    mission->events[0].action = ACTION_LOSE;
    mission->events[0].condition_count = 1;       /* TIMER > 5: lost in tick 6 */
    mission->events[0].condition[0] = 0;
    world = make_world(data, mission);
    world->measured_ticks_per_second = 10;
    world_begin_mission(world);
    for (int i = 0; i < 6; i++) world_tick(world);
    /* armed in tick 5 with 2 x 10 and counted once in tick 6 */
    EXPECT(world->lost && world->campaign.end_countdown == 19);
    for (int i = 0; i < 19; i++) world_tick(world);
    EXPECT(world->campaign.end_countdown == 0 && !world->campaign.ended);
    world_tick(world);
    EXPECT(world->campaign.ended);
    free(world);
    free(mission);
    free(data);
}

/* 0x43cef0: a side without a base whose ground units are all cloaked has
   the first one decloaked on its tick & 7. */
static void test_expose_cloaked_remnant(void)
{
    GameData *data = make_data();
    MissionFile *mission = make_mission();
    mission->event_count = 0;
    World *world = make_world(data, mission);
    uint16_t first = unit_spawn(world, 2, TANK, 10, 10, 10, 10, 0, 0);
    uint16_t second = unit_spawn(world, 2, TANK, 12, 10, 12, 10, 0, 0);
    Unit *a = &side_object(&world->sides[2], first)->as.unit;
    Unit *b = &side_object(&world->sides[2], second)->as.unit;
    a->flags |= UNIT_HIDDEN;
    b->flags |= UNIT_HIDDEN;
    world->ticks = 1;
    campaign_expose_cloaked_remnant(world);     /* side 1's turn */
    EXPECT((a->flags & UNIT_HIDDEN) && (b->flags & UNIT_HIDDEN));
    world->ticks = 2;
    campaign_expose_cloaked_remnant(world);
    EXPECT(!(a->flags & UNIT_HIDDEN) && a->cloak_timer == 22 && (b->flags & UNIT_HIDDEN));
    /* one visible unit is enough */
    campaign_expose_cloaked_remnant(world);
    EXPECT(b->flags & UNIT_HIDDEN);
    free(world);
    free(mission);
    free(data);
}

/* 0x43b97f..0x43b98d: the result byte of each slot is compared with the
   raw negate byte, so a negate byte other than 0 or 1 never blocks the
   event; a slot is a signed byte, and an index outside the conditions
   reads result 0 (the original's stack bytes there are uninitialised). */
static void test_event_negate_bytes(void)
{
    GameData *data = make_data();
    MissionFile *mission = make_mission();
    mission->condition_count = 1;                /* condition 0: FLAG, always 0 */
    mission->conditions[0].type = CONDITION_FLAG;
    mission->conditions[0].value = 0;
    MissionEvent *e = mission->events;
    memset(e, 0, sizeof mission->events);
    /* event 0: negate byte 2 on a false condition still fires */
    e[0].action = ACTION_SET_FLAG; e[0].side = 10; e[0].value = 3;
    e[0].condition_count = 1; e[0].condition[0] = 0; e[0].negate[0] = 2;
    /* event 1: slot -1 reads result 0; negate 0 blocks it */
    e[1].action = ACTION_SET_FLAG; e[1].side = 11; e[1].value = 4;
    e[1].condition_count = 1; e[1].condition[0] = -1; e[1].negate[0] = 0;
    /* event 2: slot -1 with negate 1 fires */
    e[2].action = ACTION_SET_FLAG; e[2].side = 12; e[2].value = 5;
    e[2].condition_count = 1; e[2].condition[0] = -1; e[2].negate[0] = 1;
    mission->event_count = 3;
    World *world = make_world(data, mission);
    world_tick(world);
    EXPECT(world->campaign.conditions[10].value == 3);
    EXPECT(world->campaign.conditions[11].value == 0);
    EXPECT(world->campaign.conditions[12].value == 5);
    free(world);
    free(mission);
    free(data);
}

int main(void)
{
    test_enter_output_directory();
    test_event_negate_bytes();
    test_add_units_spread();
    test_events();
    test_outcome_and_save();
    test_timer_operators();
    test_casualties();
    test_event_actions();
    test_status_schedule();
    test_automatic_outcome();
    test_crate_limit_gates_stalemate();
    test_expose_cloaked_remnant();
    return 0;
}
