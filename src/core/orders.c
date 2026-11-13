#include "core/orders.h"
#include "core/building.h"
#include "core/delivery.h"
#include "core/combat.h"
#include "core/movement.h"
#include "core/production.h"
#include "core/rng.h"
#include "core/unit.h"
#include "core/world.h"

#include <string.h>

bool orders_queue(World *world, const Order *order)
{
    OrderQueue *queue = &world->orders;
    if (queue->count >= ORDER_QUEUE_SIZE) return false;
    Order copy = *order;
    copy.execute_tick = world->ticks + (uint32_t)world->order_latency;
    copy.sequence = ++queue->next_sequence;    /* 0x444178: the first order gets 1 */
    queue->orders[queue->count++] = copy;
    return true;
}

void orders_process(World *world)
{
    OrderQueue *queue = &world->orders;
    int kept = 0;
    for (int i = 0; i < queue->count; i++) {
        Order *order = &queue->orders[i];
        if (order->execute_tick <= world->ticks) {
            order_execute(world, order);
        } else {
            queue->orders[kept++] = *order;
        }
    }
    queue->count = kept;
}

/* ProcessOrder (0x43f2c6 and the like): only records holding a unit that
   0x487700 lets take an order. Every unit order passes 1 for "a unit
   waiting for a carryall too" except order 33 (repair, 0x43f4d6), so a
   unit in state 18 still follows a move, stop or attack order. */
static bool unit_accepts_orders(const World *world, const GameObject *object, bool waiting_too)
{
    if (object->kind != OBJECT_UNIT) return false;
    return unit_can_be_displaced(world, object, waiting_too);
}

static void for_each_unit(World *world, const Order *order, bool waiting_too,
                          void (*action)(World *, Side *, GameObject *, const Order *))
{
    Side *side = &world->sides[order->side];
    for (int i = 0; i < order->count && i < ORDER_MAX_ENTRIES; i++) {
        int index = order->list[i];
        if (index < 0 || index >= SIDE_POOL_SIZE) continue;      /* "fUnitArray index check failed" */
        GameObject *object = side_object(side, (uint16_t)index);
        if (!unit_accepts_orders(world, object, waiting_too)) continue;
        action(world, side, object, order);
    }
}

/* Order 19 (0x43f253): a harvester sent onto spice takes the drive state
   (11) with the tile as both its destination and its spice target; any
   other unit travels (state 7). Either way the target is set only when
   SetUnitState accepts, and the follow-up state +0x14 becomes 1 (idle on
   arrival). Every unit of the selection gets the same tile; the original
   spreads nothing. */
static void do_move(World *world, Side *side, GameObject *object, const Order *order)
{
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = &world->data->templates.units[unit->template_index];
    if (template->special_kind == KIND_HARVESTER && map_contains(&world->map, order->tile_x, order->tile_y)
        && map_spice_level(map_cell(&world->map, order->tile_x, order->tile_y)) > 0) {
        if (unit_set_state(world, object, UNIT_STATE_HARVESTER_DRIVE)) {
            unit->previous_state = 1;
            unit->destination_x = unit->saved_destination_x = (uint8_t)order->tile_x;
            unit->destination_y = unit->saved_destination_y = (uint8_t)order->tile_y;
        }
        return;
    }
    unit_order_move(world, side, object, order->tile_x, order->tile_y);
}

static void do_attack_unit(World *world, Side *side, GameObject *object, const Order *order)
{
    if (order->target_side == side->index && order->target_index == object->index) return;
    unit_order_attack(world, side, object, order->target_side, order->target_index, OBJECT_UNIT);
}

static void do_attack_building(World *world, Side *side, GameObject *object, const Order *order)
{
    unit_order_attack(world, side, object, order->target_side, order->target_index, OBJECT_BUILDING);
}

/* Order 22 (0x43f78f): armed units only; once SetUnitState accepts state
   6, +0x14 becomes 1 and the tile the destination (the pending step is
   kept). */
static void do_attack_tile(World *world, Side *side, GameObject *object, const Order *order)
{
    Unit *unit = &object->as.unit;
    (void)side;
    if (world->data->templates.units[unit->template_index].primary_weapon == 0xff) return;
    if (!unit_set_state(world, object, UNIT_STATE_ATTACK_TILE)) return;
    unit->previous_state = 1;
    unit->destination_x = (uint8_t)order->tile_x;
    unit->destination_y = (uint8_t)order->tile_y;
}

