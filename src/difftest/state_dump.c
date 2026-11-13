/* World -> dump in the original's layout. The offsets below are the ones the
   port's own structures cite (core/objects.h, core/side.h, core/opponent.h,
   core/world.h), checked against engine-spec-v2 01-foundations/records.md. */
#include "difftest/state_dump.h"

#include "core/building.h"
#include "interface/interface.h"
#include "difftest/dump_format.h"
#include "render/map_view.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NO_INDEX 0xffffffffu
#define SLOT_BASE 0x30u
#define SLOT_SIZE 0x94u

/* A chunk under construction: the bytes and which of them hold a value. */
typedef struct Region {
    const char *name;
    uint32_t address;
    uint32_t size;
    uint8_t *data;
    uint8_t *mask;
} Region;

static bool region_open(Region *region, const char *name, uint32_t address, uint32_t size)
{
    region->name = name;
    region->address = address;
    region->size = size;
    region->data = calloc(size, 1);
    region->mask = calloc(size, 1);
    return region->data != NULL && region->mask != NULL;
}

static void region_close(Region *region)
{
    free(region->data);
    free(region->mask);
    region->data = region->mask = NULL;
}

/* Store `size` (1, 2 or 4) little-endian bytes of `value` at `offset` and
   mark them. Out-of-range offsets are a bug in the tables below. */
static void put(Region *region, uint32_t offset, uint32_t size, uint32_t value)
{
    if (offset + size > region->size) {
        fprintf(stderr, "state_dump: %s offset 0x%x out of range\n", region->name, offset);
        abort();
    }
    for (uint32_t i = 0; i < size; i++) {
        region->data[offset + i] = (uint8_t)(value >> (8 * i));
        region->mask[offset + i] = 0xff;
    }
}

static void put_bytes(Region *region, uint32_t offset, const uint8_t *bytes, uint32_t count)
{
    for (uint32_t i = 0; i < count; i++) put(region, offset + i, 1, bytes[i]);
}

static void put_float(Region *region, uint32_t offset, float value)
{
    uint32_t bits;
    memcpy(&bits, &value, 4);
    put(region, offset, 4, bits);
}

static uint32_t index_or_none(uint16_t index)
{
    return index == NO_OBJECT ? NO_INDEX : index;
}

/* ---- objects (records.md "Object slots") -------------------------------- */

static void put_unit(Region *r, uint32_t at, const Unit *u)
{
    put(r, at + 0x00, 4, (uint32_t)u->step);
    put(r, at + 0x04, 4, (uint32_t)u->hit_points);
    put(r, at + 0x08, 4, u->flags);
    put(r, at + 0x0c, 2, u->target_index);
    put(r, at + 0x10, 4, (uint32_t)u->state);
    put(r, at + 0x14, 4, (uint32_t)u->previous_state);
    put(r, at + 0x18, 1, u->template_index);
    put(r, at + 0x19, 1, u->selected);
    put(r, at + 0x1a, 1, u->body_turn_countdown);
    put(r, at + 0x1b, 1, u->turret_turn_countdown);
    put(r, at + 0x1c, 1, u->reload_countdown);
    put(r, at + 0x1d, 1, u->flash_countdown);
    put(r, at + 0x1e, 1, u->animation_frame);
    put(r, at + 0x20, 4, (uint32_t)u->animation_id);
    put(r, at + 0x24, 1, u->prone);
    put(r, at + 0x25, 1, u->countdown);
    put(r, at + 0x26, 1, u->target_side);
    put(r, at + 0x27, 1, u->smoke_timer);
    put(r, at + 0x28, 1, u->group);
    put(r, at + 0x29, 1, u->cargo);
    put(r, at + 0x2a, 1, u->ticks_since_hit);
    put(r, at + 0x2b, 1, u->ticks_since_shot);
    put(r, at + 0x2c, 1, u->ticks_stationary);
    put(r, at + 0x2d, 1, u->original_side);
    put(r, at + 0x2e, 1, u->deviation_timer);
    put(r, at + 0x2f, 1, u->death_delay);
    put(r, at + 0x30, 1, u->attacker_side);
    put(r, at + 0x31, 1, u->cloak_timer);
    put(r, at + 0x32, 2, u->attacker_index);
    put(r, at + 0x34, 4, (uint32_t)u->x);
    put(r, at + 0x38, 4, (uint32_t)u->y);
    put(r, at + 0x3c, 4, (uint32_t)u->altitude);
    put(r, at + 0x40, 4, (uint32_t)u->step_x);
    put(r, at + 0x44, 4, (uint32_t)u->step_y);
    put(r, at + 0x48, 1, u->destination_x);
    put(r, at + 0x49, 1, u->destination_y);
    put(r, at + 0x4a, 1, u->tile_x);
    put(r, at + 0x4b, 1, u->tile_y);
    put(r, at + 0x4c, 1, u->next_tile_x);
    put(r, at + 0x4d, 1, u->next_tile_y);
    put(r, at + 0x4e, 1, u->half_step);
    put(r, at + 0x4f, 1, u->steps_left);
    put(r, at + 0x50, 1, u->saved_destination_x);
    put(r, at + 0x51, 1, u->saved_destination_y);
    put(r, at + 0x52, 1, u->slot_next);
    put(r, at + 0x53, 1, u->slot_current);
    put(r, at + 0x54, 1, u->facing);
    put(r, at + 0x55, 1, u->turret_facing);
    put(r, at + 0x56, 1, u->wanted_turret_facing);
    put(r, at + 0x58, 2, u->refinery_index);
    put(r, at + 0x5a, 2, u->repair_pad_index);
    put_bytes(r, at + 0x5c, u->waypoint_x, WAYPOINT_COUNT);
    put_bytes(r, at + 0x68, u->waypoint_y, WAYPOINT_COUNT);
    put(r, at + 0x74, 1, u->waypoint_count);
    put(r, at + 0x75, 1, u->route_mode);
    put(r, at + 0x76, 2, u->route_budget);
    put(r, at + 0x78, 2, u->route_wait);
    put(r, at + 0x7a, 1, u->route_blocked);
}

static void put_building(Region *r, uint32_t at, const Building *b)
{
    put(r, at + 0x00, 4, (uint32_t)b->x);
    put(r, at + 0x04, 4, (uint32_t)b->y);
    put(r, at + 0x14, 1, b->target_tile_x);
    put(r, at + 0x15, 1, b->target_tile_y);
    put(r, at + 0x16, 1, b->origin_x);
    put(r, at + 0x17, 1, b->origin_y);
    put(r, at + 0x18, 1, b->far_x);
    put(r, at + 0x19, 1, b->far_y);
    put(r, at + 0x20, 1, b->frame);
    put(r, at + 0x21, 1, b->turret_facing);
    put(r, at + 0x24, 4, (uint32_t)b->hit_points);
    put(r, at + 0x28, 4, b->flags);
    put(r, at + 0x2c, 2, b->target_index);
    put(r, at + 0x30, 4, (uint32_t)b->state);
    put(r, at + 0x34, 1, b->template_index);
    put(r, at + 0x35, 1, b->selected);
    put(r, at + 0x36, 1, b->turret_turn_countdown);
    put(r, at + 0x37, 1, b->reload_countdown);
    put(r, at + 0x38, 1, b->flash_countdown);
    put(r, at + 0x3b, 1, b->death_countdown);
    put(r, at + 0x3c, 1, b->target_side);
    put(r, at + 0x3d, 1, b->smoke_timer);
    put(r, at + 0x3e, 1, b->build_up_counter);
    put(r, at + 0x3f, 1, b->activity_counter);
    put(r, at + 0x40, 1, b->owner_side);
    put(r, at + 0x41, 1, b->age);
    put(r, at + 0x42, 2, b->own_index);
    put(r, at + 0x44, 4, (uint32_t)b->animation_start_tick);
    put(r, at + 0x48, 4, (uint32_t)b->creation_tick);
    put(r, at + 0x4c, 4, b->smoke_emitters);
    put(r, at + 0x50, 1, b->attacker_side);
    put(r, at + 0x52, 2, b->attacker_index);
}

