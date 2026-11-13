#include "core/side.h"

#include <string.h>

void side_create(Side *side, uint8_t index, uint8_t house)
{
    memset(side, 0, sizeof *side);
    /* Records are chained 0..999 and the allocator pops the tail, so the
       first object of a fresh side gets index 999 (0x454962..0x454981). */
    for (int i = 0; i < SIDE_POOL_SIZE; i++) {
        side->pool[i].index = (uint16_t)i;
        side->pool[i].next = NO_OBJECT;
        side->pool[i].previous = NO_OBJECT;
        side->free_stack[i] = (uint16_t)i;
    }
    side->free_count = SIDE_POOL_SIZE;
    for (int kind = 0; kind < OBJECT_KIND_COUNT; kind++) {
        side->lists[kind].head = NO_OBJECT;
        side->lists[kind].tail = NO_OBJECT;
    }
    side->active = true;
    side->index = index;
    side->house = house;
    side->last_unit_added = NO_OBJECT;
    /* the icon lists hold -1 when empty (sub_455560, called by GameLoop
       before the first BuildableSet, 0x4309f0) */
    memset(side->building_icons, 0xff, sizeof side->building_icons);
    memset(side->unit_icons, 0xff, sizeof side->unit_icons);
    for (int i = 0; i < PRIMARY_KIND_COUNT; i++) {
        side->primary[i] = NO_OBJECT;
    }
}

uint16_t side_allocate(Side *side, ObjectKind kind)
{
    if (side->free_count == 0) {
        return NO_OBJECT;
    }
    uint16_t index = side->free_stack[--side->free_count];
    GameObject *object = &side->pool[index];
    memset(object, 0, sizeof *object);
    object->index = index;
    object->kind = kind;
    object->next = NO_OBJECT;
    ObjectList *list = &side->lists[kind];
    object->previous = list->tail;
    if (list->tail == NO_OBJECT) {
        list->head = index;
    } else {
        side->pool[list->tail].next = index;
    }
    list->tail = index;
    list->count++;
    return index;
}

void side_release(Side *side, uint16_t index)
{
    GameObject *object = &side->pool[index];
    ObjectList *list = &side->lists[object->kind];
    if (object->previous == NO_OBJECT) {
        list->head = object->next;
    } else {
        side->pool[object->previous].next = object->next;
    }
    if (object->next == NO_OBJECT) {
        list->tail = object->previous;
    } else {
        side->pool[object->next].previous = object->previous;
    }
    list->count--;
    memset(object, 0, sizeof *object);
    object->index = index;
    object->kind = OBJECT_FREE;
    object->next = NO_OBJECT;
    object->previous = NO_OBJECT;
    side->free_stack[side->free_count++] = index;
}

uint16_t side_leak_free_slot(Side *side)
{
    if (side->free_count == 0) return NO_OBJECT;
    return side->free_stack[--side->free_count];
}
