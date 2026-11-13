/* Skirmish start: the slot colours of GameLoop 0x432328, the option
   overrides of LoadObjectives 0x437a5b and SetupMission 0x452c7e..0x4531ae
   (computer houses, start flags, the MCV, the TECHPOS starting units,
   computer control). */
#include "core/skirmish.h"
#include "core/shroud.h"
#include "core/unit.h"
#include "core/rng.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

enum { MCV_TEMPLATE = 0, TRIKE = 1, QUAD = 2 };

static GameData *make_data(void)
{
    GameData *data = calloc(1, sizeof *data);
    Templates *t = &data->templates;
    t->unit_count = 3;
    for (int i = 0; i < 3; i++) {
        t->units[i].hit_points = 100;
        t->units[i].speed = 1 << 16;
        t->units[i].primary_weapon = 0xff;
        t->units[i].turret_element = -1;
        t->units[i].house_mask = 0xff;
        t->units[i].type_id = (uint8_t)i;
        for (int f = 0; f < 32; f++) t->units[i].facing_frame[f] = (uint8_t)f;
    }
    t->units[MCV_TEMPLATE].special_kind = KIND_MCV;
    t->unit_type_name_count = 3;
    snprintf(t->unit_type_names[0], NAME_FIELD, "MCV");
    snprintf(t->unit_type_names[1], NAME_FIELD, "TRIKE");
    snprintf(t->unit_type_names[2], NAME_FIELD, "QUAD");
    for (int i = 0; i < 86; i++) t->special_ids[i] = 0xff;
    for (int i = 0; i < 8; i++) for (int c = 0; c < 4; c++) data->speed.factor[i][c] = 1.0f;
    /* tech row 3: two trikes and a quad around the flag, the rest empty */
    for (int tech = 0; tech < 10; tech++)
        for (int i = 0; i < 10; i++) memset(data->starting_units[tech][i].template_by_house, 0xff, 3);
    data->starting_units[3][0] = (StartingUnit){{TRIKE, TRIKE, TRIKE}, 2, 0};
    data->starting_units[3][1] = (StartingUnit){{TRIKE, QUAD, TRIKE}, -2, 0};
    data->starting_units[3][2] = (StartingUnit){{QUAD, QUAD, QUAD}, 0, 2};
    return data;
}

static World *make_world(GameData *data)
{
    World *world = calloc(1, sizeof *world);
    world_init(world, data, 7);
    world->map.width = 40;
    world->map.height = 40;
    for (int i = 0; i < 40 * 40; i++) {
        world->map.cells[i].flags = CELL_SAND | CELL_WALK_ON | CELL_DRIVE_ON | CELL_BUILD_ON;
        world->map.cells[i].shroud = SHROUD_INITIAL;
    }
    /* four start flags in the corners (special 23) */
    map_cell(&world->map, 3, 3)->special = 23;
    map_cell(&world->map, 36, 3)->special = 23;
    map_cell(&world->map, 3, 36)->special = 23;
    map_cell(&world->map, 36, 36)->special = 23;
    world_start(world, NULL, 0, GAME_SKIRMISH, 1);
    return world;
}

static int count_units(const World *world, int side, int template_index)
{
    int count = 0;
    const Side *s = &world->sides[side];
    for (uint16_t i = s->lists[OBJECT_UNIT].head; i != NO_OBJECT; i = s->pool[i].next) {
        if (template_index < 0 || s->pool[i].as.unit.template_index == template_index) count++;
    }
    return count;
}