static void put_bullet(Region *r, uint32_t at, const Bullet *b)
{
    put(r, at + 0x00, 4, (uint32_t)b->steps);
    put(r, at + 0x04, 4, b->flags);
    put(r, at + 0x08, 4, (uint32_t)b->velocity_x);
    put(r, at + 0x0c, 4, (uint32_t)b->velocity_y);
    put(r, at + 0x10, 4, (uint32_t)b->speed);
    put(r, at + 0x14, 2, b->firer_index);
    put(r, at + 0x16, 2, b->target_index);
    put(r, at + 0x18, 1, b->type);
    put(r, at + 0x19, 1, b->target_side);
    put(r, at + 0x1a, 1, b->owner_side);
    put(r, at + 0x1b, 1, b->class_byte);
    put(r, at + 0x1c, 2, b->target_x);
    put(r, at + 0x1e, 2, b->target_y);
    put(r, at + 0x20, 4, (uint32_t)b->start_delay);
    put(r, at + 0x24, 4, (uint32_t)b->x);
    put(r, at + 0x28, 4, (uint32_t)b->y);
    put(r, at + 0x2c, 4, (uint32_t)b->height);
    put(r, at + 0x34, 4, (uint32_t)b->vertical_velocity);
    put(r, at + 0x44, 1, b->frame);
    put(r, at + 0x45, 1, b->facing);
    put(r, at + 0x46, 1, b->previous_facing);
}

static void put_explosion(Region *r, uint32_t at, const Explosion *e)
{
    put(r, at + 0x00, 1, e->type);
    put(r, at + 0x01, 1, e->frame);
    put(r, at + 0x02, 1, e->delay);
    put(r, at + 0x04, 4, e->flags);
    put(r, at + 0x08, 2, e->attached_unit);
    put(r, at + 0x0c, 4, (uint32_t)e->x);
    put(r, at + 0x10, 4, (uint32_t)e->y);
    put(r, at + 0x14, 4, (uint32_t)e->height);
    put(r, at + 0x30, 4, (uint32_t)e->velocity_x);
    put(r, at + 0x34, 4, (uint32_t)e->velocity_y);
}

/* One slot: the kind tag and links always, the body only when in use (the
   original's release clears +0x00..+0x7b, so a free body is all zero). A
   free slot's links are written by put_free_links. */
static void put_slot(Region *r, uint32_t at, const GameObject *object)
{
    put(r, at + 0x90, 4, (uint32_t)object->kind);
    if (object->kind == OBJECT_FREE) return;
    put(r, at + 0x7c, 4, index_or_none(object->next));
    put(r, at + 0x80, 4, index_or_none(object->previous));
    put(r, at + 0x8c, 2, object->index);
    switch (object->kind) {
    case OBJECT_UNIT: put_unit(r, at, &object->as.unit); break;
    case OBJECT_BUILDING: put_building(r, at, &object->as.building); break;
    case OBJECT_BULLET: put_bullet(r, at, &object->as.bullet); break;
    case OBJECT_EXPLOSION: put_explosion(r, at, &object->as.explosion); break;
    default: break;
    }
}

/* ---- side record (records.md "Side record") --------------------------- */

static void put_production(Region *r, uint32_t at, const ProductionRecord *record, int16_t original_type,
                           uint32_t last_byte_offset, uint8_t last_byte)
{
    put(r, at + 0x00, 2, (uint16_t)original_type);
    put(r, at + 0x02, 2, (uint16_t)record->progress);
    put(r, at + 0x04, 2, (uint16_t)record->previous_progress);
    put_float(r, at + 0x08, record->paid_running_total);
    put(r, at + 0x0c, 4, (uint32_t)record->paid);
    put(r, at + 0x10, 1, record->on_hold);
    if (last_byte_offset != 0) put(r, at + last_byte_offset, 1, last_byte);
}

/* The free slots as the original chains them (release 0x454cd0, take
   0x454c60): a stack of doubly linked slots, +0x80 the slot below, +0x7c
   the slot above (none for the top), side +0x0 the bottom and +0x4 the
   top. The port's free_stack holds the same order, bottom first; written
   so that a release order that differs shows when it happens, not only
   when a later allocation takes a different slot. (An emptied stack would
   leave the original's bottom pointer stale; the port does not write the
   bottom then.) */
static void put_free_links(Region *r, uint32_t at, const Side *side)
{
    for (int position = 0; position < side->free_count; position++) {
        uint32_t slot_at = at + SLOT_BASE + side->free_stack[position] * SLOT_SIZE;
        put(r, slot_at + 0x7c, 4, position + 1 < side->free_count ? side->free_stack[position + 1] : NO_INDEX);
        put(r, slot_at + 0x80, 4, position > 0 ? side->free_stack[position - 1] : NO_INDEX);
    }
    if (side->free_count > 0) put(r, at + 0x00, 4, side->free_stack[0]);
}

