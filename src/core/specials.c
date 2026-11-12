#include "core/specials.h"
#include "core/bullet.h"
#include "core/combat.h"
#include "core/explosion.h"
#include "core/world.h"
#include "core/credits.h"
#include "core/shroud.h"
#include "core/unit.h"

#include <stdlib.h>

#define FREE_CELL_MASK 0x7003f8u       /* bloom bursts need an empty cell */
#define CRATE_CELL_MASK 0x73f8u
#define CRATE_CELL_WANTED 0x6000u
#define BLOOM_TIMER_BASE 2000
#define BLOOM_TIMER_RANGE 1000
#define BLOOM_RESET_PUFFS 4

static const uint8_t CRATE_THRESHOLDS[6] = {50, 65, 70, 75, 95, 100};   /* 0x4dafd0 */

int specials_find_free(const SpecialTable *table)
{
    for (int i = 0; i < SPECIAL_COUNT; i++) {
        if (!table->entries[i].active) {
            return i;
        }
    }
    return NO_SPECIAL;
}

int specials_add(World *world, int x, int y, int32_t timer, int stage, int puff_count, int bursts)
{
    int index = specials_find_free(&world->specials);
    if (index == NO_SPECIAL) {
        return NO_SPECIAL;
    }
    SpecialEntry *entry = &world->specials.entries[index];
    entry->active = 1;
    entry->x = (uint8_t)x;
    entry->y = (uint8_t)y;
    entry->timer = timer;
    entry->stage = (uint8_t)stage;
    entry->puff_count = (uint8_t)puff_count;
    entry->bursts_left = (uint8_t)bursts;
    map_cell(&world->map, x, y)->flags |= CELL_SPECIAL;
    return index;
}

int specials_add_random_crate(World *world)
{
    Map *map = &world->map;
    int x, y;
    do {
        x = rng_next(&world->rng) % map->width;
        y = rng_next(&world->rng) % map->height;
    } while ((map_cell(map, x, y)->flags & CRATE_CELL_MASK) != CRATE_CELL_WANTED);
    int roll = rng_next(&world->rng) % 100;
    int type = CRATE_UNSUPPORTED;
    for (int i = 0; i < 6; i++) {
        if (CRATE_THRESHOLDS[i] > roll) {
            type = i;
            break;
        }
    }
    return specials_add(world, x, y, CRATE_LIFETIME, type, 0, 0);
}

static int32_t bloom_timer(World *world)
{
    return BLOOM_TIMER_BASE + rng_next(&world->rng) % BLOOM_TIMER_RANGE;
}

/* 0x436da0: after a burst, start over or deactivate. */
static void bloom_reset(World *world, SpecialEntry *entry)
{
    if (entry->bursts_left != 0) {
        entry->bursts_left--;
        entry->puff_count = BLOOM_RESET_PUFFS;
        entry->timer = bloom_timer(world);
        entry->stage = BLOOM_FIRST_STAGE;
    } else {
        entry->active = 0;
        map_cell(&world->map, entry->x, entry->y)->flags &= ~(uint32_t)CELL_SPECIAL;
    }
}

void specials_spread_spice(World *world, int x, int y, int radius)
{
    int bursts = 2 * radius * radius;
    int side = world->local_side;
    for (int i = 0; i < bursts; i++) {
        int facing = rng_next(&world->rng) & 0x1f;
        int delay = rng_next(&world->rng) & 0xf;
        int distance = rng_next(&world->rng) % radius;
        /* the table values divided by 2048 towards zero (cdq / and 0x7ff / sar 11) */
        int target_x = x + world->trig.sine[facing][distance] / 2048;
        int target_y = y + world->trig.cosine[facing][distance] / 2048;
        if (target_x <= 0 || target_y <= 0 || target_x >= world->map.width || target_y >= world->map.height) {
            continue;
        }
        if ((map_cell(&world->map, target_x, target_y)->flags & (CELL_SAND | CELL_SPICE_MASK)) == 0) {
            continue;
        }
        side = world_next_active_side(world, side);
        /* the y jitter is drawn first (0x436d03, 0x436d1e) */
        int pixel_y = target_y * TILE_PIXELS + (rng_next(&world->rng) & 0x1f);
        int pixel_x = target_x * TILE_PIXELS + (rng_next(&world->rng) & 0x1f);
        bullet_spawn(world, side, world->data->templates.special_ids[SPECIAL_ID_SPICE_BULLET], delay, NO_OBJECT,
                     x * TILE_PIXELS + 16, y * TILE_PIXELS + 16, pixel_x, pixel_y, NO_OBJECT, NO_SIDE);
    }
    world_sound_at(world, 50, x, y);    /* S_SPICEMOUND */
}

static bool cell_is_free(const World *world, int x, int y)
{
    return (map_cell((Map *)&world->map, x, y)->flags & FREE_CELL_MASK) == 0;
}

