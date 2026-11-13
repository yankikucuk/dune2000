#include "interface/selection.h"
#include "core/building.h"
#include "core/unit.h"
#include "render/framebuffer.h"

/* Unit flags that keep a unit out of a selection: airborne (0x40) and
   carried (0x100), tested together as 0x140. */
#define UNSELECTABLE_UNIT_FLAGS (UNIT_AIR | UNIT_CARRIED)
/* Building flags +0x28 of the build-up (0x2) and sale (0x4) animations. */
#define UNSELECTABLE_BUILDING_FLAGS (BUILDING_BUILD_UP_ANIMATION | BUILDING_SELL_ANIMATION)

static Side *local_side(World *world)
{
    return &world->sides[world->local_side];
}

static const Side *local_side_const(const World *world)
{
    return &world->sides[world->local_side];
}

static Unit *unit_at(Side *side, uint16_t index)
{
    return &side_object(side, index)->as.unit;
}

static const UnitTemplate *unit_template(const World *world, const Unit *unit)
{
    return &world->data->templates.units[unit->template_index];
}

/* The pixel of a 16.16 position, rounded toward zero (cdq; and 0xffff; add; sar 0x10). */
static int32_t pixel_of(int32_t value)
{
    return value / 0x10000;
}

/* The selectable test of SelectUnit and BoxSelect (0x4a2668 .. 0x4a2689,
   0x4a272a .. 0x4a2742): not in state 8 with no steps left, not dying.
   The flags 0x140 are tested separately by the callers. */
static bool selectable_state(const Unit *unit)
{
    if (unit->state == UNIT_STATE_MOVE_TO_TILE && unit->steps_left == 0) return false;
    return unit->state != UNIT_STATE_DYING;
}

/* SelectNextUnit's own test (0x4a29ff): state 8 is refused outright. */
static bool cycle_selectable(const Unit *unit)
{
    return unit->state != UNIT_STATE_MOVE_TO_TILE && unit->state != UNIT_STATE_DYING
        && (unit->flags & UNSELECTABLE_UNIT_FLAGS) == 0;
}

void selection_clear_side(World *world, int side)
{
    selection_deselect_units(world, side);
    selection_deselect_buildings(world, side);
}

void selection_clear_all(World *world)
{
    for (int side = 0; side < SIDE_COUNT; side++) selection_clear_side(world, side);
}

/* The shared walk of the "any selected unit with ..." queries. */
typedef bool (*UnitTest)(const World *world, const Unit *unit, const void *context);

static bool any_selected_unit(const World *world, UnitTest test, const void *context)
{
    const Side *side = local_side_const(world);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(side, i)->next) {
        const Unit *unit = &side_object_const(side, i)->as.unit;
        if (unit->selected != 0 && test(world, unit, context)) return true;
    }
    return false;
}

static bool always(const World *world, const Unit *unit, const void *context)
{
    (void)world;
    (void)unit;
    (void)context;
    return true;
}

static bool of_class(const World *world, const Unit *unit, const void *context)
{
    return unit_template(world, unit)->special_kind == *(const uint8_t *)context;
}

static bool armed(const World *world, const Unit *unit, const void *context)
{
    (void)context;
    return unit_template(world, unit)->primary_weapon != 0xff;
}

static bool armed_other(const World *world, const Unit *unit, const void *context)
{
    const GameObject *except = context;
    if (except != NULL && &except->as.unit == unit) return false;
    return armed(world, unit, NULL);
}

static bool not_infantry(const World *world, const Unit *unit, const void *context)
{
    (void)context;
    return unit_template(world, unit)->infantry == 0;
}

static bool infantry(const World *world, const Unit *unit, const void *context)
{
    (void)context;
    return unit_template(world, unit)->infantry != 0;
}

static bool template35(const World *world, const Unit *unit, const void *context)
{
    (void)context;
    return unit_template(world, unit)->crusher != 0;
}

bool selection_any_unit(const World *world)
{
    return any_selected_unit(world, always, NULL);
}

bool selection_any_unit_of_class(const World *world, uint8_t class_id)
{
    return any_selected_unit(world, of_class, &class_id);
}

bool selection_any_building(const World *world)
{
    const Side *side = local_side_const(world);
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(side, i)->next) {
        if (side_object_const(side, i)->as.building.selected != 0) return true;
    }
    return false;
}

GameObject *selection_building_with_turret(World *world)
{
    Side *side = local_side(world);
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        GameObject *object = side_object(side, i);
        if (object->as.building.selected == 0) continue;
        if (world->data->templates.buildings[object->as.building.template_index].turret_element != -1) return object;
    }
    return NULL;
}

bool selection_any_unit_armed(const World *world)
{
    return any_selected_unit(world, armed, NULL);
}

bool selection_any_other_unit_armed(const World *world, const GameObject *except)
{
    return any_selected_unit(world, armed_other, except);
}