static void put_side(Region *r, uint32_t at, const Side *side)
{
    /* list anchors as slot indexes: free list top (+0x4), then the four kinds */
    put(r, at + 0x04, 4, side->free_count > 0 ? side->free_stack[side->free_count - 1] : NO_INDEX);
    put_free_links(r, at, side);
    static const ObjectKind kinds[4] = {OBJECT_UNIT, OBJECT_BUILDING, OBJECT_BULLET, OBJECT_EXPLOSION};
    for (int k = 0; k < 4; k++) {
        put(r, at + 0x08 + 8u * (uint32_t)k, 4, index_or_none(side->lists[kinds[k]].head));
        put(r, at + 0x0c + 8u * (uint32_t)k, 4, index_or_none(side->lists[kinds[k]].tail));
    }
    for (uint32_t i = 0; i < SIDE_POOL_SIZE; i++) put_slot(r, at + SLOT_BASE + i * SLOT_SIZE, &side->pool[i]);

    put(r, at + 0x24250, 1, side->active);
    put(r, at + 0x24252, 1, side->index);
    put(r, at + 0x24253, 1, side->house);
    put(r, at + 0x24254, 4, (uint32_t)side->spice);
    put(r, at + 0x24258, 4, (uint32_t)side->spice_capacity);
    put(r, at + 0x2425c, 4, (uint32_t)side->cash);
    put(r, at + 0x24260, 4, (uint32_t)side->cash_drip);
    put(r, at + 0x24264, 4, (uint32_t)side->spice_drip);
    for (uint32_t t = 0; t < MAX_UNIT_TEMPLATES; t++) {
        put(r, at + 0x24268 + 4 * t, 4, (uint32_t)side->starport_ordered[t]);
        put(r, at + 0x24358 + 4 * t, 4, (uint32_t)side->starport_stock[t]);
        put(r, at + 0x24448 + 4 * t, 4, (uint32_t)side->starport_price[t]);
        put(r, at + 0x24628 + 4 * t, 4, (uint32_t)side->live_units_per_template[t]);
        put(r, at + 0x24788 + 4 * t, 4, (uint32_t)side->units_created_per_template[t]);
        put(r, at + 0x24a10 + 4 * t, 4, (uint32_t)side->units_lost_per_template[t]);
    }
    put(r, at + 0x24538, 4, (uint32_t)side->starport_timer);
    put(r, at + 0x2453c, 4, (uint32_t)side->stock_timer);
    put(r, at + 0x24540, 4, (uint32_t)side->starport_order_total);
    put_bytes(r, at + 0x24544, side->upgrade_level, TYPE_COUNT);
    put(r, at + 0x245a8, 4, (uint32_t)side->power_supply);
    put(r, at + 0x245ac, 4, (uint32_t)side->power_demand);
    put(r, at + 0x245b0, 4, (uint32_t)side->power_ratio);
    put(r, at + 0x245b4, 4, (uint32_t)side->shown_power_ratio);
    put(r, at + 0x245b8, 1, (uint32_t)side->live_harvesters);
    put(r, at + 0x245c0, 1, (uint32_t)side->live_carryalls);
    put_bytes(r, at + 0x245c1, side->buildings_of_type, TYPE_COUNT);
    put_bytes(r, at + 0x24718, side->building_available, MAX_BUILDING_TEMPLATES);
    put(r, at + 0x2477c, 4, (uint32_t)side->spice_harvested);
    put(r, at + 0x24780, 4, (uint32_t)side->units_created);
    put(r, at + 0x24784, 4, (uint32_t)side->buildings_created);
    for (uint32_t t = 0; t < MAX_BUILDING_TEMPLATES; t++) {
        put(r, at + 0x24878 + 4 * t, 4, (uint32_t)side->buildings_created_per_template[t]);
    }
    put(r, at + 0x24a08, 4, (uint32_t)side->units_lost);
    put(r, at + 0x24a0c, 4, (uint32_t)side->buildings_lost);
    put(r, at + 0x24c90, 4, (uint32_t)side->enemy_units_destroyed);
    put(r, at + 0x24c94, 4, (uint32_t)side->enemy_buildings_destroyed);
    for (uint32_t i = 0; i < MAX_UNIT_TEMPLATES * SIDE_COUNT; i++) {
        put(r, at + 0x24c98 + 4 * i, 4, (uint32_t)side->units_killed_per_victim[i]);
    }
    for (uint32_t i = 0; i < MAX_BUILDING_TEMPLATES * SIDE_COUNT; i++) {
        put(r, at + 0x25418 + 4 * i, 4, (uint32_t)side->buildings_killed_per_victim[i]);
    }
    /* the 11 primary slots +0x26098..+0x260ac (building.c PRIMARY_KINDS) */
    for (uint32_t i = 0; i < 11; i++) put(r, at + 0x26098 + 2 * i, 2, side->primary[i]);
    put(r, at + 0x260b0, 4, index_or_none(side->last_unit_added));    /* a slot pointer in the original */
    put(r, at + 0x260b4, 4, (uint32_t)side->building_icon_count);
    put(r, at + 0x260b8, 4, (uint32_t)side->announced_building_icons);
    put(r, at + 0x261ac, 4, (uint32_t)side->unit_icon_count);
    put(r, at + 0x261b0, 4, (uint32_t)side->announced_unit_icons);
    /* the icon lists are dword[60] in the original (0x260bc..0x261ac, 0x261b4..0x262a4); -1 is empty */
    for (uint32_t i = 0; i < ICON_LIST_SIZE; i++) {
        put(r, at + 0x260bc + 4 * i, 4, (uint32_t)(int32_t)(int8_t)side->building_icons[i]);
        put(r, at + 0x261b4 + 4 * i, 4, (uint32_t)(int32_t)(int8_t)side->unit_icons[i]);
    }
    put(r, at + 0x262a4, 1, side->purchase_queued);
    put(r, at + 0x262a5, 1, side->starport_order_pending);
    /* starport and upgrade page slots, dword[8] each (0x262a8, 0x262c8) */
    for (uint32_t i = 0; i < STARPORT_OFFERS; i++) {
        put(r, at + 0x262a8 + 4 * i, 4, (uint32_t)(int32_t)(int8_t)side->starport_offers[i]);
        put(r, at + 0x262c8 + 4 * i, 4, (uint32_t)(int32_t)(int8_t)side->starport_upgrades[i]);
    }
    put(r, at + 0x262e8, 1, side->base_top);
    put(r, at + 0x262e9, 1, side->base_bottom);
    put(r, at + 0x262ea, 1, side->base_left);
    put(r, at + 0x262eb, 1, side->base_right);
    /* delivery entries, 10 x 0x38 (05-buildings-production-economy/starport-and-delivery.md) */
    for (uint32_t i = 0; i < DELIVERY_SLOTS; i++) {
        const Delivery *d = &side->deliveries[i];
        uint32_t e = at + 0x262ec + i * 0x38;
        put(r, e + 0x3, 1, d->active);
        /* a free entry carries no state: the original leaves old or initial
           bytes in it that nothing reads before the entry is filled again */
        if (!d->active) continue;
        put(r, e + 0x0, 1, d->x);
        put(r, e + 0x1, 1, d->y);
        put(r, e + 0x2, 1, d->launched);
        put(r, e + 0x4, 4, (uint32_t)d->due_tick);
        /* the list up to its 0xff end: bytes behind the end are never read
           (the original fills them with 0xff, the port with 0) */
        for (uint32_t u = 0; u < DELIVERY_UNITS; u++) {
            put(r, e + 0x8 + u, 1, d->units[u]);
            if (d->units[u] == 0xff) break;
        }
        put(r, e + 0x35, 1, d->kind);
        put(r, e + 0x36, 1, d->action);
    }
    /* production records (05-buildings-production-economy/production.md) */
    put_production(r, at + 0x2651c, &side->building_build, side->building_build.type,
                   0x11, side->building_build.placement_pending);
    for (uint32_t i = 0; i < UNIT_QUEUE_SLOTS; i++) {
        put_production(r, at + 0x26530 + i * 0x14, &side->unit_queue[i], side->unit_queue[i].type, 0x11,
                       side->unit_queue[i].launched);
    }
    put_production(r, at + 0x265f8, &side->upgrade_build, side->upgrade_build.type, 0, 0);
    /* carryall requests, 32 x 0x14 (03-units/pickup-queue.md) */
    for (uint32_t i = 0; i < CARRYALL_REQUEST_SLOTS; i++) {
        const CarryallRequest *q = &side->requests[i];
        uint32_t e = at + 0x2660c + i * 0x14;
        put(r, e + 0x0, 1, q->pickup_x);
        put(r, e + 0x1, 1, q->pickup_y);
        put(r, e + 0x2, 1, q->drop_x);
        put(r, e + 0x3, 1, q->drop_y);
        put(r, e + 0x4, 1, q->kind);
        put(r, e + 0x5, 1, q->status);
        put(r, e + 0x6, 2, q->unit);
        put(r, e + 0x8, 2, q->carrier);
        put(r, e + 0xc, 4, (uint32_t)q->age);
        put(r, e + 0x10, 4, (uint32_t)q->saved_state);
    }
    put(r, at + 0x2688c, 1, side->request_count);
    put(r, at + 0x2688d, 1, side->carryalls_in_requests);
}