void specials_tick(World *world)
{
    int crates = 0;
    for (int i = 0; i < SPECIAL_COUNT; i++) {
        SpecialEntry *entry = &world->specials.entries[i];
        if (!entry->active) {
            continue;
        }
        if (entry->stage < BLOOM_FIRST_STAGE) {
            crates++;
        }
        if (--entry->timer > 0) {
            continue;
        }
        if (entry->stage < BLOOM_FIRST_STAGE || entry->stage > BLOOM_LAST_STAGE) {
            entry->active = 0;        /* a crate expires */
            map_cell(&world->map, entry->x, entry->y)->flags &= ~(uint32_t)CELL_SPECIAL;
            continue;
        }
        if (entry->stage == BLOOM_LAST_STAGE) {
            if (cell_is_free(world, entry->x, entry->y)) {
                specials_spread_spice(world, entry->x, entry->y, 6);
                bloom_reset(world, entry);
            } else {
                entry->timer = bloom_timer(world);
            }
            continue;
        }
        if (cell_is_free(world, entry->x, entry->y)) {
            /* 0x4367e0: the puff belongs to side tick & 7 (the search for
               the next active side that precedes it is not used) and sits
               at the cell's top edge, x centred */
            entry->puff_count++;
            entry->stage++;
            int type = world->data->templates.special_ids[SPECIAL_ID_BLOOM_EXPLOSION];
            if (type != 0xff) {
                explosion_spawn_audible(world, (int)(world->ticks & 7), type, (entry->x * TILE_PIXELS + 16) << 16,
                                (entry->y * TILE_PIXELS) << 16, 0, 0, 0, 0, 0);
            }
        }
        entry->timer = bloom_timer(world);
    }
    if (world->crates_enabled && crates < world->crate_limit) {
        specials_add_random_crate(world);
    }
}

static int find_entry_at(const SpecialTable *table, int x, int y)
{
    for (int i = 0; i < SPECIAL_COUNT; i++) {
        const SpecialEntry *entry = &table->entries[i];
        if (entry->active && entry->x == x && entry->y == y) {
            return i;
        }
    }
    return NO_SPECIAL;
}

static void deactivate(World *world, SpecialEntry *entry)
{
    entry->active = 0;
    map_cell(&world->map, entry->x, entry->y)->flags &= ~(uint32_t)CELL_SPECIAL;
}

/* Crate type 4: a random unit template, rerolled for the kinds that cannot
   stand on the ground; infantry arrive as five. */
static void deliver_crate_unit(World *world, int side, int x, int y)
{
    const Templates *templates = &world->data->templates;
    int template_index = 0;
    for (int attempt = 0; attempt < 64; attempt++) {
        template_index = rng_next(&world->rng) % 24;
        if (template_index >= templates->unit_count) continue;
        int kind = templates->units[template_index].special_kind;
        if (kind != KIND_SANDWORM && kind != KIND_FRIGATE && kind != KIND_ORNITHOPTER && kind != KIND_CARRYALL
            && kind != KIND_DEATH_HAND) {
            break;
        }
    }
    int count = templates->units[template_index].infantry ? 5 : 1;
    for (int i = 0; i < count; i++) {
        unit_spawn(world, side, template_index, x, y, x, y, 0, 0);
    }
}

bool specials_enter_cell(World *world, int side_index, uint16_t unit_index, int x, int y)
{
    int index = find_entry_at(&world->specials, x, y);
    if (index == NO_SPECIAL) {
        return false;
    }
    SpecialEntry *entry = &world->specials.entries[index];
    Side *side = &world->sides[side_index];
    GameObject *object = side_object(side, unit_index);
    if (object->kind != OBJECT_UNIT || world->data->templates.units[object->as.unit.template_index].special_kind == KIND_SANDWORM) {
        return false;
    }
    if (entry->stage >= BLOOM_FIRST_STAGE) {
        if (entry->stage == BLOOM_FIRST_STAGE) {
            return false;    /* an immature bloom is harmless */
        }
        specials_spread_spice(world, x, y, entry->stage - 4);   /* stages 8..10 spread 4 / 5 / 6 */
        bloom_reset(world, entry);
        return true;
    }
    switch (entry->stage) {
    case CRATE_CASH:
        credits_add_cash(side, world->data->vars.crate_cash);
        break;
    case CRATE_EXPLODE:
        /* EX_WHITEN1 and the crate bullet (0x6cec2f) are applied by the combat milestone */
        break;
    case CRATE_REVEAL:
        if (side_index == world->local_side) {
            shroud_reveal_all(&world->map, &world->radar);
        }
        break;
    case CRATE_HIDE:
        if (side_index == world->local_side) {
            shroud_hide_all(&world->map);
        }
        break;
    case CRATE_UNIT:
        deliver_crate_unit(world, side_index, x, y);
        break;
    case CRATE_STEALTH:
        /* 0x487410: units closer than 3 tiles (squared distance below 9)
           start cloaking; a saboteur gets a full stealth meter instead */
        for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
            Unit *unit = &side_object(side, i)->as.unit;
            int dx = unit->tile_x - x, dy = unit->tile_y - y;
            if (dx * dx + dy * dy >= 9) continue;
            if (world->data->templates.units[unit->template_index].special_kind == KIND_SABOTEUR) {
                unit->cargo = SABOTEUR_STEALTH_FULL;
            } else if (!unit_is_hidden(unit)) {
                unit->cloak_timer = 0;
                unit->flags |= UNIT_CAN_CLOAK;
            }
        }
        break;
    default:
        break;   /* "Someone picked up an unsupported crate type" */
    }
    deactivate(world, entry);
    return true;
}
