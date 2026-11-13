#include "core/specials.h"
#include "core/building.h"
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

/* EruptSpiceMound (0x436ba0): 2 r^2 SpiceExpl bullets; each draws a
   direction, a delay and a distance, and a target inside the map (row and
   column 0 excluded) on sand or spice gets a bullet owned by the next side
   in use, the counter starting at side 0 (the argument byte cleared,
   0x436bd3), so the first bullet belongs to the first live side after 0. */
void specials_spread_spice(World *world, int x, int y, int radius)
{
    int bursts = 2 * radius * radius;
    int side = 0;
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
        /* 0x43671f: only types below 6 count against the crate limit, so
           an "unsupported" type 6 crate does not hold a place */
        if (entry->stage < CRATE_UNSUPPORTED) {
            crates++;
        }
        /* 0x436727: the record ends exactly at 0 (a timer already at 0
           runs on below it, as the original's dword does) */
        if (--entry->timer != 0) {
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
    /* 0x4368c0: the limit alone decides; it is 0 with crates off */
    if (crates < world->crate_limit) {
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

bool specials_hit_bloom(World *world, int x, int y)
{
    /* DamageTiles 0x485550..0x4855e3: 0x436600 finds the entry, stages
       8 / 9 / 10 spread spice 4 / 5 / 6, then 0x436da0 starts it over */
    if (!map_contains(&world->map, x, y)) return false;
    int index = find_entry_at(&world->specials, x, y);
    if (index == NO_SPECIAL) return false;
    SpecialEntry *entry = &world->specials.entries[index];
    if (entry->stage <= BLOOM_FIRST_STAGE || entry->stage > BLOOM_LAST_STAGE) return false;
    specials_spread_spice(world, x, y, entry->stage - 4);
    bloom_reset(world, entry);
    return true;
}

/* 0x436660: take the special at (x, y). A crate is deactivated, a mature
   bloom (stage 8..10) is started over before it bursts, an immature one
   stays; returns the type or stage, CRATE_NOTHING when there is none. */
#define CRATE_NOTHING 0xb
static int take_special(World *world, int x, int y)
{
    int index = find_entry_at(&world->specials, x, y);
    if (index == NO_SPECIAL) return CRATE_NOTHING;
    SpecialEntry *entry = &world->specials.entries[index];
    int stage = entry->stage;
    if (stage == BLOOM_FIRST_STAGE) return stage;
    if (stage > BLOOM_FIRST_STAGE && stage <= BLOOM_LAST_STAGE) {
        bloom_reset(world, entry);
        return stage;
    }
    deactivate(world, entry);
    return stage;
}

/* The crate's explosion at the centre of its tile, with the explosion
   template's sound for the local side only (0x486f12..0x486f63). */
static void crate_explosion(World *world, int side, int special_id, int x, int y)
{
    int type = world->data->templates.special_ids[special_id];
    if (type == 0xff) return;
    explosion_spawn(world, side, type, (x * TILE_PIXELS + 16) << 16, (y * TILE_PIXELS + 16) << 16, 0, 0, 0, 0, 0);
    if (side == world->local_side) world_sound_at(world, world->data->templates.explosions[type].sound, x, y);
}

/* MyVersionOfUnit (0x455490) of a unit group drawn as rand % the unit
   group count gUnitGroupCount_6d2690 (Templates.bin block 29; 0x4870f8).
   Every group below the count has a template, so the lookup always
   succeeds with consistent data; a group without one ends the original
   ('MyVersionOfUnit didn't find a unit') and a count of 0 divides by
   zero, which the port answers with -1 (no unit, docs/KNOWN-DIFFERENCES.md). */
static int draw_crate_unit(World *world, const Side *side)
{
    uint32_t groups = (uint32_t)world->data->templates.unit_type_name_count;
    if (groups == 0) return -1;
    int group = (int)(rng_next(&world->rng) % groups);
    return unit_house_version(world, side, group);
}

/* Crate type 4 (0x4870f4..0x487234): a unit of the picker's house, drawn
   again while it is a sandworm, frigate, ornithopter, carryall or Death
   Hand. An infantry draw brings five soldiers instead, each drawn anew
   until it is infantry (any infantry kind, the first draw is not used). */
static void deliver_crate_unit(World *world, int side_index, int x, int y)
{
    const Templates *templates = &world->data->templates;
    Side *side = &world->sides[side_index];
    int template_index;
    int kind;
    do {
        template_index = draw_crate_unit(world, side);
        if (template_index < 0) return;
        kind = templates->units[template_index].special_kind;
    } while (kind == KIND_SANDWORM || kind == KIND_FRIGATE || kind == KIND_ORNITHOPTER || kind == KIND_CARRYALL
             || kind == KIND_DEATH_HAND);
    if (!templates->units[template_index].infantry) {
        unit_spawn(world, side_index, template_index, x, y, x, y, 0, 0);
        return;
    }
    for (int soldier = 0; soldier < 5; soldier++) {
        do {
            template_index = draw_crate_unit(world, side);
            if (template_index < 0) return;
        } while (!templates->units[template_index].infantry);
        unit_spawn(world, side_index, template_index, x, y, x, y, 0, 0);
    }
}

/* The hide crate (0x487016..0x4870e2): the whole map and the radar go
   dark, then 0x487730 uncovers what the side still sees: eight passes of
   the unit reveal 0x434cc0 (every unit once) and the sight circle of
   every own building, centred half the template's size in tiles further
   on (0x435fe0). */
static void hide_map(World *world, int side_index)
{
    shroud_hide_all(&world->map);
    radar_clear_visible(&world->radar);
    shroud_reveal_side(world, side_index);    /* 0x487730 */
}

/* The stealth crate (0x487410): units closer than 3 tiles (squared
   distance below 9) start cloaking; a saboteur gets a full stealth meter
   instead. */
static void cloak_units_near(World *world, Side *side, int x, int y)
{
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
}

#define SPECIAL_ID_CRATE_BULLET 23     /* 0x6cec2f: the explosive crate's bullet */
#define SPECIAL_ID_CRATE_REVEAL 53     /* 0x6cec4d */
#define SPECIAL_ID_CRATE_CASH 54       /* 0x6cec4e */
#define SPECIAL_ID_CRATE_HIDE 55       /* 0x6cec4f */
#define SPECIAL_ID_CRATE_STEALTH 56    /* 0x6cec50 */
#define SPECIAL_ID_CRATE_EXPLODE 58    /* 0x6cec52 EX_WHITEN1 */

/* The explosive crate (0x487243): EX_WHITEN1 and the crate bullet's
   blast at the tile centre, credited to the picker with no firer. */
static void explode_crate(World *world, int side, int x, int y)
{
    crate_explosion(world, side, SPECIAL_ID_CRATE_EXPLODE, x, y);
    int bullet = world->data->templates.special_ids[SPECIAL_ID_CRATE_BULLET];
    if (bullet != 0xff) {
        combat_damage_tiles(world, x * TILE_PIXELS + 16, y * TILE_PIXELS + 16, 0, bullet, side, NO_OBJECT);
    }
}

bool specials_enter_cell(World *world, int side_index, uint16_t unit_index, int x, int y)
{
    Side *side = &world->sides[side_index];
    GameObject *object = side_object(side, unit_index);
    if (object->kind != OBJECT_UNIT || world->data->templates.units[object->as.unit.template_index].special_kind == KIND_SANDWORM) {
        return false;
    }
    if (!(map_cell(&world->map, x, y)->flags & CELL_SPECIAL)) return false;
    int stage = take_special(world, x, y);
    switch (stage) {
    case CRATE_CASH:
        credits_add_cash(side, world->data->vars.crate_cash);
        crate_explosion(world, side_index, SPECIAL_ID_CRATE_CASH, x, y);
        return false;
    case CRATE_EXPLODE:
        explode_crate(world, side_index, x, y);
        return false;
    case CRATE_REVEAL:
        crate_explosion(world, side_index, SPECIAL_ID_CRATE_REVEAL, x, y);
        if (side_index == world->local_side) shroud_reveal_all(&world->map, &world->radar);
        return false;
    case CRATE_HIDE:
        crate_explosion(world, side_index, SPECIAL_ID_CRATE_HIDE, x, y);
        if (side_index == world->local_side) hide_map(world, side_index);
        return false;
    case CRATE_UNIT:
        deliver_crate_unit(world, side_index, x, y);
        return true;    /* only the unit crate makes MoveUnit plan again (0x4871fa) */
    case CRATE_STEALTH:
        cloak_units_near(world, side, x, y);
        crate_explosion(world, side_index, SPECIAL_ID_CRATE_STEALTH, x, y);
        return false;
    case BLOOM_FIRST_STAGE + 1:
    case BLOOM_FIRST_STAGE + 2:
    case BLOOM_LAST_STAGE:
        specials_spread_spice(world, x, y, stage - 4);    /* stages 8..10 spread 4 / 5 / 6 */
        return false;
    default:
        return false;   /* nothing there, an immature bloom, or "an unsupported crate type" */
    }
}

int specials_take_at(World *world, int x, int y)
{
    int index = find_entry_at(&world->specials, x, y);
    if (index == NO_SPECIAL) return SPECIAL_NONE_AT_CELL;
    SpecialEntry *entry = &world->specials.entries[index];
    int stage = entry->stage;
    if (stage == BLOOM_FIRST_STAGE) return stage;
    if (stage > BLOOM_FIRST_STAGE && stage <= BLOOM_LAST_STAGE) {
        bloom_reset(world, entry);
        return stage;
    }
    deactivate(world, entry);
    return stage;
}