/* ---- opponent record (07-opponent/record.md) ---------------------------- */

static void put_opponent(Region *r, uint32_t at, const Opponent *o)
{
    /* the record as the mission file gave it, working fields overlaid below */
    put_bytes(r, at, o->params, OPPONENT_RECORD_SIZE);
    put(r, at + 0x00, 1, o->side);
    put(r, at + 0x01, 1, o->active);
    put(r, at + 0x02, 1, o->cached_target_side);
    put(r, at + 0x06, 1, o->broke);
    put(r, at + 0x08, 1, o->ignore_stash);
    put(r, at + 0x09, 1, o->pressure);
    put(r, at + 0x0c, 4, (uint32_t)o->empty_slot_passes);
    put(r, at + 0x10, 4, (uint32_t)o->repair_pass_counter);
    put(r, at + 0x18, 4, (uint32_t)o->cached_target_age);
    put(r, at + 0x1f, 1, o->pick_next);
    put(r, at + 0x24, 4, (uint32_t)o->remembered_x);
    put(r, at + 0x28, 4, (uint32_t)o->remembered_y);
    for (uint32_t g = 0; g < OPPONENT_GROUPS; g++) {
        const OpponentGroup *group = &o->groups[g];
        uint32_t e = at + 0x2c + g * 0x2c;
        put(r, e + 0x00, 1, group->target_side);
        put(r, e + 0x02, 2, group->target_index);
        put(r, e + 0x08, 4, (uint32_t)group->budget);
        put(r, e + 0x0c, 4, (uint32_t)group->strength);
        put(r, e + 0x10, 4, (uint32_t)group->initial_strength);
        put(r, e + 0x14, 4, (uint32_t)group->idle_passes);
        put(r, e + 0x18, 4, (uint32_t)group->passes);
        put(r, e + 0x1c, 1, group->purpose);
        put(r, e + 0x1d, 1, group->stage);
        put(r, e + 0x20, 4, group->flags);
        put(r, e + 0x24, 1, group->point_x);
        put(r, e + 0x25, 1, group->point_y);
        put(r, e + 0x26, 1, group->active);
        put(r, e + 0x27, 1, group->delivery_action);
        put(r, e + 0x28, 1, group->defend_area);
    }
    for (uint32_t i = 0; i < OPPONENT_INITIAL_BUILDINGS; i++) {
        const InitialBuilding *b = &o->initial[i];
        uint32_t e = at + 0x5ac + i * 0x10;
        put(r, e + 0x0, 1, b->x);
        put(r, e + 0x1, 1, b->y);
        put(r, e + 0x2, 2, b->index);
        put(r, e + 0x8, 4, (uint32_t)b->rebuild_delay);
        put(r, e + 0xc, 1, b->template_index);
        put(r, e + 0xd, 1, b->alive);
    }
    put(r, at + 0xf0c, 1, (uint32_t)o->initial_count);
    put(r, at + 0xf18, 4, (uint32_t)o->attack_timer);
    put(r, at + 0xf2c, 4, (uint32_t)o->box_x1);
    put(r, at + 0xf30, 4, (uint32_t)o->box_y1);
    put(r, at + 0xf34, 4, (uint32_t)o->box_x2);
    put(r, at + 0xf38, 4, (uint32_t)o->box_y2);
    put(r, at + 0xf54, 1, o->need_harvesters);
    put(r, at + 0xf57, 1, (uint32_t)o->base_x);
    put(r, at + 0xf58, 1, (uint32_t)o->base_y);
    put_float(r, at + 0xf68, o->starport_factor);
    put(r, at + 0x19ec, 1, o->has_sidebar);
    put(r, at + 0x1d07, 1, o->defend_group);
    put(r, at + 0x1d1d, 1, o->emergency);
    put(r, at + 0x1d28, 4, (uint32_t)o->unit_build_counter);
    put(r, at + 0x1d3c, 1, o->base_group);
    put(r, at + 0x1d3d, 1, o->guard_group);
    put(r, at + 0x1d40, 4, index_or_none(o->saved_selection));
    put(r, at + 0x1d46, 1, o->repair_pad_group);
    put(r, at + 0x1d47, 1, (uint32_t)o->pending_x);
    put(r, at + 0x1d48, 1, (uint32_t)o->pending_y);
    put(r, at + 0x1d49, 1, o->placement_pending);
    put(r, at + 0x1d4a, 1, (uint32_t)o->pending_template);
    put(r, at + 0x1d4c, 4, (uint32_t)o->failed_attempts);
    put(r, at + 0x1d50, 1, o->concrete_mask);
}

/* ---- file -------------------------------------------------------------- */

static void write_region(FILE *file, const Region *region)
{
    char name[DUMP_CHUNK_NAME_SIZE] = {0};
    strncpy(name, region->name, DUMP_CHUNK_NAME_SIZE - 1);
    uint32_t header[3] = {region->address, region->size, DUMP_CHUNK_MASKED};
    fwrite(name, 1, sizeof name, file);
    fwrite(header, 4, 3, file);
    fwrite(region->data, 1, region->size, file);
    fwrite(region->mask, 1, region->size, file);
}

/* The regions of one dump, in the order the original side writes them
   (difftest/original/src/difftest_hook.c, DUMP_REGIONS, then the order
   queue and the radar images). */
enum {
    R_SIDES, R_CELLS, R_CRATES, R_OPPONENTS, R_HOSTILITY, R_MAP_SIZE, R_RNG, R_TICKS, R_MISSION_TIMER, R_WON,
    R_LOST, R_MAX_CRATES, R_REVEAL_COUNTER, R_SHAKE_TICKS, R_SHAKE_OFFSET, R_SIDE_HOUSE, R_SPICE_PATTERN,
    R_CRATER_X, R_CRATER_Y, R_FLAGS,
    R_EVENTS, R_EVENT_COUNT, R_CONDITIONS, R_CONDITION_COUNT, R_MISSION_HEADER, R_HAS_BASE, R_HAS_UNITS,
    R_SIDE_FORCE, R_DECIDED, R_HUMAN_ALIVE, R_OUTCOME_SAID, R_END_COUNTDOWN, R_ELIMINATION, R_ELIMINATED,
    R_PARTICLES, R_PARTICLE_COUNT, R_SIDE_COLOUR, R_INTERFACE_FLAGS, R_ORDER_SEQUENCE, R_ORDER_LATENCY,
    R_TICK_RANDOM, R_LOCAL_SIDE, R_GAME_TYPE, R_DIFFICULTY, R_WORMS_OPTION, R_MTPS,
    R_ORDER_QUEUE, R_RADAR_FULL8, R_RADAR_FULL16, R_RADAR_SHOWN8, R_RADAR_SHOWN16,
    R_MESSAGE_LINES, R_PALETTE, R_SPEECH, R_SPEECH_PLAYING, R_SPEECH_STAMPS,
    R_INTERFACE, R_BUTTONS, R_POINTER_MODE, R_VIEW, R_GROUP_LATCH, R_MOVE_MARKERS, R_BLINK,
    REGION_COUNT
};