bool selection_any_unit_not_infantry(const World *world)
{
    return any_selected_unit(world, not_infantry, NULL);
}

bool selection_any_infantry(const World *world)
{
    return any_selected_unit(world, infantry, NULL);
}

bool selection_all_units_of_class(const World *world, uint8_t class_id)
{
    const Side *side = local_side_const(world);
    bool found = false;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(side, i)->next) {
        const Unit *unit = &side_object_const(side, i)->as.unit;
        if (unit->selected == 0) continue;
        if (unit_template(world, unit)->special_kind != class_id) return false;
        found = true;
    }
    return found;
}

bool selection_any_unit_with_template35(const World *world)
{
    return any_selected_unit(world, template35, NULL);
}

void selection_select_unit(World *world, int side, uint16_t slot, bool toggle)
{
    /* GetUnit_4a12a0: the slot must hold a unit */
    if (side < 0 || side >= SIDE_COUNT || slot >= SIDE_POOL_SIZE) return;
    GameObject *object = side_object(&world->sides[side], slot);
    if (object->kind != OBJECT_UNIT) return;
    Unit *unit = &object->as.unit;
    if (unit->flags & UNSELECTABLE_UNIT_FLAGS) return;
    if (!selectable_state(unit)) return;
    if (!toggle) {
        selection_clear_all(world);
        unit->selected = 1;
        return;
    }
    unit->selected = unit->selected == 0;    /* 0x4a2699 */
}

void selection_select_building(World *world, int side, uint16_t slot)
{
    selection_clear_all(world);
    /* GetBuilding_4a1330: the slot must hold a building */
    if (side < 0 || side >= SIDE_COUNT || slot >= SIDE_POOL_SIZE) return;
    GameObject *object = side_object(&world->sides[side], slot);
    if (object->kind != OBJECT_BUILDING) return;
    Building *building = &object->as.building;
    if (building->state == BUILDING_STATE_DYING) return;
    if ((building->flags & 0xff) & UNSELECTABLE_BUILDING_FLAGS) return;    /* byte test */
    building->selected = 1;
}

/* The box test of BoxSelect: strictly inside on both axes. */
static bool inside_box(const Unit *unit, int32_t left, int32_t top, int32_t right, int32_t bottom)
{
    int32_t x = pixel_of(unit->x), y = pixel_of(unit->y);
    return x > left && x < right && y > top && y < bottom;
}

bool selection_box(World *world, int32_t x1, int32_t y1, int32_t x2, int32_t y2)
{
    int32_t left = x1 <= x2 ? x1 : x2, right = x1 <= x2 ? x2 : x1;
    int32_t top = y1 <= y2 ? y1 : y2, bottom = y1 <= y2 ? y2 : y1;
    Side *side = local_side(world);
    bool inside = false;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT && !inside; i = side_object(side, i)->next) {
        const Unit *unit = unit_at(side, i);
        if (!selectable_state(unit)) continue;
        inside = inside_box(unit, left, top, right, bottom);
    }
    if (!inside) return false;
    selection_clear_all(world);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        Unit *unit = unit_at(side, i);
        if (!selectable_state(unit)) continue;
        if (inside_box(unit, left, top, right, bottom) && (unit->flags & UNSELECTABLE_UNIT_FLAGS) == 0) unit->selected = 1;
    }
    return true;
}

/* The tail of both centring helpers (0x4a2862 .. 0x4a28c4): the mean
   (unsigned division) minus half the view, at least 0, at most the map
   size minus the view size (no - 1). */
static void centred_on_mean(const World *world, uint32_t sum_x, uint32_t sum_y, uint32_t count, int32_t *x, int32_t *y)
{
    int32_t view_x = (int32_t)(sum_x / count) - VIEW_WIDTH / 2;
    int32_t view_y = (int32_t)(sum_y / count) - VIEW_HEIGHT / 2;
    if (view_x <= 0) view_x = 0;
    if (view_y <= 0) view_y = 0;
    int32_t max_x = (int32_t)world->map.width * 32 - VIEW_WIDTH;
    int32_t max_y = (int32_t)world->map.height * 32 - VIEW_HEIGHT;
    *x = view_x < max_x ? view_x : max_x;
    *y = view_y < max_y ? view_y : max_y;
}

