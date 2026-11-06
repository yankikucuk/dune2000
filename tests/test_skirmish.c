/* Skirmish set-up (spec 3.1, 0x452e40..0x4530b4): start flags, the MCV,
   the TECHPOS starting units, option overrides and computer control. */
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
    skirmish_setup(world, &options);

    /* three sides active with the option overrides */
    EXPECT(world->sides[0].active && world->sides[1].active && world->sides[2].active && !world->sides[3].active);
    EXPECT(world->sides[0].house == 1 && world->sides[0].colour == 5 && world->sides[0].tech_level == 3);
    EXPECT(world->sides[0].cash == 4000 && world->sides[1].cash == 14000 && world->sides[2].cash == 14000);
    EXPECT(world->sides[1].house < 3 && world->sides[1].colour != 5 && world->sides[1].colour != world->sides[2].colour);
    EXPECT(world->sides[1].colour != 4 && world->sides[1].colour != 7);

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
    EXPECT(world->crates_enabled && world->local_side == 0);

    /* more opponents than flags: capped at the flag count */
    World *crowded = make_world(data);
    options.opponents = 7;
    skirmish_setup(crowded, &options);
    int active = 0;
    for (int s = 0; s < SIDE_COUNT; s++) active += crowded->sides[s].active;
    EXPECT(active == 4);

    free(crowded);
    free(world);
    free(data);
    printf("skirmish ok\n");
    return 0;
}