int main(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    EXPECT(world->flag_count == 4 && world->flag_x[0] == 3 && world->flag_y[1] == 3 && world->flag_x[3] == 36);

    SkirmishOptions options;
    skirmish_options_default(&options);
    EXPECT(options.starting_units == 6 && options.tech_level == 7 && options.credits == 7000 && options.opponents == 1);
    options.tech_level = 3;
    options.starting_units = 2;        /* only the first two TECHPOS entries */
    options.opponents = 2;
    options.player_house = 1;          /* Harkonnen */
    options.player_colour = 5;
    options.credits = 4000;
    options.difficulty = 2;
    options.worms = 3;
    skirmish_setup(world, &options);
    EXPECT(world->worms_option == 3);    /* gWormLimit 0x6b2378 keeps the count */

    /* every side stays in use; all eight take the option overrides */
    for (int s = 0; s < SIDE_COUNT; s++) EXPECT(world->sides[s].active && world->sides[s].tech_level == 3);
    EXPECT(world->sides[0].house == 1);
    EXPECT(world->sides[0].cash == 4000 && world->sides[1].cash == 14000 && world->sides[7].cash == 14000);
    EXPECT(world->sides[1].house < 3 && world->sides[2].house < 3 && world->sides[3].house == 3 && world->sides[7].house == 7);

    /* an MCV and the two starting units per side; the Harkonnen column gives a quad as the second one */
    for (int s = 0; s < 3; s++) {
        EXPECT(count_units(world, s, MCV_TEMPLATE) == 1);
        EXPECT(count_units(world, s, -1) == 3);
    }
    EXPECT(count_units(world, 0, QUAD) == 1 && count_units(world, 0, TRIKE) == 1);

    /* the player's MCV stands at a flag; the other sides took the flags farthest away */
    const Side *player = &world->sides[0];
    const Unit *mcv = NULL;
    for (uint16_t i = player->lists[OBJECT_UNIT].head; i != NO_OBJECT; i = player->pool[i].next) {
        if (player->pool[i].as.unit.template_index == MCV_TEMPLATE) mcv = &player->pool[i].as.unit;
    }
    /* the player's flag is random (0x452df1); the MCV stands on the first
       cell of the square spiral around it, one step west, never on the
       flag itself (0x4a2ce0) */
    bool beside_flag = false;
    for (int f = 0; f < world->flag_count; f++) {
        if (mcv != NULL && mcv->tile_x == world->flag_x[f] - 1 && mcv->tile_y == world->flag_y[f]) beside_flag = true;
    }
    EXPECT(beside_flag);
    const Side *second = &world->sides[1];
    const Unit *other = &second->pool[second->lists[OBJECT_UNIT].head].as.unit;
    EXPECT(abs(other->tile_x - mcv->tile_x) > 20 || abs(other->tile_y - mcv->tile_y) > 20);
    /* different seeds put the player on different flags */
    bool flag_seen[4] = {false};
    for (uint32_t seed = 1; seed <= 16; seed++) {
        World *again = make_world(data);
        rng_seed(&again->rng, seed);
        skirmish_setup(again, &options);
        const Side *me = &again->sides[0];
        for (uint16_t i = me->lists[OBJECT_UNIT].head; i != NO_OBJECT; i = me->pool[i].next) {
            const Unit *unit = &me->pool[i].as.unit;
            if (unit->template_index != MCV_TEMPLATE) continue;
            for (int f = 0; f < 4; f++) {
                if (unit->tile_x == again->flag_x[f] - 1 && unit->tile_y == again->flag_y[f]) flag_seen[f] = true;
            }
        }
        free(again);
    }
    EXPECT(flag_seen[0] + flag_seen[1] + flag_seen[2] + flag_seen[3] >= 2);

    /* the computer sides are under control, the player is not */
    EXPECT(!world->opponents[0].active && world->opponents[1].active && world->opponents[2].active);
    EXPECT(world->local_side == 0);

    /* more players than flags: once no flag is free the later sides keep
       the last choice (0x452e1c), so sides 4..7 share side 3's flag */
    World *crowded = make_world(data);
    options.opponents = 7;
    skirmish_setup(crowded, &options);
    for (int s = 0; s < SIDE_COUNT; s++) EXPECT(count_units(crowded, s, MCV_TEMPLATE) == 1);
    const Unit *third_mcv = &crowded->sides[3].pool[crowded->sides[3].lists[OBJECT_UNIT].head].as.unit;
    const Unit *last_mcv = &crowded->sides[7].pool[crowded->sides[7].lists[OBJECT_UNIT].head].as.unit;
    EXPECT(abs(third_mcv->tile_x - last_mcv->tile_x) <= 3 && abs(third_mcv->tile_y - last_mcv->tile_y) <= 3);

    /* the slot colours: slot 0 keeps the player's, slots 1..5 draw rand & 7
       until neither 4 nor 7 nor an earlier slot's colour (0x43236c..0x432465) */
    World *coloured = make_world(data);
    rng_seed(&coloured->rng, 99);
    Rng replay = coloured->rng;
    options.player_colour = 2;
    skirmish_choose_colours(coloured, &options);
    uint8_t expected[SKIRMISH_COLOUR_SLOTS] = {2};
    for (int slot = 1; slot < SKIRMISH_COLOUR_SLOTS; slot++) {
        for (;;) {
            uint8_t colour = (uint8_t)(rng_next(&replay) & 7);
            if (colour == 4 || colour == 7) continue;
            bool used = false;
            for (int earlier = 0; earlier < slot; earlier++) used = used || expected[earlier] == colour;
            if (!used) {
                expected[slot] = colour;
                break;
            }
        }
    }
    for (int slot = 0; slot < SKIRMISH_COLOUR_SLOTS; slot++) EXPECT(coloured->sides[slot].colour == expected[slot]);
    /* sides 6 and 7 have no player slot: colour 0 (0x44ad04, rig round 2) */
    EXPECT(coloured->sides[6].colour == 0 && coloured->sides[7].colour == 0);
    EXPECT(coloured->rng.seed == replay.seed);
    free(coloured);

    /* the crate limit (0x4325ee): NumberOfCrates with crates on, 0 with
       crates off (0x4305b8), so the stalemate rule of CheckEvents can apply */
    data->vars.number_of_crates = 5;
    World *crates_on = make_world(data);
    options.opponents = 1;
    options.crates = true;
    skirmish_setup(crates_on, &options);
    EXPECT(crates_on->crate_limit == 5);
    World *crates_off = make_world(data);
    options.crates = false;
    skirmish_setup(crates_off, &options);
    EXPECT(crates_off->crate_limit == 0);
    free(crates_on);
    free(crates_off);

    free(crowded);
    free(world);
    free(data);
    printf("skirmish ok\n");
    return 0;
}