/* Order 23 (0x43f384): harvesters only; once state 13 is accepted, +0x14
   becomes 1 and the ordered building slot the refinery (+0x58). */
static void do_to_refinery(World *world, Side *side, GameObject *object, const Order *order)
{
    Unit *unit = &object->as.unit;
    (void)side;
    if (world->data->templates.units[unit->template_index].special_kind != KIND_HARVESTER) return;
    if (!unit_set_state(world, object, UNIT_STATE_RETURN_TO_REFINERY)) return;
    unit->previous_state = 1;
    unit->refinery_index = order->target_index;
}

/* Order 24 (0x43f86c): armed units only; see unit_order_guard. */
static void do_guard(World *world, Side *side, GameObject *object, const Order *order)
{
    (void)order;
    if (world->data->templates.units[object->as.unit.template_index].primary_weapon == 0xff) return;
    unit_order_guard(world, side, object);
}

/* Scatter (order 0x43efa0, from 0x43f9d1, spec 10.4): up to eight random
   facings (rand & 7) are tried with the strict route mode; then the
   free-neighbour search in mode 0. Either success sends the unit to that
   tile in state 7. Failing both, the search runs again in mode 2, where
   friendly units do not block, and the unit steps aside (state 9) towards
   that tile with state 7 to follow. Units moving into or out of a building,
   carried or being carried skip the order. */
static bool scatter_refused_in_state(int state)
{
    return state == UNIT_STATE_REPAIRING || state == UNIT_STATE_LEAVE_PAD || state == UNIT_STATE_MOVE_TO_TILE
        || state == UNIT_STATE_STEP_ASIDE || state == 20 || state == 19 || state == UNIT_STATE_ENTER_BUILDING;
}

static bool scatter_random_tile(World *world, const GameObject *object, int side, int *x, int *y)
{
    const Unit *unit = &object->as.unit;
    for (int attempt = 0; attempt < 8; attempt++) {
        int facing = (rng_next(&world->rng) & 7) << 2;
        next_square_in_direction(unit->tile_x, unit->tile_y, facing, x, y);
        if (can_unit_use_square(world, *x, *y, object, side, ROUTE_STRICT)) return true;
    }
    return false;
}

static void do_scatter(World *world, Side *side, GameObject *object, const Order *order)
{
    Unit *unit = &object->as.unit;
    (void)order;
    if (scatter_refused_in_state(unit->state)) return;
    int x, y;
    if (scatter_random_tile(world, object, side->index, &x, &y)
        || find_free_neighbour_in_mode(world, object, side->index, ROUTE_STRICT, &x, &y)) {
        if (!unit_set_state(world, object, UNIT_STATE_TRAVEL)) return;
    } else if (find_free_neighbour_in_mode(world, object, side->index, ROUTE_ATTACK_MOVE, &x, &y)) {
        if (!unit_set_state(world, object, UNIT_STATE_STEP_ASIDE)) return;
        unit->previous_state = UNIT_STATE_TRAVEL;
    } else {
        return;
    }
    unit->destination_x = (uint8_t)x;
    unit->destination_y = (uint8_t)y;
}

/* Order 28 (StopUnit 0x43f0d0): units repairing, leaving a pad, moving
   to a tile, stepping aside, carried, entering a building (and state 19)
   are left alone; any other unit is asked for state 7 (the answer is not
   checked) and its destination becomes its next tile, so a unit half-way
   through a step finishes it and stops there. */
static void do_stop(World *world, Side *side, GameObject *object, const Order *order)
{
    Unit *unit = &object->as.unit;
    (void)side;
    (void)order;
    int state = unit->state;
    if (state == UNIT_STATE_REPAIRING || state == UNIT_STATE_LEAVE_PAD || state == UNIT_STATE_MOVE_TO_TILE
        || state == UNIT_STATE_STEP_ASIDE || state == 20 || state == 19 || state == UNIT_STATE_ENTER_BUILDING) {
        return;
    }
    unit_set_state(world, object, UNIT_STATE_TRAVEL);
    unit->previous_state = 1;
    unit->destination_x = unit->next_tile_x;
    unit->destination_y = unit->next_tile_y;
}

