/* Helpers of the tests that drive the in-game interface. */
#ifndef DUNE2000_TESTS_INTERFACE_SUPPORT_H
#define DUNE2000_TESTS_INTERFACE_SUPPORT_H

#include "interface/interface.h"
#include "interface/selection.h"

#include <string.h>

/* One interface pass as the platform delivers it: a press or a release
   the test raises without a position of its own happens at the pointer
   (the window procedure stores the button's own position, 0x49fcf5 /
   0x49fd6b, which is the pointer for a click that does not move). */
static inline void step_interface(Interface *interface, World *world, const InputState *input, const UiResource *ui)
{
    InputState copy = *input;
    if (copy.left_pressed && copy.left_press_x == 0 && copy.left_press_y == 0) {
        copy.left_press_x = copy.mouse_x;
        copy.left_press_y = copy.mouse_y;
    }
    if (copy.left_released && copy.left_release_x == 0 && copy.left_release_y == 0) {
        copy.left_release_x = copy.mouse_x;
        copy.left_release_y = copy.mouse_y;
    }
    interface_update(interface, world, &copy, ui);
}

/* The local side's selected units, in list order; returns the count. */
static inline int selected_units(const World *world, uint16_t *units, int capacity)
{
    const Side *side = &world->sides[world->local_side];
    int count = 0;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(side, i)->next) {
        if (side_object_const(side, i)->as.unit.selected == 0) continue;
        if (count < capacity) units[count] = i;
        count++;
    }
    return count;
}

/* Whether exactly one unit of the local side is selected and it is `unit`. */
static inline bool only_selected(const World *world, uint16_t unit)
{
    uint16_t units[1];
    return selected_units(world, units, 1) == 1 && units[0] == unit;
}

/* The first selected building of the local side, NO_OBJECT without one. */
static inline uint16_t selected_building(const World *world)
{
    const Side *side = &world->sides[world->local_side];
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(side, i)->next) {
        if (side_object_const(side, i)->as.building.selected != 0) return i;
    }
    return NO_OBJECT;
}

/* How many speech requests of the pass are of `kind`. */
static inline int speech_of_kind(const Interface *interface, SpeechKind kind)
{
    int count = 0;
    for (int i = 0; i < interface->speech_count; i++) {
        if (interface->speech[i].kind == kind) count++;
    }
    return count;
}

/* Whether the pass played the sample `key` through PlaySpeech. */
static inline bool sample_played(const Interface *interface, const char *key)
{
    for (int i = 0; i < interface->speech_count; i++) {
        if (interface->speech[i].kind == SPEECH_SAMPLE_KEY && strcmp(interface->speech[i].key, key) == 0) return true;
    }
    return false;
}

#endif
