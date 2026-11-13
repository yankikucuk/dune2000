#include "core/skirmish.h"

#include "core/building.h"
#include "core/map.h"
#include "core/movement.h"
#include "core/unit.h"
#include "data/templates.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* FindCellSpiral radius of the MCV and the starting units (0x452f29, 0x453071). */
#define PLACEMENT_RADIUS 6

/* The MCV is looked for among the first 60 unit templates (0x452d82). */
#define MCV_SEARCH_TEMPLATES 60

/* gTechPos_6b13c8: 100 records of five bytes, ten per tech level. */
#define TECHPOS_RECORDS 100
#define TECHPOS_PER_LEVEL 10

/* Colour values the slot draw rejects (0x43238a): 4 and 7. */
#define REJECTED_COLOUR_A 4
#define REJECTED_COLOUR_B 7

/* Computer sides' money by the word 0x4e3084 (LoadObjectives 0x437a95..0x437ac6). */
static const int32_t COMPUTER_CASH_BY_LEVEL[3] = {7000, 10500, 14000};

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

/* rand & 7, drawn again while it is 4 or 7 (0x43236c..0x43238f). */
static uint8_t draw_colour(World *world)
{
    uint8_t colour = (uint8_t)(rng_next(&world->rng) & 7);
    while (colour == REJECTED_COLOUR_A || colour == REJECTED_COLOUR_B) colour = (uint8_t)(rng_next(&world->rng) & 7);
    return colour;
}

/* An earlier slot, or the player's slot, already has the colour (0x4323a5..0x4323cc). */
static bool colour_taken(const uint8_t colours[], int slot, uint8_t colour)
{
    for (int earlier = 0; earlier < slot; earlier++) {
        if (colours[earlier] == colour || colours[0] == colour) return true;
    }
    return false;
}

void skirmish_choose_colours(World *world, const SkirmishOptions *options)
{
    /* GameLoop 0x432328..0x43246f: slot 0 (gSideId 0) keeps the chosen
       colour; every other slot of the six draws until its colour is
       neither 4 nor 7 and not used by an earlier slot */
    uint8_t colours[SKIRMISH_COLOUR_SLOTS];
    colours[0] = (uint8_t)options->player_colour;
    for (int slot = 1; slot < SKIRMISH_COLOUR_SLOTS; slot++) {
        uint8_t colour = draw_colour(world);
        while (colour_taken(colours, slot, colour)) colour = draw_colour(world);
        colours[slot] = colour;
    }
    for (int slot = 0; slot < SKIRMISH_COLOUR_SLOTS; slot++) world->sides[slot].colour = colours[slot];
    /* SetupSideColours (0x44ad04) reads every side's colour from its player
       slot (0x6b1dbd + side * 0x3c) in a skirmish; slots 6 and 7 are never
       filled, so those sides get colour 0 */
    for (int side = SKIRMISH_COLOUR_SLOTS; side < SIDE_COUNT; side++) world->sides[side].colour = 0;
}

/* LoadObjectives 0x437a19..0x437ac6 for a skirmish: the houses chosen in
   the menu survive the read of _PRAC.MIS (side 0 the player's house, the
   others their index, 0x43232a..0x432339), every side gets the tech level
   and the credits of the options, and every side but the player's the
   computer money of the difficulty word. */
static void apply_options(World *world, const SkirmishOptions *options)
{
    int level = options->difficulty >= 0 && options->difficulty < 3 ? options->difficulty : 0;
    for (int s = 0; s < SIDE_COUNT; s++) {
        Side *side = &world->sides[s];
        side->house = (uint8_t)(s == 0 ? options->player_house : s);
        side->tech_level = (uint8_t)options->tech_level;
        side->starting_cash = options->credits;
        if (s != world->local_side) side->starting_cash = COMPUTER_CASH_BY_LEVEL[level];
        side->cash = side->starting_cash;
    }
}

/* 0x452e1c..0x452ee9: the free flag whose nearest taken flag is farthest
   away, (int)sqrt(dx * dx + dy * dy) compared unsigned; a tie keeps the
   lower index and with no free flag the previous choice stays. */
static int farthest_free_flag(const World *world, const bool taken[], int previous)
{
    uint32_t best = 0;
    int chosen = previous;
    for (int f = 0; f < world->flag_count; f++) {
        if (taken[f]) continue;
        uint32_t nearest = 0xfffff;
        for (int g = 0; g < world->flag_count; g++) {
            if (f == g || !taken[g]) continue;
            int dx = world->flag_x[f] - world->flag_x[g];
            int dy = world->flag_y[f] - world->flag_y[g];
            uint32_t distance = (uint32_t)(int64_t)sqrt((double)(dx * dx + dy * dy));
            if (distance < nearest) nearest = distance;
        }
        if (nearest > best) {
            best = nearest;
            chosen = f;
        }
    }
    return chosen;
}