static void do_retreat(World *world, Side *side, GameObject *object, const Order *order)
{
    /* order 26 (0x43fa49): only units that may be moved now (0x487700, a
       unit waiting for a carryall included); a harvester of a side with a
       refinery heads home to unload (state 13), every other unit travels
       (state 7) to the retreat point, its saved destination untouched */
    Unit *unit = &object->as.unit;
    if (!unit_can_be_displaced(world, object, true)) return;
    const UnitTemplate *template = &world->data->templates.units[unit->template_index];
    int refinery = world->data->templates.special_ids[7];    /* 0x6cec1f */
    if (template->special_kind == KIND_HARVESTER && refinery != 0xff && side->buildings_of_type[refinery] > 0) {
        unit_set_state(world, object, UNIT_STATE_RETURN_TO_REFINERY);
        return;
    }
    if (!unit_set_state(world, object, UNIT_STATE_TRAVEL)) return;
    unit->destination_x = (uint8_t)order->tile_x;
    unit->destination_y = (uint8_t)order->tile_y;
}

/* Order 33 (0x43f45a): vehicles only; once state 24 is accepted, +0x14
   becomes 1 and the ordered building slot the repair pad (+0x5a). */
static void do_repair_unit(World *world, Side *side, GameObject *object, const Order *order)
{
    Unit *unit = &object->as.unit;
    (void)side;
    if (world->data->templates.units[unit->template_index].infantry) return;
    if (!unit_set_state(world, object, UNIT_STATE_GO_TO_REPAIR)) return;
    unit->previous_state = 1;
    unit->repair_pad_index = order->target_index;
}

/* The target tests of orders 20 and 21 (0x43f55d, 0x43f6a2): the record
   the order names must be a unit without flags 0x400140, or a building;
   otherwise no unit of the list is touched. */
static bool order_target_is(const World *world, const Order *order, ObjectKind kind)
{
    if (order->target_side >= SIDE_COUNT || order->target_index >= SIDE_POOL_SIZE) return false;
    const GameObject *target = side_object_const(&world->sides[order->target_side], order->target_index);
    if (target->kind != kind) return false;
    return kind != OBJECT_UNIT || !(target->as.unit.flags & (UNIT_AIR | UNIT_CARRIED | UNIT_CONSUMED));
}

/* AllyLeavesHostility (0x43ce50): with me -> other made friendly for a
   moment, does any hostile pair of sides that still play (units or a
   base, 0x6b0dc8 / 0x6b1320) remain? */
static bool hostility_would_remain(World *world, int me, int other)
{
    uint8_t *entry = &world->diplomacy[me][other];
    uint8_t saved = *entry;
    bool result = false;
    *entry = 0;
    const bool *units = world->campaign.has_units, *base = world->campaign.has_base;
    for (int i = 0; i < SIDE_COUNT; i++) {
        if (!units[i] && !base[i]) continue;
        for (int j = 0; j < SIDE_COUNT; j++) {
            if (!units[j] && !base[j]) continue;
            if (world->diplomacy[i][j] != 0 || world->diplomacy[j][i] != 0) result = true;
        }
    }
    *entry = saved;
    return result;
}

/* 0x457a20: the side's units and buildings forget their targets on
   `other`. */
static void forget_targets_on(Side *side, int other)
{
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        if (unit->target_side == other && unit->target_index != NO_OBJECT) {
            unit->target_side = NO_SIDE;
            unit->target_index = NO_OBJECT;
        }
    }
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        Building *building = &side_object(side, i)->as.building;
        if (building->target_side == other && building->target_index != NO_OBJECT) {
            building->target_side = NO_SIDE;
            building->target_index = NO_OBJECT;
        }
    }
}