static const struct {
    const char *name;
    uint32_t address;
    uint32_t size;
} REGION_TABLE[REGION_COUNT] = {
    [R_SIDES] = {"sides", DUMP_SIDES_ADDRESS, DUMP_SIDE_STRIDE * DUMP_SIDE_COUNT},
    [R_CELLS] = {"cells", DUMP_CELLS_ADDRESS, DUMP_CELL_SIZE * DUMP_CELL_COUNT},
    [R_CRATES] = {"crates", DUMP_CRATES_ADDRESS, DUMP_CRATE_SIZE * DUMP_CRATE_COUNT},
    [R_OPPONENTS] = {"opponents", DUMP_OPPONENTS_ADDRESS, DUMP_OPPONENT_STRIDE * 8},
    [R_HOSTILITY] = {"hostility", DUMP_HOSTILITY_ADDRESS, 64},
    [R_MAP_SIZE] = {"map_size", DUMP_MAP_SIZE_ADDRESS, 8},
    [R_RNG] = {"rng", 0x4e9640, 4},
    [R_TICKS] = {"ticks", 0x50ff64, 4},
    [R_MISSION_TIMER] = {"mission_timer", 0x6b0dd0, 4},
    [R_WON] = {"won", 0x6b0dd4, 1},
    [R_LOST] = {"lost", 0x6b0dd8, 1},
    [R_MAX_CRATES] = {"max_crates", 0x540ba8, 1},
    [R_REVEAL_COUNTER] = {"reveal_counter", 0x540bac, 4},
    [R_SHAKE_TICKS] = {"shake_ticks", 0x510440, 2},
    [R_SHAKE_OFFSET] = {"shake_offset", 0x51043c, 2},
    [R_SIDE_HOUSE] = {"side_house", 0x8c9198, 8},
    [R_SPICE_PATTERN] = {"spice_pattern", 0x789050, 64},
    [R_CRATER_X] = {"crater_x", 0x4fc9e0, 64},
    [R_CRATER_Y] = {"crater_y", 0x4fb930, 64},
    [R_FLAGS] = {"flags", 0x6d06e8, 64},
    [R_EVENTS] = {"events", DUMP_EVENTS_ADDRESS, DUMP_EVENT_SIZE * DUMP_EVENT_COUNT},
    [R_EVENT_COUNT] = {"event_count", 0x6aef2c, 1},
    [R_CONDITIONS] = {"conditions", DUMP_CONDITIONS_ADDRESS, DUMP_CONDITION_SIZE * DUMP_CONDITION_COUNT},
    [R_CONDITION_COUNT] = {"condition_count", 0x6b0dc0, 1},
    [R_MISSION_HEADER] = {"mission_header", 0x6b1328, 0x28},
    [R_HAS_BASE] = {"has_base", 0x6b1320, 8},
    [R_HAS_UNITS] = {"has_units", 0x6b0dc8, 8},
    [R_SIDE_FORCE] = {"side_force", 0x6b0db8, 8},
    [R_DECIDED] = {"decided", 0x6aef28, 1},
    [R_HUMAN_ALIVE] = {"human_alive", 0x6afbb0, 1},
    [R_OUTCOME_SAID] = {"outcome_said", 0x50ff70, 1},
    [R_END_COUNTDOWN] = {"end_countdown", 0x50f0b0, 4},
    [R_ELIMINATION] = {"elimination", 0x790640, 8},
    [R_ELIMINATED] = {"eliminated", 0x790908, 1},
    [R_PARTICLES] = {"particles", DUMP_PARTICLES_ADDRESS, DUMP_PARTICLE_SIZE * DUMP_PARTICLE_COUNT},
    [R_PARTICLE_COUNT] = {"particle_count", 0x6ca460, 4},
    [R_SIDE_COLOUR] = {"side_colour", 0x510140, 8},
    [R_INTERFACE_FLAGS] = {"interface_flags", 0x50eff0, 2},
    [R_ORDER_SEQUENCE] = {"order_sequence", 0x6b1da0, 4},
    [R_ORDER_LATENCY] = {"order_latency", 0x4ddca0, 4},
    [R_TICK_RANDOM] = {"tick_random", 0x510528, 2},
    [R_LOCAL_SIDE] = {"local_side", 0x7941d4, 1},
    [R_GAME_TYPE] = {"game_type", 0x790904, 4},
    [R_DIFFICULTY] = {"difficulty", 0x4e3084, 2},
    [R_WORMS_OPTION] = {"worms_option", 0x6b2378, 1},
    [R_MTPS] = {"mtps", 0x6b2398, 2},
    [R_ORDER_QUEUE] = {"order_queue", DUMP_ORDER_QUEUE_ADDRESS, DUMP_ORDER_SIZE * DUMP_ORDER_COUNT},
    /* the radar chunks are sized to the map when written */
    [R_RADAR_FULL8] = {"radar_full8", 0x77a994, 0},
    [R_RADAR_FULL16] = {"radar_full16", 0x77a994, 0},
    [R_RADAR_SHOWN8] = {"radar_shown8", 0x6d06e0, 0},
    [R_RADAR_SHOWN16] = {"radar_shown16", 0x6d06e0, 0},
    /* round 3: the message store (09-interface-ingame/messages-and-cash.md) */
    [R_MESSAGE_LINES] = {"message_lines", 0x4fca88, 0x2b4},
    /* round 4: gPalette_794170, 256 x (R, G, B) in 6-bit levels; written
       only at depth 8 (the original's hook writes it only for an 8-bit game) */
    [R_PALETTE] = {"palette", 0x794170, 768},
    /* round 4: the speech rings (11-audio/speech.md): gSpeechTail_78e0c0[2],
       gSpeechRing_78e0c8[5 * 2] (entry i of ring p at i * 2 + p),
       gSpeechHead_78e0f0[2]; gSpeechPlaying_78e16c; and lastPlayed_8 of
       every gSampleTable_790090 entry (the chunk is sized to the table) */
    [R_SPEECH] = {"speech", 0x78e0c0, 0x38},
    [R_SPEECH_PLAYING] = {"speech_playing", 0x78e16c, 4},
    [R_SPEECH_STAMPS] = {"speech_stamps", 0x790090, 0},
    /* round 4, scenarios with player input (09-interface-ingame): the block
       0x50efa0..0x50efef (records.md globals; 0x50eff0 / 0x50eff1 are
       "interface_flags"), the fifteen sidebar button records 0x50ee38, the
       pointer mode 0x7941d0, the view origin 0x7941c8 / 0x7941cc, the group
       key latches 0x50f120, the click puffs 0x50f000 and the build and
       upgrade pages' blink counters 0x50b7c8 / 0x50b7cc */
    [R_INTERFACE] = {"interface", 0x50efa0, 0x50},
    [R_BUTTONS] = {"buttons", 0x50ee38, 15 * 0x18},
    [R_POINTER_MODE] = {"pointer_mode", 0x7941d0, 4},
    [R_VIEW] = {"view", 0x7941c8, 8},
    [R_GROUP_LATCH] = {"group_latch", 0x50f120, 10},
    [R_MOVE_MARKERS] = {"move_markers", 0x50f000, 10 * 0x10},
    [R_BLINK] = {"blink", 0x50b7c8, 8},
};

