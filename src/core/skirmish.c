#include "core/skirmish.h"

#include "core/building.h"
#include "core/map.h"
#include "core/unit.h"
#include "data/templates.h"

#include <stdlib.h>
#include <math.h>
#include <string.h>

#define PLACEMENT_RADIUS 6
#define MAX_PLAYERS 6            /* six unique colours exist (0..7 without 4 and 7) */

static const int COMPUTER_CASH[3] = {7000, 10500, 14000};

void skirmish_options_default(SkirmishOptions *options)
{
    memset(options, 0, sizeof *options);
    options->starting_units = 6;
    options->tech_level = 7;
    options->credits = 7000;
    options->opponents = 1;
    options->player_house = 0;
    options->difficulty = 1;
    options->crates = true;
    options->worms = 1;
}

/* 0x4a2ce0: the nearest free drivable cell within the radius, the centre first. */
static bool free_square_near(World *world, int centre_x, int centre_y, int radius, int *out_x, int *out_y)
{
    for (int r = 0; r <= radius; r++) {
        for (int dy = -r; dy <= r; dy++) {
            for (int dx = -r; dx <= r; dx++) {
                if (abs(dx) != r && abs(dy) != r) continue;     /* the ring only */
                int x = centre_x + dx, y = centre_y + dy;
                if (!map_contains(&world->map, x, y)) continue;
                uint32_t flags = map_cell(&world->map, x, y)->flags;
                if (flags & (CELL_VEHICLE_OR_BUILDING | CELL_BUILDING | CELL_INFANTRY_SLOTS)) continue;
                if (!(flags & CELL_DRIVE_ON)) continue;
                *out_x = x;
                *out_y = y;
                return true;
            }
        }
    }
    return false;
}

/* 0x452ded..0x452f15: the first player (the local side) takes a random
   flag (rand() % flag count); every later player takes the free flag
   whose nearest taken flag is farthest away, the distance being the
   square root truncated to an integer, the first flag winning a tie. */
static void assign_flags(World *world, int players, int chosen[])
{
    bool used[MAX_FLAGS] = {false};
    for (int p = 0; p < players; p++) {
        int best = -1;
        if (p == 0) {
            if (world->flag_count > 0) best = rng_next(&world->rng) % world->flag_count;
        } else {
            long best_distance = 0;
            for (int f = 0; f < world->flag_count; f++) {
                if (used[f]) continue;
                long nearest = 0xfffff;
                for (int q = 0; q < world->flag_count; q++) {
                    if (!used[q]) continue;
                    long dx = world->flag_x[f] - world->flag_x[q];
                    long dy = world->flag_y[f] - world->flag_y[q];
                    long distance = (long)sqrt((double)(dx * dx + dy * dy));
                    if (distance < nearest) nearest = distance;
                }
                if (nearest > best_distance) {
                    best = f;
                    best_distance = nearest;
                }
            }
        }
        chosen[p] = best;
        if (best >= 0) used[best] = true;
    }
}

static void place_side(World *world, int side_index, int flag, const SkirmishOptions *options)
{
    Side *side = &world->sides[side_index];
    const Templates *templates = &world->data->templates;
    int flag_x = world->flag_x[flag], flag_y = world->flag_y[flag];
    int x, y;
    /* the MCV at the flag (template 0x776d91 + side * 0x100 through the house version) */
    int mcv_type = templates_find_unit_type(templates, "MCV");
    int mcv = mcv_type >= 0 ? unit_house_version(world, side, mcv_type) : -1;
    if (mcv >= 0 && free_square_near(world, flag_x, flag_y, PLACEMENT_RADIUS, &x, &y)) {
        unit_spawn(world, side_index, mcv, x, y, x, y, 0, 0);
    }
    int tech = options->tech_level;
    if (tech < 0) tech = 0;
    if (tech > 9) tech = 9;
    int count = options->starting_units > 10 ? 10 : options->starting_units;
    for (int i = 0; i < count; i++) {
        const StartingUnit *entry = &world->data->starting_units[tech][i];
        int house = side->house < 3 ? side->house : 0;    /* "Illegal side!" for the others */
        int template_index = entry->template_by_house[house];
        if (template_index == 0xff) continue;
        int type_id = templates->units[template_index].type_id;
        int version = unit_house_version(world, side, type_id);
        if (version < 0) version = template_index;
        int target_x = flag_x + entry->dx, target_y = flag_y + entry->dy;
        if (target_x < 0) target_x = 0;
        if (target_y < 0) target_y = 0;
        if (target_x > world->map.width - 1) target_x = world->map.width - 1;
        if (target_y > world->map.height - 1) target_y = world->map.height - 1;
        if (free_square_near(world, target_x, target_y, PLACEMENT_RADIUS, &x, &y)) {
            unit_spawn(world, side_index, version, x, y, x, y, 0, 0);
        }
    }
}

void skirmish_setup(World *world, const SkirmishOptions *options)
{
    int players = 1 + options->opponents;
    if (players > MAX_PLAYERS) players = MAX_PLAYERS;
    if (players > world->flag_count) players = world->flag_count;
    if (players < 1) return;
    /* houses: the player's choice, random for the computer; unique random colours 0..7 without 4 and 7 */
    static const uint8_t COLOURS[MAX_PLAYERS] = {0, 1, 2, 3, 5, 6};
    uint8_t order[MAX_PLAYERS];
    memcpy(order, COLOURS, sizeof order);
    for (int i = MAX_PLAYERS - 1; i > 0; i--) {
        int j = rng_next(&world->rng) % (i + 1);
        uint8_t swap = order[i];
        order[i] = order[j];
        order[j] = swap;
    }
    /* the player keeps the chosen colour; it swaps places with whoever drew it */
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (order[i] == options->player_colour) {
            order[i] = order[0];
            order[0] = (uint8_t)options->player_colour;
            break;
        }
    }
    for (int s = 0; s < SIDE_COUNT; s++) {
        Side *side = &world->sides[s];
        if (s < players) {
            side->house = (uint8_t)(s == 0 ? options->player_house % 3 : rng_next(&world->rng) % 3);
            side->colour = order[s];
            side->tech_level = (uint8_t)options->tech_level;
            side->starting_cash = s == 0 ? options->credits : COMPUTER_CASH[options->difficulty >= 0 && options->difficulty < 3 ? options->difficulty : 1];
            side->cash = side->starting_cash;
        } else {
            side->active = false;      /* unused sides take no part */
        }
    }
    world->local_side = 0;
    world->crates_enabled = options->crates;
    world->worms_option = (uint8_t)options->worms;
    int chosen[MAX_PLAYERS];
    assign_flags(world, players, chosen);
    for (int p = 0; p < players; p++) {
        if (chosen[p] < 0) continue;
        world->sides[p].active = true;
        place_side(world, p, chosen[p], options);
    }
    /* computer control: the practice record of side 0 drives every computer side;
       the player's own record (marked active in _PRAC.MIS) stays off */
    for (int s = 0; s < SIDE_COUNT; s++) world->opponents[s].active = false;
    for (int p = 1; p < players; p++) {
        memcpy(world->opponents[p].params, world->opponents[0].params, sizeof world->opponents[p].params);
        world->opponents[p].active = true;
        world_activate_opponent(world, p);
    }
}