/* Order 27, alliance (0x43fae8): a hostile pair (1) becomes friendly one
   way when some hostility would remain and the other side has no active
   computer opponent; then the chat sound plays, the line "<player> Ally
   <UI_Computer>" is shown (0x43fbb0) and this side forgets its targets on
   the other ("UnableToAlly" otherwise). Any other value (friendly 0 or
   neutral 2) shows "<player> BreakAlly <UI_Computer>" (0x43fc9f), and
   "<UI_Computer> BreakAlly <player>" as well when the other side was not
   hostile either (0x43fd4b), then plays the chat sound and makes the pair
   hostile both ways. The lines are the single-player forms (the network
   game prints both players' names); the interface composes them with
   the player's name (0x6b1f88). */
static void do_alliance(World *world, Side *side, const Order *order)
{
    int other = order->list[0];
    if (order->count != 1 || other < 0 || other >= SIDE_COUNT) return;    /* "Invalid esUnitAlly command" */
    int chat = uib_find_key(&world->data->samples, "S_CHATMSG");
    if (world->diplomacy[side->index][other] == 1) {
        if (hostility_would_remain(world, side->index, other) && !world->opponents[other].active) {
            if (chat >= 0) world_voice(world, world->local_side, chat, false, 0, 0);
            world_announce_everyone(world, MESSAGE_ALLY_LINE);
            world->diplomacy[side->index][other] = 0;
            forget_targets_on(side, other);
            return;
        }
        world_announce_text_key(world, "UnableToAlly");
        return;
    }
    world_announce_everyone(world, MESSAGE_BREAK_ALLY_LINE);
    if (world->diplomacy[other][side->index] == 0) world_announce_everyone(world, MESSAGE_BROKEN_ALLY_LINE);
    if (chat >= 0) world_voice(world, world->local_side, chat, false, 0, 0);
    world->diplomacy[side->index][other] = 1;
    world->diplomacy[other][side->index] = 1;
}

/* Order 47 (0x44036a): the special action of the one unit in list[0],
   when 0x487700 lets it take an order. An accepted state sets +0x14 to 1;
   the Devastator's countdown is loaded only then. A saboteur not yet
   stealthed turns stealth on with S_STEALTHUP at its next tile. */
static void do_special_action(World *world, Side *side, const Order *order)
{
    int index = order->list[0];
    if (index < 0 || index >= SIDE_POOL_SIZE) return;    /* "fUnitArray index check failed" */
    GameObject *object = side_object(side, (uint16_t)index);
    if (!unit_accepts_orders(world, object, true)) return;
    Unit *unit = &object->as.unit;
    switch (world->data->templates.units[unit->template_index].special_kind) {
    case KIND_MCV:
        if (unit_set_state(world, object, UNIT_STATE_MCV_DEPLOY)) unit->previous_state = 1;
        break;
    case KIND_DEVASTATOR:
        if (!unit_set_state(world, object, UNIT_STATE_SELF_DESTRUCT)) break;
        unit->previous_state = 1;
        unit->cargo = world->data->vars.devastator_explode_delay;
        break;
    case KIND_THUMPER:
        if (unit_set_state(world, object, UNIT_STATE_THUMPER)) unit->previous_state = 1;
        break;
    case KIND_SABOTEUR: {
        if (unit->flags & UNIT_CAN_CLOAK) break;
        unit->flags |= UNIT_CAN_CLOAK;
        int sound = uib_find_key(&world->data->samples, "S_STEALTHUP");
        if (sound >= 0) world_sound_at(world, sound, unit->next_tile_x, unit->next_tile_y);
        break;
    }
    default: break;
    }
}

static GameObject *building_of(World *world, int side, uint16_t index)
{
    if (side < 0 || side >= SIDE_COUNT || index >= SIDE_POOL_SIZE) return NULL;
    GameObject *object = side_object(&world->sides[side], index);
    return object->kind == OBJECT_BUILDING ? object : NULL;
}

/* Special ids of the palace items (Templates.bin block 24, read from
   0x6cec18 + id): the order handler and its launchers take the template
   from these, not from the queue slot. */
#define SPECIAL_ID_ORNITHOPTER 18    /* 0x6cec2a, 0x4869f6 */
#define SPECIAL_ID_DEATH_HAND 19     /* 0x6cec2b, 0x486aeb */
#define SPECIAL_ID_SABOTEUR 20       /* 0x6cec2c, 0x440613 */
#define SPECIAL_ID_FREMEN 21         /* 0x6cec2d, 0x440680 */