/* Mission event record (06-mission-script-campaign/mission-file.md). */
static void put_event(Region *r, uint32_t at, const MissionEvent *e)
{
    put(r, at + 0x00, 4, (uint32_t)e->x);
    put(r, at + 0x04, 4, (uint32_t)e->y);
    put(r, at + 0x08, 4, (uint32_t)e->value);
    put(r, at + 0x0c, 1, e->condition_count);
    put(r, at + 0x0d, 1, e->action);
    put(r, at + 0x0e, 1, e->unit_count);
    put(r, at + 0x0f, 1, e->side);
    put(r, at + 0x10, 1, e->second_side);
    put(r, at + 0x11, 1, e->allegiance);
    put(r, at + 0x12, 1, e->deploy_action);
    for (uint32_t k = 0; k < EVENT_CONDITION_SLOTS; k++) {
        put(r, at + 0x13 + k, 1, (uint8_t)e->condition[k]);
        put(r, at + 0x21 + k, 1, e->negate[k]);
    }
    put_bytes(r, at + 0x2f, e->unit, EVENT_UNIT_SLOTS);
    put(r, at + 0x44, 4, (uint32_t)e->message_id);
}

/* Mission condition record (mission-file.md). */
static void put_condition(Region *r, uint32_t at, const MissionCondition *c)
{
    put(r, at + 0x00, 4, (uint32_t)c->timer);
    put(r, at + 0x04, 4, (uint32_t)c->timer_copy);
    put(r, at + 0x08, 4, (uint32_t)c->value);
    put(r, at + 0x0c, 4, (uint32_t)c->x);
    put(r, at + 0x10, 4, (uint32_t)c->y);
    put_float(r, at + 0x14, c->percentage);
    put(r, at + 0x18, 1, c->side);
    put(r, at + 0x19, 1, c->type);
    put(r, at + 0x1a, 1, c->building);
    put(r, at + 0x1b, 1, c->unit_or_operator);
}

/* Sand particle (10-render particles.md). The colour word +0x14 is the
   value the original stored at the spawn; the port keeps the tile and the
   pixel and resolves it as its draw does (map_view_particle_colour). It is
   marked only at depth 8 and only while the particle is in use (a freed
   record keeps its old word in both, but the port's never-used records
   cannot be told from used ones). */
static void put_particle(Region *r, uint32_t at, const Particle *p, const DumpSources *sources)
{
    put_float(r, at + 0x00, p->x);
    put_float(r, at + 0x04, p->y);
    put_float(r, at + 0x08, p->velocity_x);
    put_float(r, at + 0x0c, p->velocity_y);
    put(r, at + 0x10, 4, (uint32_t)p->life);
    put(r, at + 0x16, 1, p->active);
    uint16_t colour;
    if (sources->depth == 8 && p->active && sources->tiles != NULL &&
        map_view_particle_colour(p, sources->tiles, sources->shade, &colour)) {
        put(r, at + 0x14, 2, colour);
    }
}

/* An order record as the original's queue node holds it
   (01-foundations/order-queue.md; the fields the hook and the Generate*
   functions fill). */
static void put_order(Region *r, uint32_t at, const Order *o)
{
    put(r, at + 0x08, 4, o->execute_tick);
    put(r, at + 0x0c, 4, o->sequence);
    put(r, at + 0x14, 4, o->building_x);
    put(r, at + 0x18, 2, o->building_y);
    put(r, at + 0x1a, 2, o->tile_x);
    put(r, at + 0x1c, 2, o->tile_y);
    put(r, at + 0x1e, 2, o->target_index);
    put(r, at + 0x20, 2, o->count);
    put(r, at + 0x22, 1, o->target_side);
    put(r, at + 0x23, 1, o->type);
    put(r, at + 0x24, 1, o->side);
    for (uint32_t i = 0; i < o->count && i < ORDER_MAX_ENTRIES; i++) put(r, at + 0x26 + 2 * i, 2, (uint16_t)o->list[i]);
}

/* The mission script, the side status and the outcome (core/campaign.h). */
static void fill_mission(const World *world, Region *regions)
{
    const Campaign *campaign = &world->campaign;
    for (uint32_t i = 0; i < MAX_EVENTS; i++) put_event(&regions[R_EVENTS], i * DUMP_EVENT_SIZE, &campaign->events[i]);
    for (uint32_t i = 0; i < MAX_CONDITIONS; i++) {
        put_condition(&regions[R_CONDITIONS], i * DUMP_CONDITION_SIZE, &campaign->conditions[i]);
    }
    put(&regions[R_EVENT_COUNT], 0, 1, (uint32_t)campaign->event_count);
    put(&regions[R_CONDITION_COUNT], 0, 1, (uint32_t)campaign->condition_count);
    for (uint32_t s = 0; s < SIDE_COUNT; s++) {
        put(&regions[R_MISSION_HEADER], s, 1, world->sides[s].tech_level);
        put(&regions[R_MISSION_HEADER], 8 + 4 * s, 4, (uint32_t)world->sides[s].starting_cash);
        put(&regions[R_HAS_BASE], s, 1, campaign->has_base[s]);
        put(&regions[R_HAS_UNITS], s, 1, campaign->has_units[s]);
        put(&regions[R_SIDE_FORCE], s, 1, campaign->category[s]);
        put(&regions[R_ELIMINATION], s, 1, campaign->elimination_order[s]);
        put(&regions[R_SIDE_COLOUR], s, 1, world->sides[s].colour);
    }
    put(&regions[R_DECIDED], 0, 1, campaign->decided);
    put(&regions[R_HUMAN_ALIVE], 0, 1, campaign->human_alive);
    put(&regions[R_OUTCOME_SAID], 0, 1, campaign->outcome_announced);
    put(&regions[R_END_COUNTDOWN], 0, 4, (uint32_t)campaign->end_countdown);
    put(&regions[R_ELIMINATED], 0, 1, campaign->eliminated_count);
}