bool selection_centre_on_units(const World *world, int side, int32_t *x, int32_t *y)
{
    const Side *owner = &world->sides[side];
    uint32_t sum_x = 0, sum_y = 0, count = 0;
    for (uint16_t i = side_first(owner, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(owner, i)->next) {
        const Unit *unit = &side_object_const(owner, i)->as.unit;
        if (unit->selected == 0) continue;
        sum_x += (uint32_t)pixel_of(unit->x);
        sum_y += (uint32_t)pixel_of(unit->y);
        count++;
    }
    if (count == 0) return false;
    centred_on_mean(world, sum_x, sum_y, count, x, y);
    return true;
}

bool selection_centre_on_buildings(const World *world, int side, int32_t *x, int32_t *y)
{
    const Side *owner = &world->sides[side];
    uint32_t sum_x = 0, sum_y = 0, count = 0;
    for (uint16_t i = side_first(owner, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(owner, i)->next) {
        const Building *building = &side_object_const(owner, i)->as.building;
        if (building->selected == 0) continue;
        const BuildingTemplate *template = &world->data->templates.buildings[building->template_index];
        sum_x += (uint32_t)(pixel_of(building->x) + (template->width_px >> 1));     /* template +0x87 */
        sum_y += (uint32_t)(pixel_of(building->y) - (template->height_px >> 1));    /* template +0x86 */
        count++;
    }
    if (count == 0) return false;
    centred_on_mean(world, sum_x, sum_y, count, x, y);
    return true;
}

void selection_select_next_unit(World *world)
{
    Side *side = local_side(world);
    uint16_t current = side_first(side, OBJECT_UNIT);
    if (current == NO_OBJECT) return;
    for (; current != NO_OBJECT; current = side_object(side, current)->next) {
        const Unit *unit = unit_at(side, current);
        if (unit->selected != 0 && cycle_selectable(unit)) break;
    }
    selection_clear_all(world);
    if (current != NO_OBJECT) {
        for (uint16_t i = side_object(side, current)->next; i != NO_OBJECT; i = side_object(side, i)->next) {
            if (!cycle_selectable(unit_at(side, i))) continue;
            unit_at(side, i)->selected = 1;
            return;
        }
    }
    /* 0x4a2a48: wrap to the first selectable unit */
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        if (!cycle_selectable(unit_at(side, i))) continue;
        unit_at(side, i)->selected = 1;
        return;
    }
}

void selection_deselect_units(World *world, int side)
{
    Side *owner = &world->sides[side];
    for (uint16_t i = side_first(owner, OBJECT_UNIT); i != NO_OBJECT; i = side_object(owner, i)->next) {
        side_object(owner, i)->as.unit.selected = 0;
    }
}

void selection_deselect_buildings(World *world, int side)
{
    Side *owner = &world->sides[side];
    for (uint16_t i = side_first(owner, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(owner, i)->next) {
        side_object(owner, i)->as.building.selected = 0;
    }
}

/* A group member SelectGroup counts: group +0x28 and not in state 8. */
static bool group_member(const Unit *unit, uint8_t group)
{
    return unit->group == group && unit->state != UNIT_STATE_MOVE_TO_TILE;
}

bool selection_select_group(World *world, int side, uint8_t group, bool replace)
{
    Side *owner = &world->sides[side];
    bool any = false;
    for (uint16_t i = side_first(owner, OBJECT_UNIT); i != NO_OBJECT && !any; i = side_object(owner, i)->next) {
        any = group_member(unit_at(owner, i), group);
    }
    if (!any) return false;
    for (uint16_t i = side_first(owner, OBJECT_UNIT); i != NO_OBJECT; i = side_object(owner, i)->next) {
        Unit *unit = unit_at(owner, i);
        if (group_member(unit, group)) {
            if ((unit->flags & UNSELECTABLE_UNIT_FLAGS) == 0) unit->selected = 1;
        } else if (replace) {
            unit->selected = 0;
        }
    }
    selection_deselect_buildings(world, side);
    return true;
}

void selection_group_view_origin(const World *world, int side, uint8_t group, int32_t *x, int32_t *y)
{
    const Side *owner = &world->sides[side];
    for (uint16_t i = side_first(owner, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(owner, i)->next) {
        const Unit *unit = &side_object_const(owner, i)->as.unit;
        if (unit->group != group) continue;
        int32_t view_x = pixel_of(unit->x) - VIEW_WIDTH / 2;
        int32_t view_y = pixel_of(unit->y) - VIEW_HEIGHT / 2;
        if (view_x <= 0) view_x = 0;
        if (view_y <= 0) view_y = 0;
        int32_t max_x = (int32_t)world->map.width * 32 - VIEW_WIDTH - 1;
        int32_t max_y = (int32_t)world->map.height * 32 - VIEW_HEIGHT - 1;
        *x = view_x < max_x ? view_x : max_x;
        *y = view_y < max_y ? view_y : max_y;
        return;    /* the walk ends at the first member */
    }
}

void selection_flash_unit(GameObject *unit)
{
    unit->as.unit.flash_countdown = 7;
}

void selection_flash_building(GameObject *building)
{
    building->as.building.flash_countdown = 7;
}

void selection_set_unit_group(World *world, uint8_t group)
{
    Side *side = local_side(world);
    bool selected = false;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT && !selected; i = side_object(side, i)->next) {
        selected = unit_at(side, i)->selected != 0;
    }
    if (!selected) return;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        Unit *unit = unit_at(side, i);
        if (unit->group == group) unit->group = 0xff;
        if (unit->selected != 0) unit->group = group;
    }
}