/* Order 48 first empties every unit queue slot whose template has the
   ordered special kind (+0x2d): type -1 and byte +0x11 (`launched`) 0,
   the other fields stay. There is no readiness test; the senders (the
   sidebar and the opponent's ItemReady 0x409210) only send the order for a
   finished item (spec 7.2.2, 0x4404c2 .. 0x4404f6). */
static void clear_special_weapon_slots(World *world, Side *side, int kind)
{
    const Templates *templates = &world->data->templates;
    for (int q = 0; q < UNIT_QUEUE_SLOTS; q++) {
        ProductionRecord *record = &side->unit_queue[q];
        if (record->type < 0 || templates->units[record->type].special_kind != kind) continue;
        record->type = -1;
        record->launched = 0;
    }
}

static int special_template(const World *world, int special_id)
{
    return world->data->templates.special_ids[special_id];
}

/* The Death Hand's target (0x440506 .. 0x440584): the order's target cell
   words +0x1a / +0x1c (0x440529, 0x440554), which GenerateSpecialWeaponOrder
   fills; with DeathHandAccuracy a > 0 each axis becomes target - rand % (2a)
   + a, x drawn first, then clamped to the map. With a = 0 the original
   divides by zero (0x440522); the port leaves the target alone
   (docs/KNOWN-DIFFERENCES.md). */
static void death_hand_target(World *world, const Order *order, int *x, int *y)
{
    *x = order->tile_x;
    *y = order->tile_y;
    int accuracy = world->data->vars.death_hand_accuracy;
    if (accuracy > 0) {
        *x = *x - rng_next(&world->rng) % (2 * accuracy) + accuracy;
        *y = *y - rng_next(&world->rng) % (2 * accuracy) + accuracy;
    }
    if (*x < 0) *x = 0;
    if (*x > world->map.width - 1) *x = world->map.width - 1;
    if (*y < 0) *y = 0;
    if (*y > world->map.height - 1) *y = world->map.height - 1;
}

/* Death Hand launch: order handler 0x44049a (kind 10) and LaunchDeathHand
   0x486ae0. The missile leaves only from the primary palace of kind 17
   (slot 0x260aa, 0x486afc), at its cell ((x / 0x10000) / 32, likewise y,
   divided toward zero) with the template's pixel offset (+0x62, +0x63);
   without that palace, or when the unit cannot be added, nothing happens:
   no launch animation and no announcement (0x486b0b, 0x486bb7). The new
   missile is put in state 7 through SetUnitState (0x486bf9), which resets
   its route fields although ModelAddUnit already gave it state 7. */
static void launch_death_hand(World *world, Side *side, const Order *order)
{
    int x, y;
    death_hand_target(world, order, &x, &y);
    uint16_t palace = side->primary[building_primary_slot(BUILDING_KIND_PALACE_A)];
    if (palace == NO_OBJECT) return;
    Building *building = &side_object(side, palace)->as.building;
    const BuildingTemplate *palace_template = &world->data->templates.buildings[building->template_index];
    int sx = (building->x / 65536) / 32, sy = (building->y / 65536) / 32;
    int template_index = special_template(world, SPECIAL_ID_DEATH_HAND);
    uint16_t missile = unit_spawn(world, order->side, template_index, sx, sy, sx, sy, palace_template->exit2_x,
                                  palace_template->exit2_y);
    if (missile == NO_OBJECT) return;
    Unit *unit = &side_object(side, missile)->as.unit;
    unit->flags |= UNIT_NOT_DRAWN;    /* hidden for 20 ticks (0x486be4) */
    unit->destination_x = (uint8_t)x;
    unit->destination_y = (uint8_t)y;
    unit->cargo = 20;
    unit_set_state(world, side_object(side, missile), UNIT_STATE_TRAVEL);
    building->flags |= BUILDING_ONE_SHOT_ACTIVITY;    /* the palace's launch animation (0x486c08) */
    world_announce_everyone(world, MESSAGE_DEATH_LAUNCHED);
}

/* Centres a view of the world's view size on (x, y) and clamps it like
   0x455f30: at least 0, below the map size minus the view size. */
