#include "core/skirmish.h"

#include "core/building.h"
#include "core/map.h"
#include "core/movement.h"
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
    /* 0x452efd: the MCV (template 0x776d91 + side * 0x100 through the house
       version) on the first free cell of the square spiral around the flag
       (0x4a2ce0, radius 6; the flag's own cell is never taken). The result
       of the search is not checked: with no free cell the MCV is added on
       the flag itself. */
    int mcv_type = templates_find_unit_type(templates, "MCV");
    int mcv = mcv_type >= 0 ? unit_house_version(world, side, mcv_type) : -1;
    if (mcv >= 0) {
        int x = flag_x, y = flag_y;
        movement_free_cell_spiral(world, &x, &y, PLACEMENT_RADIUS);
        unit_spawn(world, side_index, mcv, x, y, x, y, 0, 0);
    }
    int tech = options->tech_level;
    if (tech < 0) tech = 0;
    if (tech > 9) tech = 9;
    int count = options->starting_units > 10 ? 10 : options->starting_units;
    for (int i = 0; i < count; i++) {
        const StartingUnit *entry = &world->data->starting_units[tech][i];
        int house = side->house < 3 ? side->house : 0;    /* "Illegal side!" for the others */
        /* 0x452fa4: an entry is empty when its first (Atreides) column is 0xff */
        if (entry->template_by_house[0] == 0xff) continue;
        int template_index = entry->template_by_house[house];
        int type_id = templates->units[template_index].type_id;
        int version = unit_house_version(world, side, type_id);
        if (version < 0) version = template_index;
        int target_x = flag_x + entry->dx, target_y = flag_y + entry->dy;
        if (target_x < 0) target_x = 0;
        if (target_y < 0) target_y = 0;
        if (target_x > world->map.width - 1) target_x = world->map.width - 1;
        if (target_y > world->map.height - 1) target_y = world->map.height - 1;
        /* 0x453066: the same spiral around flag + TECHPOS offset, again
           without checking the result */
        int x = target_x, y = target_y;
        movement_free_cell_spiral(world, &x, &y, PLACEMENT_RADIUS);
        unit_spawn(world, side_index, version, x, y, x, y, 0, 0);
    }
}

/* 0x4530b4: after each player's units the map's sandworm units are added
   where the map puts them, while the running count of worms met (kept
   across the players) does not exceed the worms option. The count is not
   reset per player, so with more worms allowed than the map holds the
   next player's pass adds the first worms a second time on the same cells. */
static void place_worms(World *world, int allowed, int *seen)
{
    for (int i = 0; i < world->preplaced_count; i++) {
        const PreplacedObject *object = &world->preplaced[i];
        if (!tile_data_is_unit(object->tile_data)) continue;
        int side = (int)(object->tile_data >> 16) & 7;
        int template_index = unit_house_version(world, &world->sides[side], (int)(object->tile_data & 0xff));
        if (template_index < 0 || world->data->templates.units[template_index].special_kind != KIND_SANDWORM) continue;
        (*seen)++;
        if (*seen > allowed) continue;
        unit_spawn(world, side, template_index, object->x, object->y, object->x, object->y, 0, 0);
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
    int worms_seen = 0;
    for (int p = 0; p < players; p++) {
        if (chosen[p] < 0) continue;
        world->sides[p].active = true;
        place_side(world, p, chosen[p], options);
        place_worms(world, options->worms, &worms_seen);
    }
    /* computer control (0x452c8e..0x452d4f): every record is switched off,
       records 1..7 become copies of record 0 of _PRAC.MIS with their own
       side byte, and the computer sides - the sides after the human ones -
       are switched on; ActivateAI then runs for them in side order */
    for (int s = 0; s < SIDE_COUNT; s++) world->opponents[s].active = false;
    for (int s = 1; s < SIDE_COUNT; s++) opponent_copy_record(&world->opponents[s], &world->opponents[0]);
    for (int p = 1; p < players; p++) {
        world->opponents[p].active = true;
        world_activate_opponent(world, p);
    }
}
