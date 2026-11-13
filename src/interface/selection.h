/* The player's selection (engine-spec-v2/09-interface-ingame/selection.md).

   The selection lives in the objects themselves: unit +0x19 and building
   +0x35 are 1 while selected. There is no separate list: every query
   walks the side's unit list (+0x8) or building list (+0x10) in list
   order, as the original helpers 0x4a2390 .. 0x4a2a80, 0x455a20 ..
   0x455af0 and 0x487570 / 0x487580 do. "The local side" is
   world->local_side (gSideId_7941d4). */
#ifndef DUNE2000_INTERFACE_SELECTION_H
#define DUNE2000_INTERFACE_SELECTION_H

#include "core/world.h"

#include <stdbool.h>
#include <stdint.h>

/** sub_4a2350: clears unit +0x19 and building +0x35 of every object of one side. */
void selection_clear_side(World *world, int side);

/** 0x4a2390 ClearAllSelections: the selection of every side is cleared. */
void selection_clear_all(World *world);

/** 0x4a23c0 AnyUnitSelected: a unit of the local side is selected. */
bool selection_any_unit(const World *world);

/** 0x4a23f0 AnySelectedUnitOfClass: a selected unit has template class +0x2d == class_id. */
bool selection_any_unit_of_class(const World *world, uint8_t class_id);

/** 0x4a2430 AnyBuildingSelected: a building of the local side is selected. */
bool selection_any_building(const World *world);

/** 0x4a2460 SelectedBuildingWithTurret: the first selected building whose
    template +0x18 is not -1, or NULL. */
GameObject *selection_building_with_turret(World *world);

/** 0x4a24b0 AnySelectedUnitArmed: a selected unit has template +0xc != 0xff. */
bool selection_any_unit_armed(const World *world);

/** 0x4a24f0 AnyOtherSelectedUnitArmed: as 0x4a24b0, `except` not counting. */
bool selection_any_other_unit_armed(const World *world, const GameObject *except);

/** 0x4a2540 AnySelectedUnitNotInfantry: a selected unit has template +0x11 == 0. */
bool selection_any_unit_not_infantry(const World *world);

/** 0x4a2580 AnySelectedInfantry: a selected unit has template +0x11 != 0. */
bool selection_any_infantry(const World *world);

/** 0x4a25c0 AllSelectedUnitsOfClass: a unit is selected and every selected
    unit has template class `class_id`. */
bool selection_all_units_of_class(const World *world, uint8_t class_id);

/** 0x4a2610 AnySelectedUnitWithTemplate35: a selected unit has template +0x35 set. */
bool selection_any_unit_with_template35(const World *world);

/** 0x4a2650 SelectUnit: selects unit (side, slot) unless it is flying or
    carried (flags 0x140), leaving a factory with no steps left (state 8,
    +0x4f 0) or dying (0x11); without `toggle` every side's selection is
    cleared first, with it only that unit's byte flips. */
void selection_select_unit(World *world, int side, uint16_t slot, bool toggle);

/** 0x4a26b0 SelectBuilding: clears every selection, then selects building
    (side, slot) unless it is dying or has flag 0x2 / 0x4 in +0x28. */
void selection_select_building(World *world, int side, uint16_t slot);

/** 0x4a26e0 BoxSelect: the local side's selectable units strictly inside
    the box (map pixels, corners sorted). Nothing changes and false is
    returned when no unit is inside; otherwise every selection is cleared
    and the inside units without flags 0x140 are selected. */
bool selection_box(World *world, int32_t x1, int32_t y1, int32_t x2, int32_t y2);

/** 0x4a2800 CentreOnSelectedUnits: the view origin centring the mean pixel
    position of the side's selected units, clamped to [0, map * 32 - view];
    false (nothing written) when none is selected. */
bool selection_centre_on_units(const World *world, int side, int32_t *x, int32_t *y);

/** 0x4a28d0 CentreOnSelectedBuildings: the same with the buildings'
    footprint centres (x + template +0x87 / 2, y - template +0x86 / 2). */
bool selection_centre_on_buildings(const World *world, int side, int32_t *x, int32_t *y);

/** 0x4a29e0 SelectNextUnit: the selectable unit after the first selected,
    selectable one, else the first selectable unit of the list, alone. */
void selection_select_next_unit(World *world);

/** 0x455a20 DeselectUnits: unit +0x19 = 0 for every unit of the side. */
void selection_deselect_units(World *world, int side);

/** 0x455a40 DeselectBuildings: building +0x35 = 0 for every building of the side. */
void selection_deselect_buildings(World *world, int side);

/** 0x455a60 SelectGroup: false (nothing changed) when no unit of the side
    outside state 8 has group number `group` (+0x28). Otherwise every such
    member without flags 0x140 is selected, every other unit deselected
    when `replace`, and every building of the side deselected. */
bool selection_select_group(World *world, int side, uint8_t group, bool replace);

/** 0x455af0 GroupViewOrigin: the view origin centring the first unit of
    the group, clamped to [0, map * 32 - view - 1]; nothing written when
    the group has no unit. */
void selection_group_view_origin(const World *world, int side, uint8_t group, int32_t *x, int32_t *y);

/** 0x487570 FlashUnit: unit +0x1d = 7. */
void selection_flash_unit(GameObject *unit);

/** 0x487580 FlashBuilding: building +0x38 = 7. */
void selection_flash_building(GameObject *building);

/** 0x432f50 SetUnitGroup: when a unit of the local side is selected, the
    group's old members leave it (+0x28 = 0xff) and the selected units
    join it. */
void selection_set_unit_group(World *world, uint8_t group);

#endif