static void centred_view(const World *world, int x, int y, int *out_x, int *out_y)
{
    int left = x - world->view_width / 2, top = y - world->view_height / 2;
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    int max_left = world->map.width * TILE_PIXELS - world->view_width - 1;
    int max_top = world->map.height * TILE_PIXELS - world->view_height - 1;
    *out_x = left < max_left ? left : max_left;
    *out_y = top < max_top ? top : max_top;
}

/* 0x455e30 without its selection side effect: the top-left pixel of the
   view centred on the side's home. The primary construction yard, else
   the building with the lowest type id (the first one on a tie), centred
   on its left edge and half its picture height above its bottom edge;
   without buildings the last MCV, else the first unit; without either
   the view stays where it is, which the core does not track (0, 0). */
static void home_view_origin(const World *world, const Side *side, int *x, int *y)
{
    const Templates *templates = &world->data->templates;
    uint16_t home = side->primary[building_primary_slot(BUILDING_KIND_CONSTRUCTION_YARD)];
    if (home == NO_OBJECT) {
        /* 0x455e7d: a candidate replaces the best one only with a lower type id */
        for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(side, i)->next) {
            if (home == NO_OBJECT
                || templates->buildings[side_object_const(side, i)->as.building.template_index].type_id
                       < templates->buildings[side_object_const(side, home)->as.building.template_index].type_id) {
                home = i;
            }
        }
    }
    if (home != NO_OBJECT) {
        const Building *building = &side_object_const(side, home)->as.building;
        const BuildingTemplate *template = &templates->buildings[building->template_index];
        int height = 0;
        if (template->element >= 0 && template->element < MAX_GRAPHICS_ELEMENTS) {
            int sprite = world->data->sprite_index.building_frame[template->element][0];
            if (sprite >= 0 && (size_t)sprite < world->data->sprites.count) height = world->data->sprites.images[sprite].height;
        }
        centred_view(world, building->x / 65536, building->y / 65536 - height / 2, x, y);
        return;
    }
    uint16_t chosen = NO_OBJECT;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(side, i)->next) {
        if (chosen == NO_OBJECT || templates->units[side_object_const(side, i)->as.unit.template_index].special_kind == KIND_MCV) {
            chosen = i;
        }
    }
    if (chosen == NO_OBJECT) {
        *x = *y = 0;
        return;
    }
    const Unit *unit = &side_object_const(side, chosen)->as.unit;
    centred_view(world, unit->x / 65536, unit->y / 65536, x, y);
}

/* Air strike: order handler 0x4405a0 (kind 9) and 0x4869f0. The three
   ornithopters are added at tile (5, 5), then put on the map edge nearest
   to the tile of the side's home view (0x455e30), 3 tiles further out
   each, facing in, and fly to the target with twelve bombs. */
static void launch_ornithopters(World *world, Side *side, const Order *order)
{
    int template_index = special_template(world, SPECIAL_ID_ORNITHOPTER);
    int view_x, view_y;
    home_view_origin(world, side, &view_x, &view_y);
    for (int i = 0; i < 3; i++) {
        uint16_t bird = unit_spawn(world, order->side, template_index, 5, 5, 5, 5, 0, 0);
        if (bird == NO_OBJECT) continue;
        int ex = (uint16_t)(view_x / TILE_PIXELS), ey = (uint16_t)(view_y / TILE_PIXELS);
        int facing = delivery_map_edge(world, &ex, &ey, i * 3);
        Unit *unit = &side_object(side, bird)->as.unit;
        unit->x = (int32_t)(int16_t)ex * (1 << 21);
        unit->y = (int32_t)(int16_t)ey * (1 << 21);
        unit->destination_x = (uint8_t)order->tile_x;    /* the bytes +0x1a / +0x1c (0x4405b3, 0x4405b6) */
        unit->destination_y = (uint8_t)order->tile_y;
        unit->altitude = 60 << 16;
        unit->cargo = 12;
        unit->flags |= UNIT_STRIKE | UNIT_DELIVERY_FLIGHT;
        unit_set_state(world, side_object(side, bird), UNIT_STATE_TRAVEL);
        unit->facing = unit->turret_facing = (uint8_t)facing;
    }
}

/* Saboteur call (kind 4, 0x4405f5 .. 0x44065d): one saboteur at the exit
   of the factory 0x42ab00 finds with its spawn flag set. */