/* Particles, orders, radar and the single globals of round 2. */
static void fill_round_two(const World *world, const DumpSources *sources, Region *regions)
{
    for (uint32_t i = 0; i < PARTICLE_COUNT && i < DUMP_PARTICLE_COUNT; i++) {
        put_particle(&regions[R_PARTICLES], i * DUMP_PARTICLE_SIZE, &world->particles.items[i], sources);
    }
    put(&regions[R_PARTICLE_COUNT], 0, 4, (uint32_t)world->particles.count);
    const Side *local = &world->sides[world->local_side];
    put(&regions[R_INTERFACE_FLAGS], 0, 1, local->low_money_announced);
    put(&regions[R_INTERFACE_FLAGS], 1, 1, world->radar_announced);
    put(&regions[R_ORDER_SEQUENCE], 0, 4, world->orders.next_sequence);
    put(&regions[R_ORDER_LATENCY], 0, 4, (uint32_t)world->order_latency);
    put(&regions[R_TICK_RANDOM], 0, 2, world->tick_random);
    put(&regions[R_LOCAL_SIDE], 0, 1, world->local_side);
    put(&regions[R_GAME_TYPE], 0, 4, (uint32_t)world->game_type);
    put(&regions[R_DIFFICULTY], 0, 2, (uint32_t)world->difficulty);
    put(&regions[R_WORMS_OPTION], 0, 1, world->worms_option);
    put(&regions[R_MTPS], 0, 2, world->measured_ticks_per_second);
    /* the queue records in the order the queue holds them, every record
       marked (unused ones are zero in the original too) */
    Region *queue = &regions[R_ORDER_QUEUE];
    memset(queue->mask, 0xff, queue->size);
    for (int i = 0; i < world->orders.count && i < (int)DUMP_ORDER_COUNT; i++) {
        uint32_t at = (uint32_t)i * DUMP_ORDER_SIZE;
        /* bytes the port does not keep (+0x00..+0x07, +0x10, the list past
           its count) are left unmarked inside a used record */
        memset(queue->mask + at, 0, DUMP_ORDER_SIZE);
        put_order(queue, at, &world->orders.orders[i]);
    }
    /* radar: one byte or one word per cell, pitch = map width */
    uint32_t cells = (uint32_t)(world->radar.width * world->radar.height);
    for (uint32_t i = 0; i < cells; i++) {
        put(&regions[R_RADAR_FULL8], i, 1, world->radar.full[i]);
        put(&regions[R_RADAR_SHOWN8], i, 1, world->radar.visible[i]);
        put(&regions[R_RADAR_FULL16], 2 * i, 2, world->radar.full16[i]);
        put(&regions[R_RADAR_SHOWN16], 2 * i, 2, world->radar.visible16[i]);
    }
}

/* The speech rings and request ticks of the audio module. The port's ring
   `head` is the write index (gSpeechTail), `tail` the read index
   (gSpeechHead). */
static void put_speech(Region *regions, const Audio *audio)
{
    for (uint32_t p = 0; p < 2; p++) {
        const VoiceQueue *queue = &audio->queues[p];
        put(&regions[R_SPEECH], 4 * p, 4, (uint32_t)queue->head);
        put(&regions[R_SPEECH], 0x30 + 4 * p, 4, (uint32_t)queue->tail);
        for (uint32_t i = 0; i < VOICE_QUEUE_SLOTS; i++) {
            put(&regions[R_SPEECH], 8 + 4 * (i * 2 + p), 4, (uint32_t)queue->sounds[i]);
        }
    }
    put(&regions[R_SPEECH_PLAYING], 0, 4, audio->speech_playing);
    for (uint32_t id = 0; 4 * id < regions[R_SPEECH_STAMPS].size; id++) {
        put(&regions[R_SPEECH_STAMPS], 4 * id, 4, audio->last_requested[id]);
    }
}

/* The interface's globals (see the region table). Not kept by the port:
   0x50efa4 (the page drawn last frame) and the button records' images,
   positions and +0x15 (the state drawn last). */
static void put_interface(Region *regions, const Interface *interface)
{
    Region *block = &regions[R_INTERFACE];
    put(block, 0x00, 4, (uint32_t)interface->sidebar_page);
    put(block, 0x08, 4, (uint32_t)interface->cursor_mode);
    put(block, 0x0c, 1, interface->map_toggle);
    put(block, 0x0d, 1, interface->placement_valid);
    put(block, 0x10, 4, (uint32_t)interface->building_scroll);
    put(block, 0x14, 4, (uint32_t)interface->unit_scroll);
    put(block, 0x18, 4, (uint32_t)interface->building_scroll_drawn);
    put(block, 0x1c, 4, (uint32_t)interface->unit_scroll_drawn);
    put(block, 0x20, 4, (uint32_t)interface->drag_x);
    put(block, 0x24, 4, (uint32_t)interface->drag_y);
    put(block, 0x28, 1, interface->dragging);
    for (uint32_t slot = 0; slot < VIEW_BOOKMARKS; slot++) {
        put(block, 0x2c + 8 * slot, 4, (uint32_t)interface->bookmark_x[slot]);
        put(block, 0x30 + 8 * slot, 4, (uint32_t)interface->bookmark_y[slot]);
    }
    put(block, 0x4c, 4, (uint32_t)interface->radar_fade_next);
    for (uint32_t button = 0; button < 15 && button < UI_BUTTON_COUNT; button++) {
        put(&regions[R_BUTTONS], 0x18 * button + 0x14, 1, interface->button_state[button]);
    }
    put(&regions[R_POINTER_MODE], 0, 4, (uint32_t)interface->cursor_id);
    put(&regions[R_VIEW], 0, 4, (uint32_t)interface->view.scroll_x);
    put(&regions[R_VIEW], 4, 4, (uint32_t)interface->view.scroll_y);
    for (uint32_t group = 0; group < CONTROL_GROUPS; group++) {
        put(&regions[R_GROUP_LATCH], group, 1, interface->group_key_latched[group]);
    }
    for (uint32_t i = 0; i < MOVE_MARKER_COUNT; i++) {
        const MoveMarker *marker = &interface->move_markers[i];
        put(&regions[R_MOVE_MARKERS], 0x10 * i, 4, (uint32_t)marker->x);
        put(&regions[R_MOVE_MARKERS], 0x10 * i + 4, 4, (uint32_t)marker->y);
        put(&regions[R_MOVE_MARKERS], 0x10 * i + 8, 4, (uint32_t)marker->frame);
        put(&regions[R_MOVE_MARKERS], 0x10 * i + 0xc, 4, (uint32_t)marker->delay);
    }
    put(&regions[R_BLINK], 0, 4, (uint32_t)interface->build_blink);
    put(&regions[R_BLINK], 4, 4, (uint32_t)interface->upgrade_blink);
}

/* Fill every region; the names and addresses are those the original side
   writes. */