/* 0x452d6f..0x452d92: the last template of class 6 among the first 60. */
static int mcv_template(const Templates *templates)
{
    int found = -1;
    int count = templates->unit_count < MCV_SEARCH_TEMPLATES ? templates->unit_count : MCV_SEARCH_TEMPLATES;
    for (int t = 0; t < count; t++) {
        if (templates->units[t].special_kind == KIND_MCV) found = t;
    }
    return found;
}

/* 0x452ef0..0x453096: the MCV of the side's house beside the flag, then
   the TECHPOS entries of the start tech level, each at the spiral cell
   around flag + offset (clamped to the map). The results of the spiral
   search are not checked (FindCellSpiral 0x4a2ce0): with no free cell the
   unit is added on the cell asked for. */
static void place_side(World *world, int side_index, int flag, int mcv, const SkirmishOptions *options)
{
    Side *side = &world->sides[side_index];
    const Templates *templates = &world->data->templates;
    int flag_x = world->flag_x[flag], flag_y = world->flag_y[flag];
    int x = flag_x, y = flag_y;
    movement_free_cell_spiral(world, &x, &y, PLACEMENT_RADIUS);
    int mcv_version = unit_house_version(world, side, templates->units[mcv].type_id);    /* group +0x1 (0x776d91) */
    if (mcv_version >= 0) unit_spawn(world, side_index, mcv_version, x, y, x, y, 0, 0);
    const StartingUnit *records = &world->data->starting_units[0][0];
    for (int k = 0; k < options->starting_units; k++) {
        /* record (level * 10 + k): an entry past the level is the next level's */
        int record = options->tech_level * TECHPOS_PER_LEVEL + k;
        if (record < 0 || record >= TECHPOS_RECORDS) break;
        const StartingUnit *entry = &records[record];
        if (entry->template_by_house[0] == 0xff) continue;    /* 0x452fa4: the house-0 group decides */
        int target_x = flag_x + entry->dx, target_y = flag_y + entry->dy;
        if (target_x < 0) target_x = 0;
        if (target_y < 0) target_y = 0;
        if (target_x > world->map.width - 1) target_x = world->map.width - 1;
        if (target_y > world->map.height - 1) target_y = world->map.height - 1;
        int house = side->house < 3 ? side->house : 0;    /* "Illegal side!" ends the original (0x45304e) */
        int version = unit_house_version(world, side, entry->template_by_house[house]);    /* bytes 0..2: groups */
        x = target_x;
        y = target_y;
        movement_free_cell_spiral(world, &x, &y, PLACEMENT_RADIUS);
        if (version >= 0) unit_spawn(world, side_index, version, x, y, x, y, 0, 0);
    }
}

/* 0x4530b4: after each player's units the map's sandworm units are added
   where the map puts them, while the running count of worms met (kept
   across the players) does not exceed the worms option. The count is not
   reset per player, so with more worms allowed than the map holds the
   next player's pass adds the first worms a second time on the same cells
   (original defect, kept). */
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
    apply_options(world, options);
    world->local_side = 0;
    /* GameLoop 0x4325ee: crates off leave the limit 0 (0x4305b8); with
       CratesPerPlayer the limit is NumberOfCrates times the player count
       (a byte product, the count 1 in a skirmish), else NumberOfCrates */
    const GameVars *vars = &world->data->vars;
    world->crate_limit = 0;
    if (options->crates) {
        world->crate_limit = vars->crates_per_player ? (uint8_t)((int8_t)vars->number_of_crates * 1)
                                                     : vars->number_of_crates;
    }
    world->worms_option = (uint8_t)options->worms;
    /* 0x452c7e..0x452d4f: one human player; every opponent record loses
       its computer flag (+1), records 1..7 become copies of record 0 with
       their own index, and the sides after the player are computer sides
       with a random house */
    int players = 1;
    for (int s = 0; s < SIDE_COUNT; s++) {
        world->opponents[s].params[1] = 0;
        world->opponents[s].active = false;
    }
    for (int s = 1; s < SIDE_COUNT; s++) opponent_copy_record(&world->opponents[s], &world->opponents[0]);
    int total = players + options->opponents;
    if (total > SIDE_COUNT) total = SIDE_COUNT;    /* 'totalPlayers has silly value' ends the original */
    for (int s = players; s < total; s++) {
        world->sides[s].house = (uint8_t)(rng_next(&world->rng) % 3);
        world->opponents[s].params[0] = (uint8_t)s;
        world->opponents[s].params[1] = 1;
        world->opponents[s].active = true;
    }
    int mcv = mcv_template(&world->data->templates);
    if (mcv < 0 || world->flag_count == 0) return;    /* 'There is no MCV!' / the flag check end the original */
    bool taken[MAX_FLAGS] = {false};
    int flag = 0;
    int worms_seen = 0;
    for (int p = 0; p < total; p++) {
        if (p == 0) flag = rng_next(&world->rng) % world->flag_count;    /* 0x452df1 */
        else flag = farthest_free_flag(world, taken, flag);
        taken[flag] = true;
        place_side(world, p, flag, mcv, options);
        place_worms(world, options->worms, &worms_seen);
    }
}