static void call_saboteur(World *world, Side *side)
{
    int template_index = special_template(world, SPECIAL_ID_SABOTEUR);
    if (template_index >= world->data->templates.unit_count) return;
    FactoryExit exit;
    if (production_find_factory(world, side, template_index, true, &exit) == NO_OBJECT) return;
    unit_spawn(world, side->index, template_index, exit.exit_x, exit.exit_y, exit.waypoint_x, exit.waypoint_y, 0, 0);
}

/* Fremen call (kind 12, 0x44065e .. 0x4406e4): the palace is searched once
   (0x42ab00 with its spawn flag set) and NumberOfFremen (VARS.BIN 0x3c,
   global 0x6b13b4; 0 adds none) Fremen are then added on that one exit
   tile, all walking to the same waypoint. ModelAddUnit gives each one the
   next free infantry sub-slot of the tile, so they stand apart. When no
   palace serves, the charge is lost: the slot is already empty. */
static void call_fremen(World *world, Side *side)
{
    int template_index = special_template(world, SPECIAL_ID_FREMEN);
    if (template_index >= world->data->templates.unit_count) return;
    FactoryExit exit;
    if (production_find_factory(world, side, template_index, true, &exit) == NO_OBJECT) return;
    for (int i = 0; i < world->data->vars.number_of_fremen; i++) {
        unit_spawn(world, side->index, template_index, exit.exit_x, exit.exit_y, exit.waypoint_x, exit.waypoint_y,
                   0, 0);
    }
}

/* Order 48, a palace item (spec 7.2.2, 0x44049a): empties the item's queue
   slots, then launches by kind; other kinds do nothing. */
static void execute_special_weapon(World *world, Side *side, const Order *order)
{
    int kind = order->list[0];
    clear_special_weapon_slots(world, side, kind);
    switch (kind) {
    case KIND_DEATH_HAND: launch_death_hand(world, side, order); break;
    case KIND_ORNITHOPTER: launch_ornithopters(world, side, order); break;
    case KIND_SABOTEUR: call_saboteur(world, side); break;
    case KIND_FREMEN: call_fremen(world, side); break;
    default: break;
    }
}