static bool fill_regions(const World *world, const DumpSources *sources, Region *regions)
{
    uint32_t radar_cells = (uint32_t)(world->radar.width * world->radar.height);
    for (int i = 0; i < REGION_COUNT; i++) {
        uint32_t size = REGION_TABLE[i].size;
        if (i == R_RADAR_FULL8 || i == R_RADAR_SHOWN8) size = radar_cells;
        if (i == R_RADAR_FULL16 || i == R_RADAR_SHOWN16) size = 2 * radar_cells;
        if (i == R_SPEECH_STAMPS && sources->audio != NULL) {
            size_t count = sources->audio->data->samples.count;
            size = 4 * (uint32_t)(count < SOUND_TABLE_SIZE ? count : SOUND_TABLE_SIZE);
        }
        if (!region_open(&regions[i], REGION_TABLE[i].name, REGION_TABLE[i].address, size > 0 ? size : 1)) return false;
    }
    if (sources->depth == 8 && sources->game_palette != NULL) {
        const Palette *palette = sources->game_palette;
        for (uint32_t i = 0; i < 256; i++) {
            put(&regions[R_PALETTE], 3 * i, 1, palette->red[i] >> 2u);
            put(&regions[R_PALETTE], 3 * i + 1, 1, palette->green[i] >> 2u);
            put(&regions[R_PALETTE], 3 * i + 2, 1, palette->blue[i] >> 2u);
        }
    }
    for (uint32_t s = 0; s < SIDE_COUNT; s++) put_side(&regions[R_SIDES], s * DUMP_SIDE_STRIDE, &world->sides[s]);
    /* cells: row table y * width (records.md "Map cells") */
    const Map *map = &world->map;
    for (int y = 0; y < map->height; y++) {
        for (int x = 0; x < map->width; x++) {
            const MapCell *cell = &map->cells[y * map->width + x];
            uint32_t at = (uint32_t)(y * map->width + x) * DUMP_CELL_SIZE;
            put(&regions[R_CELLS], at + 0x0, 2, cell->tile);
            put(&regions[R_CELLS], at + 0x4, 4, cell->flags);
            put(&regions[R_CELLS], at + 0x8, 1, cell->shroud);
            put(&regions[R_CELLS], at + 0x9, 1, cell->concrete_damage);
        }
    }
    for (uint32_t i = 0; i < SPECIAL_COUNT; i++) {
        const SpecialEntry *entry = &world->specials.entries[i];
        uint32_t at = i * DUMP_CRATE_SIZE;
        put(&regions[R_CRATES], at + 0x0, 1, entry->x);
        put(&regions[R_CRATES], at + 0x1, 1, entry->y);
        put(&regions[R_CRATES], at + 0x2, 1, entry->stage);
        put(&regions[R_CRATES], at + 0x3, 1, entry->active);
        put(&regions[R_CRATES], at + 0x4, 1, entry->puff_count);
        put(&regions[R_CRATES], at + 0x5, 1, entry->bursts_left);
        put(&regions[R_CRATES], at + 0x8, 4, (uint32_t)entry->timer);
    }
    for (uint32_t s = 0; s < SIDE_COUNT; s++) put_opponent(&regions[R_OPPONENTS], s * DUMP_OPPONENT_STRIDE, &world->opponents[s]);
    for (uint32_t a = 0; a < SIDE_COUNT; a++) {
        for (uint32_t b = 0; b < SIDE_COUNT; b++) put(&regions[R_HOSTILITY], a * 8 + b, 1, world->diplomacy[a][b]);
    }
    put(&regions[R_MAP_SIZE], 0, 4, (uint32_t)map->width);
    put(&regions[R_MAP_SIZE], 4, 4, (uint32_t)map->height);
    put(&regions[R_RNG], 0, 4, world->rng.seed);
    put(&regions[R_TICKS], 0, 4, world->ticks);
    put(&regions[R_MISSION_TIMER], 0, 4, (uint32_t)world->mission_timer);
    put(&regions[R_WON], 0, 1, world->won);
    put(&regions[R_LOST], 0, 1, world->lost);
    put(&regions[R_MAX_CRATES], 0, 1, world->crate_limit);
    put(&regions[R_REVEAL_COUNTER], 0, 4, world->reveal_counter);
    put(&regions[R_SHAKE_TICKS], 0, 2, (uint32_t)world->screen_shake);
    put(&regions[R_SHAKE_OFFSET], 0, 2, (uint32_t)world->shake_offset);
    for (uint32_t s = 0; s < SIDE_COUNT; s++) put(&regions[R_SIDE_HOUSE], s, 1, world->sides[s].house);
    put_bytes(&regions[R_SPICE_PATTERN], 0, world->spice_pattern, 64);
    for (uint32_t i = 0; i < 16; i++) {
        put(&regions[R_CRATER_X], 4 * i, 4, (uint32_t)(int32_t)world->crater_jitter_x[i]);
        put(&regions[R_CRATER_Y], 4 * i, 4, (uint32_t)(int32_t)world->crater_jitter_y[i]);
    }
    for (uint32_t i = 0; i < (uint32_t)world->flag_count && i < MAX_FLAGS; i++) {
        put(&regions[R_FLAGS], 8 * i, 4, world->flag_x[i]);
        put(&regions[R_FLAGS], 8 * i + 4, 4, world->flag_y[i]);
    }
    fill_mission(world, regions);
    fill_round_two(world, sources, regions);
    if (sources->audio != NULL) put_speech(regions, sources->audio);
    if (sources->interface != NULL) put_interface(regions, sources->interface);
    return true;
}

/* The message store at 0x4fca88: count, write index, oldest index, the
   five expiry ticks and the five 128-byte texts. The dword per line at
   0x4fcaa8 (AddMessage's second argument, never read) is not kept. */
static void put_message_lines(Region *r, const MessageLines *lines)
{
    put(r, 0x00, 4, (uint32_t)lines->count);
    put(r, 0x04, 4, (uint32_t)lines->head);
    put(r, 0x08, 4, (uint32_t)lines->tail);
    for (uint32_t i = 0; i < MESSAGE_LINES; i++) {
        put(r, 0x0c + 4 * i, 4, lines->expiry[i]);
        put_bytes(r, 0x34 + 0x80 * i, (const uint8_t *)lines->text[i], MESSAGE_LINE_SIZE);
    }
}

/* Whether a region goes into this dump: the palette only at depth 8, the
   speech only with the audio module, the interface only in a scenario
   with player input. */
static bool region_written(int region, const DumpSources *sources)
{
    if (region == R_PALETTE) return sources->depth == 8;
    if (region == R_SPEECH || region == R_SPEECH_PLAYING || region == R_SPEECH_STAMPS) return sources->audio != NULL;
    if (region >= R_INTERFACE && region <= R_BLINK) return sources->interface != NULL;
    return true;
}

bool state_dump_write(const World *world, const DumpSources *sources, const char *directory)
{
    Region regions[REGION_COUNT];
    memset(regions, 0, sizeof regions);
    bool ok = fill_regions(world, sources, regions);
    if (ok) put_message_lines(&regions[R_MESSAGE_LINES], sources->message_lines);
    char path[1200];
    snprintf(path, sizeof path, "%s/tick_%06u.d2k", directory, (unsigned)world->ticks);
    FILE *file = ok ? fopen(path, "wb") : NULL;
    if (file != NULL) {
        uint32_t written = 0;
        for (int i = 0; i < REGION_COUNT; i++) written += region_written(i, sources);
        uint32_t header[2] = {world->ticks, written};
        fwrite(DUMP_MAGIC, 1, 8, file);
        fwrite(header, 4, 2, file);
        for (int i = 0; i < REGION_COUNT; i++) {
            if (region_written(i, sources)) write_region(file, &regions[i]);
        }
        ok = fclose(file) == 0;
    } else {
        ok = false;
    }
    for (int i = 0; i < REGION_COUNT; i++) region_close(&regions[i]);
    return ok;
}