void order_execute(World *world, const Order *order)
{
    if (order->side >= SIDE_COUNT) return;    /* "Invalid side" */
    Side *side = &world->sides[order->side];
    switch (order->type) {
    case ORDER_MOVE: for_each_unit(world, order, true, do_move); break;
    case ORDER_ATTACK_UNIT:
        if (order_target_is(world, order, OBJECT_UNIT)) for_each_unit(world, order, true, do_attack_unit);
        break;
    case ORDER_ATTACK_BUILDING:
        if (order_target_is(world, order, OBJECT_BUILDING)) for_each_unit(world, order, true, do_attack_building);
        break;
    case ORDER_ATTACK_TILE: for_each_unit(world, order, true, do_attack_tile); break;
    case ORDER_HARVESTER_TO_REFINERY: for_each_unit(world, order, true, do_to_refinery); break;
    case ORDER_GUARD: for_each_unit(world, order, true, do_guard); break;
    case ORDER_SCATTER: for_each_unit(world, order, true, do_scatter); break;
    case ORDER_RETREAT: for_each_unit(world, order, true, do_retreat); break;
    case ORDER_STOP_UNITS: for_each_unit(world, order, true, do_stop); break;
    case ORDER_REPAIR_UNIT: for_each_unit(world, order, false, do_repair_unit); break;
    case ORDER_SPECIAL_ACTION: do_special_action(world, side, order); break;
    case ORDER_ALLY: do_alliance(world, side, order); break;
    case ORDER_STOP_BUILDINGS:
    case ORDER_BUILDING_ATTACK_UNIT:
    case ORDER_BUILDING_ATTACK_BUILDING:
        /* 0x43fe89 / 0x43ff14 / 0x440021: stop sets building state 2 and
           keeps the target; an attack needs a unit target without flags
           0x400140 or a building target, and is taken by buildings with a
           turret picture (template +0x18 != -1) that are not the target */
        if (order->type == ORDER_BUILDING_ATTACK_UNIT && !order_target_is(world, order, OBJECT_UNIT)) break;
        if (order->type == ORDER_BUILDING_ATTACK_BUILDING && !order_target_is(world, order, OBJECT_BUILDING)) break;
        for (int i = 0; i < order->count && i < ORDER_MAX_ENTRIES; i++) {
            GameObject *object = building_of(world, order->side, (uint16_t)order->list[i]);
            if (object == NULL || object->as.building.state == BUILDING_STATE_DYING) continue;
            Building *building = &object->as.building;
            if (order->type == ORDER_STOP_BUILDINGS) {
                building->state = BUILDING_STATE_IDLE;
                continue;
            }
            if (world->data->templates.buildings[building->template_index].turret_element == -1) continue;
            if (order->side == order->target_side && order->list[i] == order->target_index) continue;
            building->state = order->type == ORDER_BUILDING_ATTACK_UNIT ? BUILDING_STATE_ATTACK_UNIT
                                                                        : BUILDING_STATE_ATTACK_BUILDING;
            building->target_side = order->target_side;
            building->target_index = order->target_index;
        }
        break;
    case ORDER_SET_PRIMARY: {
        /* 0x44011c: the first list word (slots_26[0]), not +0x1e */
        uint16_t building_slot = (uint16_t)order->list[0];
        GameObject *object = building_of(world, order->side, building_slot);
        if (object == NULL) break;
        int kind = world->data->templates.buildings[object->as.building.template_index].kind;
        int slot = building_primary_slot(kind);
        if (slot < 0) break;
        if (side->primary[slot] != NO_OBJECT) {
            /* 0x432fd0: the old yard, factories and barracks (slots 0..5)
               also lose the busy flag (and bl, 0x6f); the others only 0x80 */
            uint32_t lost = slot <= 5 ? (uint32_t)(BUILDING_PRIMARY | BUILDING_FACTORY_BUSY) : (uint32_t)BUILDING_PRIMARY;
            side_object(side, side->primary[slot])->as.building.flags &= ~lost;
        }
        side->primary[slot] = building_slot;
        object->as.building.flags |= BUILDING_PRIMARY;
        break;
    }
    case ORDER_TOGGLE_REPAIR: {
        GameObject *object = building_of(world, order->side, (uint16_t)order->list[0]);    /* 0x4402ac: slots_26[0] */
        if (object != NULL) object->as.building.flags ^= BUILDING_REPAIR_ON;
        break;
    }
    case ORDER_SELL: {
        GameObject *object = building_of(world, order->side, (uint16_t)order->list[0]);    /* 0x4402c5: slots_26[0] */
        if (object != NULL) building_sell(world, side, object);    /* the SELL voice is part of 0x43e910 */
        break;
    }
    case ORDER_BUILD_PICK: production_pick_building(world, side, order->list[0]); break;
    case ORDER_BUILD_CANCEL: production_cancel_building(world, side, order->list[0]); break;
    case ORDER_PLACE_BUILDING:
        side->building_build.placement_pending = 0;
        production_place_building(world, side, order->list[0], order->building_x, order->building_y);
        break;
    case ORDER_UNIT_PICK: production_pick_unit(world, side, order->list[0]); break;
    case ORDER_UNIT_CANCEL: production_cancel_unit(world, side, order->list[0]); break;
    case ORDER_STARPORT_PICK: production_starport_pick(world, side, order->list[0]); break;
    case ORDER_STARPORT_UNPICK: production_starport_unpick(world, side, order->list[0]); break;
    case ORDER_STARPORT_PURCHASE: production_starport_purchase(world, side); break;
    case ORDER_STARPORT_CANCEL: production_starport_cancel(world, side); break;
    case ORDER_UPGRADE_PICK: production_pick_upgrade(world, side, order->list[0]); break;
    case ORDER_UPGRADE_CANCEL: production_cancel_upgrade(world, side, order->list[0]); break;
    case ORDER_SPECIAL_WEAPON: execute_special_weapon(world, side, order); break;
    case ORDER_PLAYER_LEFT:
        /* 0x4406e5: RemoveSideObjects 0x4575d0 (core/combat.c) destroys
           what the side owns and marks it unused */
        combat_remove_side_objects(world, side->index);
        break;
    default:
        break;    /* "Invalid Order Type" */
    }
}
