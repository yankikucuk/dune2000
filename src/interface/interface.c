#include "interface/interface.h"
#include "core/building.h"
#include "core/combat.h"
#include "core/credits.h"
#include "core/orders.h"
#include "core/production.h"
#include "core/shroud.h"
#include "core/unit.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DRAG_THRESHOLD 3
#define OCCUPANCY_MASK 0x13f8u
#define SELECTION_CLASS_COUNT 6

static const int SELECTION_WIDTH[SELECTION_CLASS_COUNT] = {16, 24, 32, 64, 96, 32};
static const int SELECTION_HEIGHT[SELECTION_CLASS_COUNT] = {19, 24, 32, 64, 96, 32};

void interface_init(Interface *interface, const World *world, int local_side)
{
    memset(interface, 0, sizeof *interface);
    interface->local_side = local_side;
    interface->sidebar_page = PAGE_BUILD;
    interface->selection.building = NO_OBJECT;
    interface->place_type = -1;
    interface->radar_fade_next = 1;    /* 0x429bc2 */
    interface->radar_fade_step = -1;
    /* 0x43080f .. 0x430848: every button shown, then the two tabs, the
       upgrade page's MAIN and the starport page's two buttons hidden */
    for (int b = 0; b < UI_BUTTON_COUNT; b++) interface->button_state[b] = 1;
    interface->button_state[UI_BUTTON_PAGE_STARPORT] = 0;
    interface->button_state[UI_BUTTON_PAGE_BUILD] = 0;
    interface->button_state[UI_BUTTON_PAGE_UPGRADE] = 0;
    interface->button_state[UI_BUTTON_STARPORT_CANCEL] = 0;
    interface->button_state[UI_BUTTON_STARPORT_ORDER] = 0;
    for (int i = 0; i < VIEW_BOOKMARKS; i++) {
        interface->bookmark_x[i] = 0;
        interface->bookmark_y[i] = 0;
    }
    /* the message ring is emptied at game start (0x40cde0); the move
       markers all start free (0x4302e0, called at 0x430984) */
    interface->puff_type = world != NULL && world->data != NULL ? templates_find_explosion(&world->data->templates, "EX_PUFF") : -1;
    int frames = interface_move_marker_frames(interface, world);
    for (int i = 0; i < MOVE_MARKER_COUNT; i++) interface->move_markers[i].frame = frames;
}

/* ---- move markers and message lines ---- */

int interface_move_marker_frames(const Interface *interface, const World *world)
{
    if (interface->puff_type < 0 || interface->puff_type >= MAX_EXPLOSION_TEMPLATES || world == NULL || world->data == NULL) return 0;
    return world->data->templates.explosion_frames[interface->puff_type];
}

void interface_add_move_marker(Interface *interface, const World *world, int map_x, int map_y)
{
    int frames = interface_move_marker_frames(interface, world);
    int chosen = -1;
    for (int i = 0; i < MOVE_MARKER_COUNT && chosen < 0; i++) {
        if (interface->move_markers[i].frame >= frames) chosen = i;
    }
    if (chosen < 0) {
        /* 0x43e7a9: the record furthest into its animation; its delay is not
           cleared (the original clears the slot past the last record) */
        int furthest = 0;
        chosen = 0;
        for (int i = 0; i < MOVE_MARKER_COUNT; i++) {
            if (interface->move_markers[i].frame > furthest) {
                furthest = interface->move_markers[i].frame;
                chosen = i;
            }
        }
        interface->move_markers[chosen].x = map_x;
        interface->move_markers[chosen].y = map_y;
        interface->move_markers[chosen].frame = 0;
        return;
    }
    interface->move_markers[chosen] = (MoveMarker){map_x, map_y, 0, 0};
}

void interface_advance_move_markers(Interface *interface, const World *world)
{
    int frames = interface_move_marker_frames(interface, world);
    for (int i = 0; i < MOVE_MARKER_COUNT; i++) {
        MoveMarker *marker = &interface->move_markers[i];
        if (marker->frame >= frames) continue;
        if (++marker->delay > 2) {
            marker->delay = 0;
            marker->frame++;
        }
    }
}

void interface_add_message_line(Interface *interface, const char *text, uint32_t tick)
{
    MessageLines *lines = &interface->message_lines;
    snprintf(lines->text[lines->head], MESSAGE_LINE_SIZE, "%s", text);
    lines->expiry[lines->head] = tick + MESSAGE_LINE_TICKS;
    lines->head = (lines->head + 1) % MESSAGE_LINES;
    if (lines->count == MESSAGE_LINES) lines->tail = lines->head;    /* the oldest line is overwritten */
    else lines->count++;
}

void interface_expire_message_line(Interface *interface, uint32_t tick)
{
    MessageLines *lines = &interface->message_lines;
    if (lines->count == 0 || lines->expiry[lines->tail] >= tick) return;
    lines->count--;
    lines->tail = (lines->tail + 1) % MESSAGE_LINES;
}

/* ---- lists and hit tests ---- */

int interface_buildable_buildings(const World *world, int side, int *types, int capacity)
{
    const Side *owner = &world->sides[side];
    int count = 0;
    for (int type = 0; type < TYPE_COUNT && count < capacity; type++) {
        if (owner->buildable_building[type] >= 0) types[count++] = type;
    }
    return count;
}

int interface_buildable_units(const World *world, int side, int *templates, int capacity)
{
    const Side *owner = &world->sides[side];
    int count = 0;
    for (int type = 0; type < TYPE_COUNT && count < capacity; type++) {
        if (owner->buildable_unit[type] >= 0) templates[count++] = owner->buildable_unit[type];
    }
    return count;
}

bool interface_button_visible(const Interface *interface, int button)
{
    return button >= 0 && button < UI_BUTTON_COUNT && interface->button_state[button] != 0;
}

/* The four scroll buttons of the build page together (0x42c49d .. 0x42c4b2). */
static void show_scroll_buttons(Interface *interface, bool shown)
{
    interface->button_state[UI_BUTTON_SCROLL_BUILDINGS_UP] = shown;
    interface->button_state[UI_BUTTON_SCROLL_BUILDINGS_DOWN] = shown;
    interface->button_state[UI_BUTTON_SCROLL_UNITS_UP] = shown;
    interface->button_state[UI_BUTTON_SCROLL_UNITS_DOWN] = shown;
}

bool interface_button_hit(const Interface *interface, const UiResource *ui, int button, int x, int y)
{
    /* ButtonHit (0x42af20): a button in its up state (1) is hit when the
       point lies inside the size of its state-0 picture (+0x38) and the
       byte of its state-1 picture (+0x3c) at (y - top) x that picture's
       width + (x - left) is not 0. A byte past the picture's pixels, which
       the original would read from whatever follows, counts as 0; the
       shipped state-0 and state-1 pictures have the same size, so no
       shipped button reaches one. */
    if (button < 0 || button >= UI_BUTTON_COUNT || interface->button_state[button] != 1) return false;
    const UiButtonImages *images = &ui->buttons[button];
    if (x < images->x || x >= images->x + images->hidden.width) return false;
    if (y < images->y || y >= images->y + images->hidden.height) return false;
    const ResourceImage *picture = &images->up;
    if (picture->pixels == NULL) return false;
    size_t offset = (size_t)(y - images->y) * (size_t)picture->width + (size_t)(x - images->x);
    size_t size = (size_t)picture->width * (size_t)picture->height * (picture->depth == 16 ? 2u : 1u);
    return offset < size && picture->pixels[offset] != 0;
}

/* ButtonHit with `set` (0x42af20, 0x42af9a): a hit also shows the button
   held down (state 2) until a mouse button comes up. */
static bool press_hit(Interface *interface, const UiResource *ui, int button, int x, int y)
{
    if (!interface_button_hit(interface, ui, button, x, y)) return false;
    interface->button_state[button] = 2;
    return true;
}

bool interface_in_icon_area(int x, int y)
{
    return x > BUILDING_COLUMN_X && x < UNIT_COLUMN_X + ICON_WIDTH
        && y > ICON_COLUMN_Y && y < ICON_COLUMN_Y + ICON_COLUMN_SIZE * ICON_PITCH;
}

/* The icon row under y on the build page: (y - 184) / 47. */
static int icon_row(int y)
{
    return (y - ICON_COLUMN_Y) / ICON_PITCH;
}

static bool unit_covers(const World *world, const Unit *unit, int map_x, int map_y)
{
    const UnitTemplate *template = &world->data->templates.units[unit->template_index];
    int class = template->selection_class < SELECTION_CLASS_COUNT ? template->selection_class : 0;
    int half_w = SELECTION_WIDTH[class] / 2, half_h = SELECTION_HEIGHT[class] / 2;
    int cx = unit->x >> 16, cy = (unit->y >> 16) - (unit->altitude >> 16);
    return map_x >= cx - half_w && map_x < cx + half_w && map_y >= cy - half_h && map_y < cy + half_h;
}

ObjectKind interface_object_at(const World *world, const MapView *view, int screen_x, int screen_y, int *side,
                               uint16_t *index)
{
    int map_x = screen_x + view->scroll_x;
    int map_y = screen_y - VIEW_TOP + view->scroll_y;
    for (int s = 0; s < SIDE_COUNT; s++) {
        const Side *owner = &world->sides[s];
        for (uint16_t i = side_first(owner, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(owner, i)->next) {
            const Unit *unit = &side_object_const(owner, i)->as.unit;
            if (unit->state == UNIT_STATE_DYING || (unit->flags & (UNIT_CONSUMED | UNIT_CARRIED))) continue;
            if (s != world->local_side && unit_is_hidden(unit)) continue;
            if (unit_covers(world, unit, map_x, map_y)) {
                *side = s;
                *index = i;
                return OBJECT_UNIT;
            }
        }
    }
    int tile_x = map_x / TILE_PIXELS, tile_y = map_y / TILE_PIXELS;
    if (map_contains(&world->map, tile_x, tile_y)) {
        GameObject *building = building_on_cell((World *)world, tile_x, tile_y, side);
        if (building != NULL) {
            *index = building->index;
            return OBJECT_BUILDING;
        }
    }
    return OBJECT_FREE;
}

#define PLACEMENT_BLOCKING_MASK 0x13f8u

uint16_t interface_placement_cells(const World *world, int side, int template_index, int tile_x, int tile_y, bool *valid)
{
    /* 0x40fda0 (buildings) / 0x4100b0 (concrete, its "any cell" mode):
       first the whole mask must lie inside the map and near an own building
       or own concrete (0x410410: within two tiles, row 0 never counts);
       then each cell is free of units, buildings, crates and blooms
       (0x13f8), buildable and not in row 0 - and for concrete not yet
       slabbed. A building needs every cell, concrete any one of them: the
       cells under units are simply left out when the slab is laid. */
    const BuildingTemplate *template = &world->data->templates.buildings[template_index];
    bool concrete = template->kind == BUILDING_KIND_CONCRETE;
    uint32_t mask = building_placement_mask(template);
    bool outside = false, near = false;
    for (int row = 0; row < 4; row++) {
        for (int column = 0; column < 4; column++) {
            if (!((mask >> (row * 4 + column)) & 1u)) continue;
            int cx = tile_x + column, cy = tile_y + row;
            if (!map_contains(&world->map, cx, cy)) {
                outside = true;
                continue;
            }
            for (int ny = cy - 2; ny <= cy + 2; ny++) {
                for (int nx = cx - 2; nx <= cx + 2; nx++) {
                    if (ny < 1 || !map_contains(&world->map, nx, ny)) continue;
                    const MapCell *cell = map_cell((Map *)&world->map, nx, ny);
                    if ((cell->flags & CELL_BUILDING) && (int)(cell->flags & CELL_OCCUPANT_SIDE_MASK) == side) near = true;
                    if ((cell->flags & CELL_CONCRETE) && (int)((cell->flags >> CELL_CONCRETE_SIDE_SHIFT) & 7) == side) near = true;
                }
            }
        }
    }
    near = near && !outside;
    uint16_t ok = 0;
    bool all = true;
    for (int row = 0; row < 4; row++) {
        for (int column = 0; column < 4; column++) {
            int bit = row * 4 + column;
            if (!((mask >> bit) & 1u)) continue;
            int cx = tile_x + column, cy = tile_y + row;
            bool cell_ok = false;
            if (near && cy >= 1 && map_contains(&world->map, cx, cy)) {
                uint32_t flags = map_cell((Map *)&world->map, cx, cy)->flags;
                cell_ok = !(flags & PLACEMENT_BLOCKING_MASK) && (flags & CELL_BUILD_ON) && !(concrete && (flags & CELL_CONCRETE));
            }
            if (cell_ok) ok |= (uint16_t)(1u << bit);
            else all = false;
        }
    }
    *valid = concrete ? ok != 0 : all;
    return ok;
}

bool interface_placement_valid(const World *world, int side, int template_index, int tile_x, int tile_y)
{
    bool valid;
    interface_placement_cells(world, side, template_index, tile_x, tile_y, &valid);
    return valid;
}

/* ---- order helpers ---- */

static void queue_selection_order(Interface *interface, World *world, int type, int tile_x, int tile_y,
                                  int target_side, uint16_t target_index)
{
    if (interface->selection.unit_count == 0) return;
    interface->response_count = 1;
    interface->response_confirm = true;
    Order order;
    memset(&order, 0, sizeof order);
    order.type = (uint8_t)type;
    order.side = (uint8_t)interface->local_side;
    order.tile_x = (uint16_t)tile_x;
    order.tile_y = (uint16_t)tile_y;
    order.target_side = (uint8_t)target_side;
    order.target_index = target_index;
    order.count = (uint16_t)interface->selection.unit_count;
    for (int i = 0; i < interface->selection.unit_count; i++) order.list[i] = (int16_t)interface->selection.units[i];
    orders_queue(world, &order);
}

static void queue_building_order(Interface *interface, World *world, int type, uint16_t building, int target_side,
                                 uint16_t target_index)
{
    Order order;
    memset(&order, 0, sizeof order);
    order.type = (uint8_t)type;
    order.side = (uint8_t)interface->local_side;
    order.target_side = (uint8_t)target_side;
    order.target_index = target_index;
    order.count = 1;
    order.list[0] = (int16_t)building;
    if (type == ORDER_SELL || type == ORDER_TOGGLE_REPAIR || type == ORDER_SET_PRIMARY) {
        order.target_index = building;
    }
    orders_queue(world, &order);
}

static void queue_parameter_order(Interface *interface, World *world, int type, int parameter, int x, int y)
{
    Order order;
    memset(&order, 0, sizeof order);
    order.type = (uint8_t)type;
    order.side = (uint8_t)interface->local_side;
    order.count = 1;
    order.list[0] = (int16_t)parameter;
    order.building_x = (uint8_t)x;
    order.building_y = (uint8_t)y;
    orders_queue(world, &order);
}

/* ---- selection ---- */

/* 0x4a2390: the selected bytes of every side's units and buildings are
   cleared; another side's objects can be selected for viewing. */
static void clear_selection(Interface *interface, World *world)
{
    for (int s = 0; s < SIDE_COUNT; s++) {
        Side *side = &world->sides[s];
        for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
            side_object(side, i)->as.unit.selected = 0;
        }
        for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
            side_object(side, i)->as.building.selected = 0;
        }
    }
    interface->selection.unit_count = 0;
    interface->selection.building = NO_OBJECT;
}

static void select_unit(Interface *interface, World *world, uint16_t index, bool toggle);

/* 0x4a2650: a click selects one unit of any side (not flying or carried,
   not leaving a factory with no steps left, not dying): alone, or with
   `toggle` (Shift) its selection flips. Own units also join the order
   list. */
static void select_any_unit(Interface *interface, World *world, int side, uint16_t index, bool toggle)
{
    Unit *unit = &side_object(&world->sides[side], index)->as.unit;
    if (unit->flags & (UNIT_AIR | UNIT_CARRIED)) return;
    if (unit->state == UNIT_STATE_DYING || (unit->state == UNIT_STATE_MOVE_TO_TILE && unit->steps_left == 0)) return;
    if (!toggle) clear_selection(interface, world);
    if (side == interface->local_side) {
        select_unit(interface, world, index, toggle);
        return;
    }
    unit->selected = toggle ? !unit->selected : 1;
}

/* 0x4a26b0: everything is deselected, then the building of any side is
   selected unless it is dying or building up / being sold (+0x28 & 6). */
static void select_any_building(Interface *interface, World *world, int side, uint16_t index)
{
    clear_selection(interface, world);
    Building *building = &side_object(&world->sides[side], index)->as.building;
    if (building->state == BUILDING_STATE_DYING || (building->flags & (BUILDING_BUILD_UP_ANIMATION | BUILDING_SELL_ANIMATION))) return;
    building->selected = 1;
    if (side == interface->local_side) interface->selection.building = index;
}

static void select_unit(Interface *interface, World *world, uint16_t index, bool toggle)
{
    Side *side = &world->sides[interface->local_side];
    GameObject *object = side_object(side, index);
    for (int i = 0; i < interface->selection.unit_count; i++) {
        if (interface->selection.units[i] != index) continue;
        if (toggle) {
            interface->selection.units[i] = interface->selection.units[--interface->selection.unit_count];
            object->as.unit.selected = 0;
        }
        return;
    }
    if (interface->selection.unit_count >= SELECTION_MAX) return;
    interface->selection.units[interface->selection.unit_count++] = index;
    object->as.unit.selected = 1;
}

/* Drop dead or consumed units from the selection every frame. */
static void prune_selection(Interface *interface, World *world)
{
    Side *side = &world->sides[interface->local_side];
    int kept = 0;
    for (int i = 0; i < interface->selection.unit_count; i++) {
        GameObject *object = side_object(side, interface->selection.units[i]);
        if (object->kind == OBJECT_UNIT && object->as.unit.state != UNIT_STATE_DYING && !(object->as.unit.flags & UNIT_CONSUMED)) {
            interface->selection.units[kept++] = interface->selection.units[i];
        }
    }
    interface->selection.unit_count = kept;
    if (interface->selection.building != NO_OBJECT) {
        GameObject *object = side_object(side, interface->selection.building);
        if (object->kind != OBJECT_BUILDING || object->as.building.state == BUILDING_STATE_DYING) {
            interface->selection.building = NO_OBJECT;
        }
    }
}

/* Rounds a 16.16 position towards zero, as the original's cdq / and / sar does. */
static int pixel_of(int32_t value)
{
    return (value + (value < 0 ? 0xffff : 0)) >> 16;
}

/* 0x4a2738 / 0x4a27a0: units in state 17, or in state 8 with +0x4f clear,
   are left out of a box. */
static bool boxable(const Unit *unit)
{
    if (unit->state == UNIT_STATE_DYING) return false;
    return unit->state != UNIT_STATE_MOVE_TO_TILE || unit->steps_left != 0;
}

static bool unit_in_box(const Unit *unit, int x0, int y0, int x1, int y1)
{
    int x = pixel_of(unit->x), y = pixel_of(unit->y);
    return x > x0 && x < x1 && y > y0 && y < y1;
}

/* 0x4a26e0 (box in map pixels, the E key and the drag box): when one own
   unit lies strictly inside the box (an aircraft or carried unit counts
   here), everything is deselected and every such unit that is neither
   flying nor carried is selected; true then. An empty box changes nothing. */
static bool box_select(Interface *interface, World *world, int x0, int y0, int x1, int y1)
{
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    Side *side = &world->sides[interface->local_side];
    bool found = false;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT && !found; i = side_object(side, i)->next) {
        const Unit *unit = &side_object(side, i)->as.unit;
        found = boxable(unit) && unit_in_box(unit, x0, y0, x1, y1);
    }
    if (!found) return false;
    clear_selection(interface, world);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Unit *unit = &side_object(side, i)->as.unit;
        if (!boxable(unit) || !unit_in_box(unit, x0, y0, x1, y1) || (unit->flags & (UNIT_AIR | UNIT_CARRIED))) continue;
        select_unit(interface, world, i, false);
    }
    return true;
}

/* ---- the sidebar ---- */

/* A house voice raised by the interface itself (0x458840), played with the world's announcements. */
static void announce(Interface *interface, GameMessage message)
{
    if (interface->new_message_count < 16) interface->new_messages[interface->new_message_count++] = message;
}

static void ui_sample(Interface *interface, const char *key)
{
    if (interface->ui_sample_count < 8) interface->ui_samples[interface->ui_sample_count++] = key;
}

/* A scroll button pressed with the left button (0x42c39f .. 0x42c469):
   down moves one icon while the column's last icon is not shown yet, up
   one icon while not at the top; S_ICONSCROLL when it moved, S_ENDSCROLL
   otherwise. `count` is the column's icon count (+0x260b4 / +0x261ac). */
static void scroll_by_icon(Interface *interface, int *scroll, bool down, int count)
{
    if (down ? *scroll + ICON_COLUMN_SIZE < count : *scroll > 0) {
        *scroll += down ? 1 : -1;
        ui_sample(interface, "S_ICONSCROLL");
    } else {
        ui_sample(interface, "S_ENDSCROLL");
    }
}

/* A scroll button pressed with the right button on the build page
   (0x42e323 .. 0x42e477): a whole column of four. Down needs an icon below
   the shown ones; it moves four when four more follow, else to the last
   icon (n - 1), which leaves that icon alone at the top - an original
   defect (n - 4 would show the last four), kept as original. Up moves four
   while at least four are above, else back to the top. */
static void scroll_by_column(Interface *interface, int *scroll, bool down, int count)
{
    if (down) {
        if (*scroll + ICON_COLUMN_SIZE >= count) {
            ui_sample(interface, "S_ENDSCROLL");
            return;
        }
        *scroll = count - ICON_COLUMN_SIZE - *scroll >= ICON_COLUMN_SIZE ? *scroll + ICON_COLUMN_SIZE : count - 1;
    } else {
        if (*scroll <= 0) {
            ui_sample(interface, "S_ENDSCROLL");
            return;
        }
        *scroll = *scroll >= ICON_COLUMN_SIZE ? *scroll - ICON_COLUMN_SIZE : 0;
    }
    ui_sample(interface, "S_ICONSCROLL");
}

/* 0x4a25c0: every selected unit is of the special kind. */
static bool selection_all_of_kind(const Interface *interface, const World *world, int kind)
{
    const Side *side = &world->sides[interface->local_side];
    if (interface->selection.unit_count == 0) return false;
    for (int i = 0; i < interface->selection.unit_count; i++) {
        const Unit *unit = &side_object_const(side, interface->selection.units[i])->as.unit;
        if (world->data->templates.units[unit->template_index].special_kind != kind) return false;
    }
    return true;
}

/* 0x4a24b0: one of the selected units carries a primary weapon. */
static bool selection_has_armed_unit(const Interface *interface, const World *world)
{
    const Side *side = &world->sides[interface->local_side];
    for (int i = 0; i < interface->selection.unit_count; i++) {
        const Unit *unit = &side_object_const(side, interface->selection.units[i])->as.unit;
        if (world->data->templates.units[unit->template_index].primary_weapon != 0xff) return true;
    }
    return false;
}

/* 0x4a24f0: a selected unit other than `target` carries a primary weapon. */
static bool selection_can_attack(const Interface *interface, const World *world, uint16_t target)
{
    const Side *side = &world->sides[interface->local_side];
    for (int i = 0; i < interface->selection.unit_count; i++) {
        if (interface->selection.units[i] == target) continue;
        const Unit *unit = &side_object_const(side, interface->selection.units[i])->as.unit;
        if (world->data->templates.units[unit->template_index].primary_weapon != 0xff) return true;
    }
    return false;
}

/* 0x4a2610: a selected unit may crush infantry (template +0x35). */
static bool selection_has_crusher(const Interface *interface, const World *world)
{
    const Side *side = &world->sides[interface->local_side];
    for (int i = 0; i < interface->selection.unit_count; i++) {
        const Unit *unit = &side_object_const(side, interface->selection.units[i])->as.unit;
        if (world->data->templates.units[unit->template_index].crusher) return true;
    }
    return false;
}

/* Whether the local side is at peace with `side` (its own side included). */
static bool is_friendly(const Interface *interface, const World *world, int side)
{
    return side == interface->local_side || world->diplomacy[interface->local_side][side] == 0;
}

/* Alt + click on another side's soldier standing on drivable ground with a
   crusher selected runs it over instead of shooting (0x42d418, 0x42b52d). */
static bool crush_wanted(const Interface *interface, const World *world, const InputState *input, int side, uint16_t index,
                         int tile_x, int tile_y)
{
    if (!input->alt || side == interface->local_side) return false;
    const Unit *target = &side_object_const(&world->sides[side], index)->as.unit;
    if (!world->data->templates.units[target->template_index].infantry || !selection_has_crusher(interface, world)) return false;
    return map_contains(&world->map, tile_x, tile_y) && (world->map.cells[tile_y * world->map.width + tile_x].flags & CELL_DRIVE_ON);
}

/* The icons in a build page column: the building icons (+0x260b4) or the
   unit icons (+0x261ac). */
static int column_count(const Interface *interface, const World *world, bool units)
{
    int list[TYPE_COUNT];
    if (units) return interface_buildable_units(world, interface->local_side, list, TYPE_COUNT);
    return interface_buildable_buildings(world, interface->local_side, list, TYPE_COUNT);
}

/* 0x42b250: the side has picked units on the starport page. */
static bool starport_units_picked(const World *world, int side)
{
    for (int i = 0; i < MAX_UNIT_TEMPLATES; i++) {
        if (world->sides[side].starport_ordered[i] > 0) return true;
    }
    return false;
}

/* The UPGRADE tab. From the build page (0x42c493) the page's scroll buttons
   and the tab go and MAIN comes; from the starport page, where the tab
   stays shown (0x42c62e), the starport buttons go, the STARPORT tab comes
   back, and picked units are given back (order 44) with S_CANCELLED. */
static void open_upgrade_page(Interface *interface, World *world)
{
    bool from_starport = interface->sidebar_page == PAGE_STARPORT;
    interface->sidebar_page = PAGE_UPGRADE;
    interface->button_state[UI_BUTTON_PAGE_BUILD] = 0;
    interface->button_state[UI_BUTTON_PAGE_UPGRADE] = 1;
    if (!from_starport) {
        show_scroll_buttons(interface, false);
        return;
    }
    interface->button_state[UI_BUTTON_STARPORT_CANCEL] = 0;
    interface->button_state[UI_BUTTON_STARPORT_ORDER] = 0;
    interface->button_state[UI_BUTTON_PAGE_STARPORT] = 1;
    if (starport_units_picked(world, interface->local_side)) {
        queue_parameter_order(interface, world, ORDER_STARPORT_CANCEL, 0, 0, 0);
        announce(interface, MESSAGE_CANCELLED);
    }
}

/* The STARPORT tab, with no test of the starport itself: from the build
   page (0x42c4df) the scroll buttons and the tab go and the starport
   buttons come; from the upgrade page, where the tab stays shown
   (0x42c713), the UPGRADE tab comes back and MAIN goes as well. */
static void open_starport_page(Interface *interface)
{
    bool from_upgrade = interface->sidebar_page == PAGE_UPGRADE;
    interface->sidebar_page = PAGE_STARPORT;
    interface->button_state[UI_BUTTON_PAGE_STARPORT] = 0;
    interface->button_state[UI_BUTTON_STARPORT_CANCEL] = 1;
    interface->button_state[UI_BUTTON_STARPORT_ORDER] = 1;
    if (from_upgrade) {
        interface->button_state[UI_BUTTON_PAGE_BUILD] = 1;
        interface->button_state[UI_BUTTON_PAGE_UPGRADE] = 0;
    } else {
        show_scroll_buttons(interface, false);
    }
}

/* ORDER and CANCEL both leave the starport page for the build page with
   its scroll buttons, the two starport buttons hidden (0x42c537,
   0x42c5c5). */
static void leave_starport_page(Interface *interface)
{
    interface->sidebar_page = PAGE_BUILD;
    show_scroll_buttons(interface, true);
    interface->button_state[UI_BUTTON_STARPORT_CANCEL] = 0;
    interface->button_state[UI_BUTTON_STARPORT_ORDER] = 0;
}

/* ORDER (0x42c528 .. 0x42c5b1): back to the build page - the STARPORT tab
   is not shown here, the frame's tab update shows it again (0x43138c) -
   and only when units are picked order 43 (0x441c40) with the house's
   S_PORTORDER. */
static void press_starport_order(Interface *interface, World *world)
{
    leave_starport_page(interface);
    if (!starport_units_picked(world, interface->local_side)) return;
    queue_parameter_order(interface, world, ORDER_STARPORT_PURCHASE, 0, 0, 0);
    announce(interface, MESSAGE_PORT_ORDER);
}

/* CANCEL (0x42c5b6 .. 0x42c619): back to the build page with the STARPORT
   tab, and only when units are picked order 44 (0x441ca0) with the
   house's S_CANCELLED. */
static void press_starport_cancel(Interface *interface, World *world)
{
    leave_starport_page(interface);
    interface->button_state[UI_BUTTON_PAGE_STARPORT] = 1;
    if (!starport_units_picked(world, interface->local_side)) return;
    queue_parameter_order(interface, world, ORDER_STARPORT_CANCEL, 0, 0, 0);
    announce(interface, MESSAGE_CANCELLED);
}

/* MAIN on the upgrade page (0x42c6d2): back to the build page with its
   scroll buttons and the UPGRADE tab, whatever can be upgraded. */
static void press_upgrade_main(Interface *interface)
{
    interface->sidebar_page = PAGE_BUILD;
    show_scroll_buttons(interface, true);
    interface->button_state[UI_BUTTON_PAGE_BUILD] = 1;
    interface->button_state[UI_BUTTON_PAGE_UPGRADE] = 0;
}

/* GUARD (0x42c2a1) and the G key (0x42d9af): with an armed unit selected
   (0x4a24b0) the selection guards (0x441320) and the house says
   "Guarding". */
static void guard_selection(Interface *interface, World *world)
{
    if (!selection_has_armed_unit(interface, world)) return;
    queue_selection_order(interface, world, ORDER_GUARD, 0, 0, 0, NO_OBJECT);
    announce(interface, MESSAGE_GUARDING);    /* 0x42c2ea */
}

/* RETREAT (0x42c2f1) and the R key (0x42da0f): with units selected
   (0x4a23c0) and a retreat point (0x457310) the selection retreats
   (0x441450) and the house says "Retreat". */
static void retreat_selection(Interface *interface, World *world)
{
    int x, y;
    if (interface->selection.unit_count == 0 || !building_retreat_point(world, &world->sides[interface->local_side], &x, &y)) return;
    queue_selection_order(interface, world, ORDER_RETREAT, x, y, 0, NO_OBJECT);
    announce(interface, MESSAGE_RETREAT);    /* 0x42c356 */
}

/* The buttons of every page, when the left button goes down (0x42c1fb ..
   0x42c37d), first hit only. Each hit shows the button held down. Repair
   and Sell switch their cursor mode on, or off when it is on, with the
   BUTTON sound; MapToggle flips the score panel outside the campaign only
   (in the campaign it is not even tested, so it neither changes nor
   looks pressed; the debug byte 0x4e6cc8 that would allow it is never
   cleared); Options does nothing yet, the menu opens on the release
   (0x42c753). */
static void press_common_buttons(Interface *interface, World *world, const UiResource *ui, int x, int y)
{
    if (press_hit(interface, ui, UI_BUTTON_REPAIR, x, y)) {
        interface->cursor_mode = interface->cursor_mode == CURSOR_MODE_REPAIR ? CURSOR_MODE_NORMAL : CURSOR_MODE_REPAIR;
        ui_sample(interface, "BUTTON");    /* 0x42c24f */
    } else if (press_hit(interface, ui, UI_BUTTON_SELL, x, y)) {
        interface->cursor_mode = interface->cursor_mode == CURSOR_MODE_SELL ? CURSOR_MODE_NORMAL : CURSOR_MODE_SELL;
        ui_sample(interface, "BUTTON");
    } else if (world->game_type != GAME_CAMPAIGN && press_hit(interface, ui, UI_BUTTON_MAP, x, y)) {
        interface->map_toggle = !interface->map_toggle;    /* 0x42c28a, silently */
    } else if (press_hit(interface, ui, UI_BUTTON_GUARD, x, y)) {
        guard_selection(interface, world);
    } else if (press_hit(interface, ui, UI_BUTTON_RETREAT, x, y)) {
        retreat_selection(interface, world);
    } else {
        press_hit(interface, ui, UI_BUTTON_OPTIONS, x, y);    /* 0x42c36e */
    }
}

/* The buttons of the page shown (0x42c384 .. 0x42c740), first hit only:
   on the build page the four scroll buttons (one icon) and the two tabs,
   on the starport page ORDER, CANCEL and the UPGRADE tab, on the upgrade
   page MAIN and the STARPORT tab. */
static void press_page_buttons(Interface *interface, World *world, const UiResource *ui, int x, int y)
{
    switch (interface->sidebar_page) {
    case PAGE_BUILD: {
        int buildings = column_count(interface, world, false), units = column_count(interface, world, true);
        if (press_hit(interface, ui, UI_BUTTON_SCROLL_BUILDINGS_DOWN, x, y)) scroll_by_icon(interface, &interface->building_scroll, true, buildings);
        else if (press_hit(interface, ui, UI_BUTTON_SCROLL_BUILDINGS_UP, x, y)) scroll_by_icon(interface, &interface->building_scroll, false, buildings);
        else if (press_hit(interface, ui, UI_BUTTON_SCROLL_UNITS_DOWN, x, y)) scroll_by_icon(interface, &interface->unit_scroll, true, units);
        else if (press_hit(interface, ui, UI_BUTTON_SCROLL_UNITS_UP, x, y)) scroll_by_icon(interface, &interface->unit_scroll, false, units);
        else if (press_hit(interface, ui, UI_BUTTON_PAGE_BUILD, x, y)) open_upgrade_page(interface, world);
        else if (press_hit(interface, ui, UI_BUTTON_PAGE_STARPORT, x, y)) open_starport_page(interface);
        break;
    }
    case PAGE_STARPORT:
        if (press_hit(interface, ui, UI_BUTTON_STARPORT_ORDER, x, y)) press_starport_order(interface, world);
        else if (press_hit(interface, ui, UI_BUTTON_STARPORT_CANCEL, x, y)) press_starport_cancel(interface, world);
        else if (press_hit(interface, ui, UI_BUTTON_PAGE_BUILD, x, y)) open_upgrade_page(interface, world);
        break;
    case PAGE_UPGRADE:
        if (press_hit(interface, ui, UI_BUTTON_PAGE_UPGRADE, x, y)) press_upgrade_main(interface);
        else if (press_hit(interface, ui, UI_BUTTON_PAGE_STARPORT, x, y)) open_starport_page(interface);
        break;
    default: break;
    }
}

/* The building icon under a release on the build page (0x42c9b6 ..
   0x42ca4d): while a finished building waits (+0x2651c set, progress
   0x5a00) a release on any building icon switches to placing it, unless
   its order 38 is on its way (+0x2652d); otherwise the icon's type is
   picked (order 36, 0x4418d0). */
static void release_on_building_column(Interface *interface, World *world, int y)
{
    const ProductionRecord *record = &world->sides[interface->local_side].building_build;
    if (record->type >= 0 && record->progress >= PROGRESS_COMPLETE) {
        if (!record->placement_pending) {
            interface->cursor_mode = CURSOR_MODE_PLACE;
            interface->place_type = record->type;
        }
        return;
    }
    int list[TYPE_COUNT];
    int count = interface_buildable_buildings(world, interface->local_side, list, TYPE_COUNT);
    int slot = interface->building_scroll + icon_row(y);
    if (slot < count) queue_parameter_order(interface, world, ORDER_BUILD_PICK, list[slot], 0, 0);
}

static bool is_palace_kind(int kind)
{
    return kind == KIND_ORNITHOPTER || kind == KIND_DEATH_HAND || kind == KIND_SABOTEUR || kind == KIND_FREMEN;
}

/* The unit icon under a release on the build page (0x42ca52 .. 0x42cb66):
   an ordinary unit is picked (order 39, 0x441a50). A palace item is never
   picked here (it charges by itself); when one of its queue records is
   finished (progress exactly 0x5a00) and not launched (+0x11), the air
   strike and the Death Hand switch to their target cursor (modes 4 and 5),
   and the saboteur and the Fremen marks every such record launched and
   sends order 48 (0x441dd0) at once. */
static void release_on_unit_column(Interface *interface, World *world, int y)
{
    int list[TYPE_COUNT];
    int count = interface_buildable_units(world, interface->local_side, list, TYPE_COUNT);
    int slot = interface->unit_scroll + icon_row(y);
    if (slot >= count) return;
    int template_index = list[slot];
    int kind = world->data->templates.units[template_index].special_kind;
    if (!is_palace_kind(kind)) {
        queue_parameter_order(interface, world, ORDER_UNIT_PICK, template_index, 0, 0);
        return;
    }
    bool ready = false;
    for (int i = 0; i < UNIT_QUEUE_SLOTS; i++) {
        ProductionRecord *record = &world->sides[interface->local_side].unit_queue[i];
        if (record->type != template_index || record->progress != PROGRESS_COMPLETE || record->launched) continue;
        ready = true;
        if (kind == KIND_SABOTEUR || kind == KIND_FREMEN) record->launched = 1;
    }
    if (!ready) return;
    if (kind == KIND_ORNITHOPTER) interface->cursor_mode = CURSOR_MODE_ORNITHOPTER;
    else if (kind == KIND_DEATH_HAND) interface->cursor_mode = CURSOR_MODE_DEATH_HAND;
    else queue_parameter_order(interface, world, ORDER_SPECIAL_WEAPON, kind, 0, 0);
}

int interface_upgrade_slot_at(int x, int y)
{
    if (!interface_in_icon_area(x, y)) return -1;
    return icon_row(y) * 2 + (x > BUILDING_COLUMN_X + ICON_WIDTH ? 1 : 0);
}

/* A left release in the icon area (0x42c8ea): the upgrade page picks an
   upgrade over a slot whose type can be upgraded (0x42b0b0, order 45);
   the starport page, unless an order is on its way (+0x262a5), picks the
   slot's offer (order 41, 0x441ba0); the build page goes by column, the
   gap between the columns counting as the unit column (0x42c9bd). An
   empty starport slot holds -1, which the original sends with order 41
   and its handler then uses as an index far outside the side's arrays;
   the port sends nothing there (docs/KNOWN-DIFFERENCES.md). */
static void release_on_icons(Interface *interface, World *world, int x, int y)
{
    const Side *side = &world->sides[interface->local_side];
    int slot = interface_upgrade_slot_at(x, y);
    switch (interface->sidebar_page) {
    case PAGE_UPGRADE: {
        int type = side->starport_upgrades[slot];
        if (type != 0xff && production_can_upgrade(world, side, type)) {
            queue_parameter_order(interface, world, ORDER_UPGRADE_PICK, type, 0, 0);
        }
        break;
    }
    case PAGE_STARPORT:
        if (!side->starport_order_pending && side->starport_offers[slot] != 0xff) {
            queue_parameter_order(interface, world, ORDER_STARPORT_PICK, side->starport_offers[slot], 0, 0);
        }
        break;
    default:
        if (x < BUILDING_COLUMN_X + ICON_WIDTH) release_on_building_column(interface, world, y);
        else release_on_unit_column(interface, world, y);
        break;
    }
}

/* A right click on the upgrade page (0x42e11d): over a slot order 46 goes
   for whatever the slot holds (an empty one gives 0xff, which matches
   nothing), anywhere else every side's selection is cleared (0x4a2390). */
static void right_press_upgrade_page(Interface *interface, World *world, int x, int y)
{
    int slot = interface_upgrade_slot_at(x, y);
    if (slot < 0) {
        clear_selection(interface, world);
        return;
    }
    queue_parameter_order(interface, world, ORDER_UPGRADE_CANCEL, world->sides[interface->local_side].starport_upgrades[slot], 0, 0);
}

/* A right click on the starport page (0x42c0aa .. 0x42c16e): over a slot,
   unless an order is on its way (+0x262a5), the slot's offer is given
   back (order 42, 0x441bf0; an empty slot, -1 in the original, sends
   nothing, as for the left release); anywhere else every side's selection
   is cleared. */
static void right_press_starport_page(Interface *interface, World *world, int x, int y)
{
    const Side *side = &world->sides[interface->local_side];
    int slot = interface_upgrade_slot_at(x, y);
    if (slot < 0) {
        clear_selection(interface, world);
        return;
    }
    if (side->starport_order_pending || side->starport_offers[slot] == 0xff) return;
    queue_parameter_order(interface, world, ORDER_STARPORT_UNPICK, side->starport_offers[slot], 0, 0);
}

/* A right click on the build page (0x42e1e1 .. 0x42e4ed), first match
   only: strictly inside a column's icons (501 < x < 561 or 563 < x < 623,
   184 < y < 372; the gap matches neither) the icon's record is held or
   cancelled (order 37, 0x441920; order 40, 0x441aa0, never for a palace
   item); a scroll button pages the column by four (0x42af20 with set, so
   it shows held down until a button comes up); in the view or strictly
   inside the radar frame every side's selection is cleared; elsewhere
   nothing happens. */
static void right_press_build_page(Interface *interface, World *world, const UiResource *ui, int x, int y)
{
    int list[TYPE_COUNT];
    bool rows = y > ICON_COLUMN_Y && y < ICON_COLUMN_Y + ICON_COLUMN_SIZE * ICON_PITCH;
    if (rows && x > BUILDING_COLUMN_X && x < BUILDING_COLUMN_X + ICON_WIDTH) {
        int count = interface_buildable_buildings(world, interface->local_side, list, TYPE_COUNT);
        int slot = interface->building_scroll + icon_row(y);
        if (slot < count) queue_parameter_order(interface, world, ORDER_BUILD_CANCEL, list[slot], 0, 0);
        return;
    }
    if (rows && x > UNIT_COLUMN_X && x < UNIT_COLUMN_X + ICON_WIDTH) {
        int count = interface_buildable_units(world, interface->local_side, list, TYPE_COUNT);
        int slot = interface->unit_scroll + icon_row(y);
        if (slot < count && !is_palace_kind(world->data->templates.units[list[slot]].special_kind)) {
            queue_parameter_order(interface, world, ORDER_UNIT_CANCEL, list[slot], 0, 0);
        }
        return;
    }
    int buildings = column_count(interface, world, false), units = column_count(interface, world, true);
    if (press_hit(interface, ui, UI_BUTTON_SCROLL_BUILDINGS_DOWN, x, y)) scroll_by_column(interface, &interface->building_scroll, true, buildings);
    else if (press_hit(interface, ui, UI_BUTTON_SCROLL_BUILDINGS_UP, x, y)) scroll_by_column(interface, &interface->building_scroll, false, buildings);
    else if (press_hit(interface, ui, UI_BUTTON_SCROLL_UNITS_DOWN, x, y)) scroll_by_column(interface, &interface->unit_scroll, true, units);
    else if (press_hit(interface, ui, UI_BUTTON_SCROLL_UNITS_UP, x, y)) scroll_by_column(interface, &interface->unit_scroll, false, units);
    else if ((x < VIEW_WIDTH && y > VIEW_TOP) || (x > RADAR_X && x < RADAR_X + RADAR_SIZE && y > RADAR_Y && y < RADAR_Y + RADAR_SIZE)) {
        clear_selection(interface, world);
    }
}

/* The right button going down (0x42c07d): whatever the page, the cursor
   mode and a drag end first (0x42c08d), then the page's own handling. */
static void press_right(Interface *interface, World *world, const UiResource *ui, int x, int y)
{
    interface->cursor_mode = CURSOR_MODE_NORMAL;
    interface->dragging = false;
    switch (interface->sidebar_page) {
    case PAGE_STARPORT: right_press_starport_page(interface, world, x, y); break;
    case PAGE_UPGRADE: right_press_upgrade_page(interface, world, x, y); break;
    default: right_press_build_page(interface, world, ui, x, y); break;
    }
}

/* ---- map clicks ---- */

/* The map view as every mouse test of HandleGameLoopEvents takes it
   (0x42b33e, 0x42c1b4, 0x42cc5e, 0x42d120): x < 480 and y > 20, the top
   bar's last row excluded. */
static bool in_view(int x, int y)
{
    return x >= 0 && x < VIEW_WIDTH && y > VIEW_TOP && y < SCREEN_HEIGHT;
}

/* The map picture of the radar, strictly inside the radar frame less the
   centring margins ((128 - map size) / 2): the area of the radar cursor
   (0x42bb5c), the held-button view moves (0x42bf3f) and the radar orders
   (0x42cb78). */
static bool in_radar_picture(const World *world, int x, int y)
{
    int offset_x = (RADAR_SIZE - world->map.width) / 2, offset_y = (RADAR_SIZE - world->map.height) / 2;
    return x > RADAR_X + offset_x && x < RADAR_X + RADAR_SIZE - offset_x
        && y > RADAR_Y + offset_y && y < RADAR_Y + RADAR_SIZE - offset_y;
}

/* The map cell of a point of the radar picture: one pixel per cell. */
static void radar_cell(const World *world, int x, int y, int *tile_x, int *tile_y)
{
    int offset_x = RADAR_X + (RADAR_SIZE - world->map.width) / 2;
    int offset_y = RADAR_Y + (RADAR_SIZE - world->map.height) / 2;
    *tile_x = x - offset_x;
    *tile_y = y - offset_y;
}

static bool radar_online(const World *world, int side)
{
    const Side *owner = &world->sides[side];
    bool outpost = false;
    for (uint16_t i = side_first(owner, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(owner, i)->next) {
        if (world->data->templates.buildings[side_object_const(owner, i)->as.building.template_index].kind == BUILDING_KIND_OUTPOST) outpost = true;
    }
    return outpost && owner->power_ratio >= 100;
}

/* A click on open ground with units selected (0x42d894 .. 0x42d8fb): Ctrl
   with an armed unit selected attacks the cell, Ctrl without one does
   nothing, otherwise the units move. Either order shows a move marker at
   the clicked map pixel (0x43e780) and the units answer (0x4874a0). */
static void order_ground(Interface *interface, World *world, const InputState *input, int tile_x, int tile_y)
{
    if (input->ctrl && !selection_has_armed_unit(interface, world)) return;
    queue_selection_order(interface, world, input->ctrl ? ORDER_ATTACK_TILE : ORDER_MOVE, tile_x, tile_y, 0, NO_OBJECT);
    interface_add_move_marker(interface, world, input->mouse_x + interface->view.scroll_x,
                              input->mouse_y - VIEW_TOP + interface->view.scroll_y);
}

/* 0x4a2460: the first selected own building that has a turret, the one
   that can be ordered to attack; NO_OBJECT without one. */
static uint16_t selected_turret(const Interface *interface, const World *world)
{
    const Side *side = &world->sides[interface->local_side];
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(side, i)->next) {
        const Building *building = &side_object_const(side, i)->as.building;
        if (building->selected && world->data->templates.buildings[building->template_index].turret_element != -1) return i;
    }
    return NO_OBJECT;
}

/* The units answer a click with their selection voice (0x4874a0(0)). */
static void answer_selection(Interface *interface)
{
    interface->response_count = 1;
    interface->response_confirm = false;
}

/* 0x441d80: the special action of one unit (deploy, detonate, thump, cloak). */
static void queue_special_action(Interface *interface, World *world, uint16_t unit, int tile_x, int tile_y)
{
    Order order;
    memset(&order, 0, sizeof order);
    order.type = ORDER_SPECIAL_ACTION;
    order.side = (uint8_t)interface->local_side;
    order.tile_x = (uint16_t)tile_x;
    order.tile_y = (uint16_t)tile_y;
    order.target_index = NO_OBJECT;
    order.count = 1;
    order.list[0] = (int16_t)unit;
    orders_queue(world, &order);
}

/* A click on an own unit without Ctrl (0x42d24d .. 0x42d3ce): Shift flips
   its selection; an unselected unit is selected alone; a selected one
   uses its special action where it can - an MCV where the yard fits (else
   the CANTDEPLOY voice and nothing more), a Devastator not already
   detonating (state 31), a Thumper on sand, a saboteur with a full
   stealth meter (0xa0) - and is otherwise selected alone. Every outcome
   but the MCV's answers with the selection voice. */
static void click_own_unit(Interface *interface, World *world, const InputState *input, uint16_t index, int tile_x, int tile_y)
{
    int side = interface->local_side;
    const Unit *unit = &side_object(&world->sides[side], index)->as.unit;
    if (input->shift || !unit->selected) {
        select_any_unit(interface, world, side, index, input->shift);
        answer_selection(interface);
        return;
    }
    switch (world->data->templates.units[unit->template_index].special_kind) {
    case KIND_MCV:
        if (building_mcv_area_free(world, tile_x, tile_y)) queue_special_action(interface, world, index, tile_x, tile_y);
        else announce(interface, MESSAGE_CANT_DEPLOY);
        return;
    case KIND_DEVASTATOR:
        if (unit->state == UNIT_STATE_SELF_DESTRUCT) return;
        queue_special_action(interface, world, index, tile_x, tile_y);
        break;
    case KIND_THUMPER:
        if (map_cell(&world->map, tile_x, tile_y)->flags & CELL_SAND) queue_special_action(interface, world, index, tile_x, tile_y);
        else select_any_unit(interface, world, side, index, false);
        break;
    case KIND_SABOTEUR:
        if (unit->cargo >= SABOTEUR_STEALTH_FULL) queue_special_action(interface, world, index, tile_x, tile_y);
        else select_any_unit(interface, world, side, index, false);
        break;
    default:
        select_any_unit(interface, world, side, index, false);
        break;
    }
    answer_selection(interface);
}

/* A click on another side's unit, or on any unit with Ctrl (0x42d3d3 ..
   0x42d51b): an ally's unit is selected for viewing; otherwise selected
   units flash it and attack it (Alt with a crusher over drivable ground
   runs it over); else a selected own building that reaches the cell
   (0x47f420) attacks it; failing that the unit is selected for viewing. */
static void click_other_unit(Interface *interface, World *world, const InputState *input, int side, uint16_t index,
                             int tile_x, int tile_y)
{
    if (is_friendly(interface, world, side) && !input->ctrl) {
        select_any_unit(interface, world, side, index, false);
        return;
    }
    if (interface->selection.unit_count > 0) {
        side_object(&world->sides[side], index)->as.unit.flash_countdown = 7;    /* 0x487570 */
        if (crush_wanted(interface, world, input, side, index, tile_x, tile_y)) {
            queue_selection_order(interface, world, ORDER_MOVE, tile_x, tile_y, side, index);
        } else {
            queue_selection_order(interface, world, ORDER_ATTACK_UNIT, tile_x, tile_y, side, index);
        }
        return;
    }
    uint16_t own = selected_turret(interface, world);
    if (own != NO_OBJECT
        && building_can_attack_tile(world, side_object(&world->sides[interface->local_side], own), tile_x, tile_y, false)) {
        side_object(&world->sides[side], index)->as.unit.flash_countdown = 7;
        queue_building_order(interface, world, ORDER_BUILDING_ATTACK_UNIT, own, side, index);
        return;
    }
    select_any_unit(interface, world, side, index, false);
}

/* 0x47f670: the cell of the target building nearest to (x, y) among its
   solid cells, by squared distance; like the original a cell at distance
   0 is replaced by the next one examined. */
static void nearest_building_cell(const World *world, const Building *target, int x, int y, int *out_x, int *out_y)
{
    const BuildingTemplate *template = &world->data->templates.buildings[target->template_index];
    int origin_x = (pixel_of(target->x) + 16) / TILE_PIXELS;
    int origin_y = (pixel_of(target->y) - template->height_px + 16) / TILE_PIXELS;
    unsigned best = 0;
    *out_x = origin_x;
    *out_y = origin_y;
    for (int row = 0; row < 4; row++) {
        for (int column = 0; column < 4; column++) {
            if (!((template->solid_mask >> (row * 4 + column)) & 1u)) continue;
            int dx = origin_x + column - x, dy = origin_y + row - y;
            unsigned distance = (unsigned)(dx * dx + dy * dy);
            if (distance < best || best == 0) {
                best = distance;
                *out_x = origin_x + column;
                *out_y = origin_y + row;
            }
        }
    }
}


/* 0x47f810 / 0x47f770: whether the selected own building reaches the
   target building at the target's cell nearest to the attacker's cell
   ((x + 16) / 32, (y - height + 16) / 32). */
static bool building_reaches_building(const Interface *interface, World *world, uint16_t attacker, const Building *target)
{
    GameObject *object = side_object(&world->sides[interface->local_side], attacker);
    const Building *own = &object->as.building;
    int height = world->data->templates.buildings[own->template_index].height_px;
    int from_x = (pixel_of(own->x) + 16) / TILE_PIXELS, from_y = (pixel_of(own->y) - height + 16) / TILE_PIXELS;
    int tile_x, tile_y;
    nearest_building_cell(world, target, from_x, from_y, &tile_x, &tile_y);
    return building_can_attack_tile(world, object, tile_x, tile_y, false);
}

/* 0x42b1d0: a building can become primary when the side owns more than
   one of its type and its kind is a yard, a factory, a barracks or WOR, a
   starport or a palace (the table at 0x42b23c). */
static bool primary_allowed(const World *world, int side, const BuildingTemplate *template)
{
    if (world->sides[side].buildings_of_type[template->type_id] <= 1) return false;
    switch (template->kind) {
    case BUILDING_KIND_CONSTRUCTION_YARD: case BUILDING_KIND_LIGHT_FACTORY: case BUILDING_KIND_HEAVY_FACTORY:
    case BUILDING_KIND_HIGH_TECH: case BUILDING_KIND_BARRACKS: case BUILDING_KIND_WOR: case BUILDING_KIND_STARPORT:
    case BUILDING_KIND_PALACE_A: case BUILDING_KIND_PALACE_B: case BUILDING_KIND_PALACE_C:
        return true;
    default:
        return false;
    }
}

/* 0x4a2540: one of the selected own units is a vehicle. */
static bool selection_has_vehicle(const Interface *interface, const World *world)
{
    const Side *side = &world->sides[interface->local_side];
    for (int i = 0; i < interface->selection.unit_count; i++) {
        const Unit *unit = &side_object_const(side, interface->selection.units[i])->as.unit;
        if (!world->data->templates.units[unit->template_index].infantry) return true;
    }
    return false;
}

/* A click on an own building without Ctrl (0x42d549 .. 0x42d6a8): only
   harvesters selected and a refinery, or a vehicle selected and a repair
   pad, give that order (the building flashes, the units answer);
   otherwise a real building (template 0x200) is selected, and clicking
   it again while selected makes it primary with the PRIMARY voice when
   0x42b1d0 allows and it is not primary yet. */
static void click_own_building(Interface *interface, World *world, uint16_t index, int tile_x, int tile_y)
{
    int side = interface->local_side;
    Building *building = &side_object(&world->sides[side], index)->as.building;
    const BuildingTemplate *template = &world->data->templates.buildings[building->template_index];
    if (selection_all_of_kind(interface, world, KIND_HARVESTER) && template->kind == BUILDING_KIND_REFINERY) {
        queue_selection_order(interface, world, ORDER_HARVESTER_TO_REFINERY, tile_x, tile_y, side, index);
        building->flash_countdown = 7;    /* 0x487580 */
        return;
    }
    if (interface->selection.unit_count > 0 && template->kind == BUILDING_KIND_REPAIR_PAD && selection_has_vehicle(interface, world)) {
        queue_selection_order(interface, world, ORDER_REPAIR_UNIT, tile_x, tile_y, side, index);
        building->flash_countdown = 7;
        return;
    }
    if (!(template->initial_flags & BUILDING_REAL)) return;
    if (!building->selected) {
        select_any_building(interface, world, side, index);
        return;
    }
    if (!primary_allowed(world, side, template) || (building->flags & BUILDING_PRIMARY)) return;
    queue_building_order(interface, world, ORDER_SET_PRIMARY, index, side, index);
    announce(interface, MESSAGE_PRIMARY);
}

/* A click on another side's building, or on an own one with Ctrl
   (0x42d6ad .. 0x42d858): an ally's real building is selected for
   viewing; otherwise a selected own building that reaches it attacks it,
   else selected units attack it (Ctrl on an own building needs an armed
   unit; only saboteurs need a building they may enter, only engineers
   one they may capture), the target flashing; with nothing selected, or
   an own building out of reach, a real building is selected for viewing. */
static void click_other_building(Interface *interface, World *world, const InputState *input, int side, uint16_t index,
                                 int tile_x, int tile_y)
{
    Building *building = &side_object(&world->sides[side], index)->as.building;
    bool real = (world->data->templates.buildings[building->template_index].initial_flags & BUILDING_REAL) != 0;
    if (is_friendly(interface, world, side) && !input->ctrl) {
        if (real) select_any_building(interface, world, side, index);
        return;
    }
    uint16_t own = selected_turret(interface, world);
    if (own != NO_OBJECT) {
        if (building_reaches_building(interface, world, own, building)) {
            building->flash_countdown = 7;
            queue_building_order(interface, world, ORDER_BUILDING_ATTACK_BUILDING, own, side, index);
        } else if (real) {
            select_any_building(interface, world, side, index);
        }
        return;
    }
    if (interface->selection.unit_count == 0) {
        if (real) select_any_building(interface, world, side, index);
        return;
    }
    if (side == interface->local_side && !selection_has_armed_unit(interface, world)) return;
    if (selection_all_of_kind(interface, world, KIND_SABOTEUR) && !(building->flags & BUILDING_REAL)) return;
    if (selection_all_of_kind(interface, world, KIND_ENGINEER) && !(building->flags & BUILDING_CAPTURABLE)) return;
    building->flash_countdown = 7;    /* 0x487580 */
    queue_selection_order(interface, world, ORDER_ATTACK_BUILDING, tile_x, tile_y, side, index);
}

/* A click in the view in the normal cursor mode (0x42d120 .. 0x42d8fb). */
static void click_map_normal(Interface *interface, World *world, const InputState *input, int tile_x, int tile_y)
{
    if (shroud_is_hidden(map_cell(&world->map, tile_x, tile_y))) {
        /* 0x42d1ad: a click on a still hidden cell only moves the selected
           units there (0x42d8cd), Ctrl or not */
        if (interface->selection.unit_count > 0) {
            queue_selection_order(interface, world, ORDER_MOVE, tile_x, tile_y, 0, NO_OBJECT);
            interface_add_move_marker(interface, world, input->mouse_x + interface->view.scroll_x,
                                      input->mouse_y - VIEW_TOP + interface->view.scroll_y);
        }
        return;
    }
    int side;
    uint16_t index;
    ObjectKind kind = interface_object_at(world, &interface->view, input->mouse_x, input->mouse_y, &side, &index);
    /* 0x42d239: Ctrl turns a click on an own unit or building into an
       attack on it, as if it belonged to an enemy */
    bool own = side == interface->local_side && !input->ctrl;
    if (kind == OBJECT_UNIT) {
        if (own) click_own_unit(interface, world, input, index, tile_x, tile_y);
        else click_other_unit(interface, world, input, side, index, tile_x, tile_y);
        return;
    }
    if (kind == OBJECT_BUILDING) {
        if (own) click_own_building(interface, world, index, tile_x, tile_y);
        else click_other_building(interface, world, input, side, index, tile_x, tile_y);
        return;
    }
    /* open ground: an order for selected units; with none nothing happens
       and a selected building stays selected (0x42d8c2 .. 0x42d903) */
    if (interface->selection.unit_count > 0) order_ground(interface, world, input, tile_x, tile_y);
}

static void click_map(Interface *interface, World *world, const InputState *input)
{
    int map_x = input->mouse_x + interface->view.scroll_x;
    int map_y = input->mouse_y - VIEW_TOP + interface->view.scroll_y;
    int tile_x = map_x / TILE_PIXELS, tile_y = map_y / TILE_PIXELS;
    if (!map_contains(&world->map, tile_x, tile_y)) return;
    Side *mine = &world->sides[interface->local_side];
    int side;
    uint16_t index;
    switch (interface->cursor_mode) {
    case CURSOR_MODE_PLACE: {
        int template_index = building_house_version(world, mine, interface->place_type);
        if (template_index >= 0 && interface_placement_valid(world, interface->local_side, template_index, tile_x, tile_y)) {
            mine->building_build.placement_pending = 1;
            queue_parameter_order(interface, world, ORDER_PLACE_BUILDING, interface->place_type, tile_x, tile_y);
            interface->cursor_mode = CURSOR_MODE_NORMAL;
        } else {
            world_announce(world, interface->local_side, MESSAGE_CANT_BUILD);
        }
        break;
    }
    case CURSOR_MODE_REPAIR: {
        /* 0x42cd0e: a building on the cell first - an own damaged real
           building toggles its repair (order 34); otherwise an own damaged
           vehicle under the pointer, while the side owns a repair pad,
           answers, flashes and drives to the pad (order 33). The mode stays. */
        int building_side;
        GameObject *building_object = building_on_cell(world, tile_x, tile_y, &building_side);
        if (building_object != NULL) {
            const Building *building = &building_object->as.building;
            const BuildingTemplate *template = &world->data->templates.buildings[building->template_index];
            if (building_side == interface->local_side && (template->initial_flags & BUILDING_REAL)
                && building->hit_points < template->hit_points) {
                queue_building_order(interface, world, ORDER_TOGGLE_REPAIR, building_object->index, building_side,
                                     building_object->index);
            }
            break;
        }
        ObjectKind kind = interface_object_at(world, &interface->view, input->mouse_x, input->mouse_y, &side, &index);
        if (kind != OBJECT_UNIT || side != interface->local_side) break;
        bool pad = false;
        for (uint16_t i = side_first(mine, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(mine, i)->next) {
            if (world->data->templates.buildings[side_object(mine, i)->as.building.template_index].kind == BUILDING_KIND_REPAIR_PAD) pad = true;
        }
        Unit *unit = &side_object(mine, index)->as.unit;
        const UnitTemplate *template = &world->data->templates.units[unit->template_index];
        if (!pad || unit->hit_points >= template->hit_points || template->infantry) break;
        unit->flash_countdown = 7;    /* 0x487570 */
        interface->response_count = 1;
        interface->response_confirm = true;
        interface->response_unit = index;
        Selection saved = interface->selection;
        interface->selection.unit_count = 1;
        interface->selection.units[0] = index;
        queue_selection_order(interface, world, ORDER_REPAIR_UNIT, tile_x, tile_y, 0, NO_OBJECT);
        interface->selection = saved;
        break;
    }
    case CURSOR_MODE_SELL: {
        ObjectKind kind = interface_object_at(world, &interface->view, input->mouse_x, input->mouse_y, &side, &index);
        if (kind == OBJECT_BUILDING && side == interface->local_side) {
            queue_building_order(interface, world, ORDER_SELL, index, side, index);
        }
        break;
    }
    case CURSOR_MODE_ORNITHOPTER:
    case CURSOR_MODE_DEATH_HAND: {
        int kind = interface->cursor_mode == CURSOR_MODE_ORNITHOPTER ? KIND_ORNITHOPTER : KIND_DEATH_HAND;
        queue_parameter_order(interface, world, ORDER_SPECIAL_WEAPON, kind, tile_x, tile_y);
        interface->cursor_mode = CURSOR_MODE_NORMAL;
        break;
    }
    default:
        click_map_normal(interface, world, input, tile_x, tile_y);
        break;
    }
}

/* ---- keys ---- */

/* Clamps a view origin like the original's centring helpers: at least 0,
   below map size - view size (0x4a2884, 0x455f55). */
static void set_view(Interface *interface, const World *world, int scroll_x, int scroll_y)
{
    interface->view.scroll_x = scroll_x;
    interface->view.scroll_y = scroll_y;
    map_view_clamp(&interface->view, &world->map);
}

void interface_home_view(Interface *interface, World *world, bool select_mcv)
{
    Side *mine = &world->sides[interface->local_side];
    const Templates *templates = &world->data->templates;
    uint16_t home = mine->primary[building_primary_slot(BUILDING_KIND_CONSTRUCTION_YARD)];
    if (home == NO_OBJECT) {
        /* the building of the lowest type id, the first one on a tie (0x455e7d: a later one replaces it only when lower) */
        for (uint16_t i = side_first(mine, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(mine, i)->next) {
            if (home == NO_OBJECT
                || templates->buildings[side_object(mine, i)->as.building.template_index].type_id
                       < templates->buildings[side_object(mine, home)->as.building.template_index].type_id) {
                home = i;
            }
        }
    }
    if (home != NO_OBJECT) {
        /* the view centres on the building's left edge and half its picture
           height above the bottom edge (0x455ebb) */
        const Building *building = &side_object(mine, home)->as.building;
        const BuildingTemplate *template = &templates->buildings[building->template_index];
        int height = 0;
        if (template->element >= 0 && template->element < MAX_GRAPHICS_ELEMENTS) {
            int sprite = world->data->sprite_index.building_frame[template->element][0];
            if (sprite >= 0 && (size_t)sprite < world->data->sprites.count) height = world->data->sprites.images[sprite].height;
        }
        set_view(interface, world, building->x / 65536 - VIEW_WIDTH / 2, building->y / 65536 - height / 2 - VIEW_HEIGHT / 2);
        return;
    }
    /* no building: the last MCV, else the first unit (0x455f8d) */
    uint16_t unit_index = NO_OBJECT;
    for (uint16_t i = side_first(mine, OBJECT_UNIT); i != NO_OBJECT; i = side_object(mine, i)->next) {
        if (unit_index == NO_OBJECT || templates->units[side_object(mine, i)->as.unit.template_index].special_kind == KIND_MCV) {
            unit_index = i;
        }
    }
    if (unit_index == NO_OBJECT) return;
    const Unit *unit = &side_object(mine, unit_index)->as.unit;
    set_view(interface, world, unit->x / 65536 - VIEW_WIDTH / 2, unit->y / 65536 - VIEW_HEIGHT / 2);
    if (select_mcv && templates->units[unit->template_index].special_kind == KIND_MCV) {
        clear_selection(interface, world);
        select_unit(interface, world, unit_index, false);
    }
}

/* 0x4a2800: the view centred on the mean position of the selected units;
   false when none is selected. */
static bool centre_on_selected_units(Interface *interface, World *world)
{
    const Side *mine = &world->sides[interface->local_side];
    if (interface->selection.unit_count == 0) return false;
    long sum_x = 0, sum_y = 0;
    for (int i = 0; i < interface->selection.unit_count; i++) {
        const Unit *unit = &side_object_const(mine, interface->selection.units[i])->as.unit;
        sum_x += unit->x / 65536;
        sum_y += unit->y / 65536;
    }
    int count = interface->selection.unit_count;
    set_view(interface, world, (int)(sum_x / count) - VIEW_WIDTH / 2, (int)(sum_y / count) - VIEW_HEIGHT / 2);
    return true;
}

/* 0x4a28d0: the view centred on the selected building (its picture centre:
   x + width / 2, bottom - height / 2). */
static bool centre_on_selected_building(Interface *interface, World *world)
{
    if (interface->selection.building == NO_OBJECT) return false;
    const Building *building = &side_object(&world->sides[interface->local_side], interface->selection.building)->as.building;
    const BuildingTemplate *template = &world->data->templates.buildings[building->template_index];
    set_view(interface, world, building->x / 65536 + template->width_px / 2 - VIEW_WIDTH / 2,
             building->y / 65536 - template->height_px / 2 - VIEW_HEIGHT / 2);
    return true;
}

/* 0x4a29e0: the unit after the first selected one that may be selected
   (not leaving a factory, dying, flying or carried), from the start of the
   list when there is none after it; it alone is selected. */
static void select_next_unit(Interface *interface, World *world)
{
    Side *mine = &world->sides[interface->local_side];
    uint16_t current = NO_OBJECT;
    for (uint16_t i = side_first(mine, OBJECT_UNIT); i != NO_OBJECT; i = side_object(mine, i)->next) {
        const Unit *unit = &side_object(mine, i)->as.unit;
        if (unit->selected && unit->state != UNIT_STATE_MOVE_TO_TILE && unit->state != UNIT_STATE_DYING
            && !(unit->flags & (UNIT_AIR | UNIT_CARRIED))) {
            current = i;
            break;
        }
    }
    clear_selection(interface, world);
    uint16_t start = current != NO_OBJECT ? side_object(mine, current)->next : NO_OBJECT;
    for (int pass = 0; pass < 2; pass++) {
        for (uint16_t i = pass == 0 ? start : side_first(mine, OBJECT_UNIT); i != NO_OBJECT; i = side_object(mine, i)->next) {
            const Unit *unit = &side_object(mine, i)->as.unit;
            if (unit->state == UNIT_STATE_MOVE_TO_TILE || unit->state == UNIT_STATE_DYING || (unit->flags & (UNIT_AIR | UNIT_CARRIED))) {
                continue;
            }
            select_unit(interface, world, i, false);
            return;
        }
    }
}

/* 0x432f50: Ctrl + digit, while any unit is selected, takes the group's old
   members out of it and puts the selected units in (unit +0x28). */
static void assign_group(Interface *interface, World *world, int digit)
{
    Side *mine = &world->sides[interface->local_side];
    if (interface->selection.unit_count == 0) return;
    for (uint16_t i = side_first(mine, OBJECT_UNIT); i != NO_OBJECT; i = side_object(mine, i)->next) {
        Unit *unit = &side_object(mine, i)->as.unit;
        if (unit->group == digit) unit->group = NO_GROUP;
        if (unit->selected) unit->group = (uint8_t)digit;
    }
}

/* 0x455a60: when the group has a member that is not leaving a factory, its
   members (not flying or carried) are selected, the rest deselected when
   `replace`, and the building selection dropped; false for an empty group. */
static bool select_group(Interface *interface, World *world, int digit, bool replace)
{
    Side *mine = &world->sides[interface->local_side];
    bool any = false;
    for (uint16_t i = side_first(mine, OBJECT_UNIT); i != NO_OBJECT; i = side_object(mine, i)->next) {
        const Unit *unit = &side_object(mine, i)->as.unit;
        if (unit->group == digit && unit->state != UNIT_STATE_MOVE_TO_TILE) any = true;
    }
    if (!any) return false;
    if (replace) clear_selection(interface, world);
    if (interface->selection.building != NO_OBJECT) {
        side_object(mine, interface->selection.building)->as.building.selected = 0;
        interface->selection.building = NO_OBJECT;
    }
    for (uint16_t i = side_first(mine, OBJECT_UNIT); i != NO_OBJECT; i = side_object(mine, i)->next) {
        const Unit *unit = &side_object(mine, i)->as.unit;
        if (unit->group == digit && unit->state != UNIT_STATE_MOVE_TO_TILE && !(unit->flags & (UNIT_AIR | UNIT_CARRIED))) {
            select_unit(interface, world, i, false);
        }
    }
    return true;
}

/* 0x455af0: the view centred on the group's last member. */
static void centre_on_group(Interface *interface, World *world, int digit)
{
    const Side *mine = &world->sides[interface->local_side];
    const Unit *last = NULL;
    for (uint16_t i = side_first(mine, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(mine, i)->next) {
        const Unit *unit = &side_object_const(mine, i)->as.unit;
        if (unit->group == digit) last = unit;
    }
    if (last != NULL) set_view(interface, world, last->x / 65536 - VIEW_WIDTH / 2, last->y / 65536 - VIEW_HEIGHT / 2);
}

/* The digit keys, read as held keys like the original (0x42dbed..0x42de19):
   Ctrl assigns, Alt selects and keeps the view on the group, Shift adds,
   a plain digit selects. The unit response plays once per press (latch
   0x50f120, cleared on release); Shift + digit never raises it, because
   the original only answers there while the latch is already set. */
static void handle_group_keys(Interface *interface, World *world, const InputState *input)
{
    for (int digit = 0; digit < CONTROL_GROUPS; digit++) {
        bool *latched = &interface->group_key_latched[digit];
        if (!input->held[KEY_DIGIT_0 + digit]) {
            *latched = false;
            continue;
        }
        if (input->ctrl) {
            assign_group(interface, world, digit);
        } else if (input->alt) {
            if (!select_group(interface, world, digit, true)) continue;
            if (!*latched) {
                *latched = true;
                interface->response_count = 1;
                interface->response_confirm = false;
            }
            centre_on_group(interface, world, digit);
        } else if (input->shift) {
            if (select_group(interface, world, digit, false) && *latched) {
                interface->response_count = 1;
                interface->response_confirm = false;
            }
        } else if (select_group(interface, world, digit, true) && !*latched) {
            *latched = true;
            interface->response_count = 1;
            interface->response_confirm = false;
        }
    }
}

/* HandleGameLoopEvents' keys (0x42d92c..0x42dbeb); F1..F8 and A belong to
   network play (chat, paging, alliances) and are not handled. */
static void handle_keys(Interface *interface, World *world, const InputState *input)
{
    if (input->pressed[KEY_S]) {    /* 0x4415e0: stop the selection */
        queue_selection_order(interface, world, ORDER_STOP_UNITS, 0, 0, 0, NO_OBJECT);
        if (interface->selection.building != NO_OBJECT) {
            queue_building_order(interface, world, ORDER_STOP_BUILDINGS, interface->selection.building, 0, NO_OBJECT);
        }
    }
    if (input->pressed[KEY_X]) queue_selection_order(interface, world, ORDER_SCATTER, 0, 0, 0, NO_OBJECT);
    if (input->pressed[KEY_P] && interface->selection.building != NO_OBJECT) {
        /* 0x441840: order 32 without the voice the click gives */
        queue_building_order(interface, world, ORDER_SET_PRIMARY, interface->selection.building, 0, NO_OBJECT);
    }
    if (input->pressed[KEY_G]) guard_selection(interface, world);      /* 0x42d9af: as the button */
    if (input->pressed[KEY_R]) retreat_selection(interface, world);    /* 0x42da0f: as the button */
    if (input->pressed[KEY_H]) interface_home_view(interface, world, true);         /* 0x42dab3 */
    if (input->pressed[KEY_E]) {    /* 0x42dac8: every own unit strictly inside the view, silently */
        box_select(interface, world, interface->view.scroll_x, interface->view.scroll_y,
                   interface->view.scroll_x + VIEW_WIDTH, interface->view.scroll_y + VIEW_HEIGHT);
    }
    if (input->pressed[KEY_N]) {    /* 0x42db00 */
        select_next_unit(interface, world);
        centre_on_selected_units(interface, world);
    }
    /* T and Y switch the cursor mode on, silently and without toggling (0x42db2d) */
    if (input->pressed[KEY_T]) interface->cursor_mode = CURSOR_MODE_REPAIR;
    if (input->pressed[KEY_Y]) interface->cursor_mode = CURSOR_MODE_SELL;
    if (input->pressed[KEY_HOME] && !centre_on_selected_units(interface, world)) {    /* 0x42db58 */
        centre_on_selected_building(interface, world);
    }
    /* Ctrl + F9..F12 store the view, F9..F12 restore it, while held (0x42dbba) */
    for (int f = 0; f < VIEW_BOOKMARKS; f++) {
        if (!input->held[KEY_F9 + f]) continue;
        if (input->ctrl) {
            interface->bookmark_x[f] = interface->view.scroll_x;
            interface->bookmark_y[f] = interface->view.scroll_y;
        } else {
            set_view(interface, world, interface->bookmark_x[f], interface->bookmark_y[f]);
        }
    }
    handle_group_keys(interface, world, input);
    if (world->won || world->lost) {
        /* 0x431b09: Escape held cuts the wait before the score screen short */
        if (input->held[KEY_ESCAPE] && world->campaign.end_countdown > 0) world->campaign.end_countdown = 0;
        if (world->campaign.ended) interface->continue_requested = true;    /* the countdown was 0 in the outcome pass */
    } else if (input->pressed[KEY_ESCAPE] || input->pressed[KEY_SPACE]) {
        interface->menu_requested = true;    /* 0x431567: Escape or Space opens the in-game menu */
    }
}

/* ---- the cursor ---- */

#define CELL_UNSELECTABLE_BUILDING 0x400u    /* cell bit tested at 0x42b633: only turrets there give the select cursor */
#define CELL_OCCUPIED 0x3f8u                  /* a unit or building stands on the cell (0x42b7a7) */
#define CELL_UNIT_OCCUPANT 0x3e8u             /* a vehicle or infantry stands on the cell (0x42b41b) */

/* 0x42a7f0: the side owns a building of the kind. */
static bool side_owns_kind(const World *world, int side, int kind)
{
    const Side *owner = &world->sides[side];
    for (uint16_t i = side_first(owner, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(owner, i)->next) {
        if (world->data->templates.buildings[side_object_const(owner, i)->as.building.template_index].kind == kind) return true;
    }
    return false;
}

/* 0x4a23f0: one selected own unit is of the special kind. */
static bool selection_any_of_kind(const Interface *interface, const World *world, int kind)
{
    const Side *side = &world->sides[interface->local_side];
    for (int i = 0; i < interface->selection.unit_count; i++) {
        const Unit *unit = &side_object_const(side, interface->selection.units[i])->as.unit;
        if (world->data->templates.units[unit->template_index].special_kind == kind) return true;
    }
    return false;
}

/* 0x4a2430: one own building is selected. */
static bool own_building_selected(const Interface *interface, const World *world)
{
    const Side *side = &world->sides[interface->local_side];
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(side, i)->next) {
        if (side_object_const(side, i)->as.building.selected) return true;
    }
    return false;
}

static bool is_turret(const World *world, const Building *building)
{
    return world->data->templates.buildings[building->template_index].kind == BUILDING_KIND_TURRET;
}

/* The select cursor over a building cell unless the cell carries bit
   0x400, where only a turret shows it (0x42b633 .. 0x42b65f). */
static int building_cell_cursor(const World *world, uint32_t flags, const Building *building, int otherwise)
{
    if (!(flags & CELL_UNSELECTABLE_BUILDING)) return CURSOR_SELECT;
    return building != NULL && is_turret(world, building) ? CURSOR_SELECT : otherwise;
}

/* A unit under the pointer that the cursor may react to (0x4a1e70 and
   the hidden-unit test 0x42b456): NULL when none. */
static const Unit *cursor_unit(const Interface *interface, const World *world, int x, int y, int *side, uint16_t *index)
{
    if (interface_object_at(world, &interface->view, x, y, side, index) != OBJECT_UNIT) return NULL;
    return &side_object_const(&world->sides[*side], *index)->as.unit;
}

/* The building on a cell (0x4a2240), NULL when none. */
static const Building *cursor_building(World *world, int tile_x, int tile_y, int *side, uint16_t *index)
{
    GameObject *object = building_on_cell(world, tile_x, tile_y, side);
    if (object == NULL) return NULL;
    *index = object->index;
    return &object->as.building;
}

/* With own units selected, over a unit (0x42b44f .. 0x42b58f). */
static int unit_cursor_with_units(const Interface *interface, World *world, const InputState *input, int side, uint16_t index,
                                  int tile_x, int tile_y)
{
    const Unit *unit = &side_object_const(&world->sides[side], index)->as.unit;
    bool own = side == interface->local_side;
    if (unit->selected && own && !input->ctrl) {
        if (input->shift) return CURSOR_SELECT;
        switch (world->data->templates.units[unit->template_index].special_kind) {
        case KIND_MCV: return building_mcv_area_free(world, tile_x, tile_y) ? CURSOR_DEPLOY : CURSOR_NO_DEPLOY;
        case KIND_DEVASTATOR: return CURSOR_DEPLOY;
        case KIND_THUMPER: return (map_cell(&world->map, tile_x, tile_y)->flags & CELL_SAND) ? CURSOR_DEPLOY : CURSOR_NO_DEPLOY;
        case KIND_SABOTEUR: return unit->cargo >= SABOTEUR_STEALTH_FULL ? CURSOR_DEPLOY : CURSOR_NO_DEPLOY;
        default: return CURSOR_ARROW;
        }
    }
    if (is_friendly(interface, world, side) && !input->ctrl) return CURSOR_SELECT;
    if (input->alt && world->data->templates.units[unit->template_index].infantry && !own) {
        bool drive_on = (map_cell(&world->map, tile_x, tile_y)->flags & CELL_DRIVE_ON) != 0;
        if (selection_has_crusher(interface, world) && drive_on) return CURSOR_MOVE;
        return selection_has_armed_unit(interface, world) ? CURSOR_ATTACK : CURSOR_NO_ACTION;
    }
    return selection_can_attack(interface, world, own ? index : NO_OBJECT) ? CURSOR_ATTACK : CURSOR_NO_ACTION;
}

/* With own units selected, over a building cell (0x42b5b5 .. 0x42b729). */
static int building_cursor_with_units(const Interface *interface, World *world, const InputState *input, uint32_t flags,
                                      int side, const Building *building)
{
    const BuildingTemplate *template = &world->data->templates.buildings[building->template_index];
    bool own = side == interface->local_side;
    if (own && !input->ctrl) {
        if (template->kind == BUILDING_KIND_REPAIR_PAD && selection_has_vehicle(interface, world)) return CURSOR_ENTER;
        if (selection_all_of_kind(interface, world, KIND_HARVESTER) && template->kind == BUILDING_KIND_REFINERY) return CURSOR_ENTER;
        return building_cell_cursor(world, flags, building, CURSOR_NO_ACTION);
    }
    if (is_friendly(interface, world, side) && !input->ctrl) return building_cell_cursor(world, flags, building, CURSOR_NO_ACTION);
    if (selection_has_armed_unit(interface, world)) return CURSOR_ATTACK;
    if (selection_any_of_kind(interface, world, KIND_SABOTEUR)) {
        return !own && (building->flags & BUILDING_REAL) ? CURSOR_SABOTAGE : CURSOR_NO_ACTION;
    }
    if (selection_any_of_kind(interface, world, KIND_ENGINEER)) {
        return !own && (building->flags & BUILDING_CAPTURABLE) ? CURSOR_ENTER : CURSOR_NO_ACTION;
    }
    return CURSOR_NO_ACTION;
}

/* With a turret selected and no units (0x42b7a3 .. 0x42b89d). */
static int cursor_with_turret(const Interface *interface, World *world, const InputState *input, uint16_t turret, uint32_t flags,
                              int tile_x, int tile_y)
{
    if (!(flags & CELL_OCCUPIED)) return CURSOR_ARROW;
    int side;
    uint16_t index;
    const Building *building = cursor_building(world, tile_x, tile_y, &side, &index);
    if (is_friendly(interface, world, (int)(flags & CELL_OCCUPANT_SIDE_MASK)) && !input->ctrl) {
        return building_cell_cursor(world, flags, building, CURSOR_ARROW);
    }
    if (building != NULL) {
        if (building->selected && side == interface->local_side) return CURSOR_ARROW;
        return building_reaches_building(interface, world, turret, building) ? CURSOR_ATTACK : CURSOR_ARROW;
    }
    GameObject *object = side_object(&world->sides[interface->local_side], turret);
    return building_can_attack_tile(world, object, tile_x, tile_y, false) ? CURSOR_ATTACK : CURSOR_ARROW;
}

/* With an own building selected and no units (0x42b8af .. 0x42b94e): the
   primary cursor (12) over the selected building when 0x42b1d0 allows. */
static int cursor_with_building(const Interface *interface, World *world, uint32_t flags, int tile_x, int tile_y)
{
    if (!(flags & CELL_OCCUPIED)) return CURSOR_ARROW;
    int side;
    uint16_t index;
    const Building *building = cursor_building(world, tile_x, tile_y, &side, &index);
    if (building == NULL) return CURSOR_SELECT;
    if (building->selected && side == interface->local_side) {
        const BuildingTemplate *template = &world->data->templates.buildings[building->template_index];
        return primary_allowed(world, side, template) && !(building->flags & BUILDING_PRIMARY) ? CURSOR_DEPLOY : CURSOR_ARROW;
    }
    return building_cell_cursor(world, flags, building, CURSOR_ARROW);
}

/* With nothing selected (0x42b953 .. 0x42b9f6). */
static int cursor_with_nothing(const Interface *interface, World *world, uint32_t flags, int tile_x, int tile_y)
{
    if (!(flags & CELL_OCCUPIED)) return CURSOR_ARROW;
    int side;
    uint16_t index;
    if (flags & CELL_UNSELECTABLE_BUILDING) {
        const Building *building = cursor_building(world, tile_x, tile_y, &side, &index);
        return building != NULL && is_turret(world, building) ? CURSOR_SELECT : CURSOR_ARROW;
    }
    if ((int)(flags & CELL_OCCUPANT_SIDE_MASK) == interface->local_side || !(flags & CELL_UNIT_OCCUPANT)) return CURSOR_SELECT;
    int map_x = tile_x * TILE_PIXELS - interface->view.scroll_x, map_y = tile_y * TILE_PIXELS - interface->view.scroll_y + VIEW_TOP;
    return cursor_unit(interface, world, map_x, map_y, &side, &index) != NULL ? CURSOR_SELECT : CURSOR_ARROW;
}

/* The normal cursor mode in the view (0x42b3ae .. 0x42b9f8). */
static int normal_cursor(Interface *interface, World *world, const InputState *input, int x, int y)
{
    int tile_x = (x + interface->view.scroll_x) / TILE_PIXELS, tile_y = (y - VIEW_TOP + interface->view.scroll_y) / TILE_PIXELS;
    if (!map_contains(&world->map, tile_x, tile_y)) return CURSOR_ARROW;
    uint32_t flags = map_cell(&world->map, tile_x, tile_y)->flags;
    if (shroud_is_hidden(map_cell(&world->map, tile_x, tile_y))) {
        return interface->selection.unit_count > 0 ? CURSOR_MOVE : CURSOR_ARROW;    /* 0x42b3e0 */
    }
    if (interface->selection.unit_count == 0) {
        uint16_t turret = selected_turret(interface, world);
        if (turret != NO_OBJECT) return cursor_with_turret(interface, world, input, turret, flags, tile_x, tile_y);
        if (own_building_selected(interface, world)) return cursor_with_building(interface, world, flags, tile_x, tile_y);
        return cursor_with_nothing(interface, world, flags, tile_x, tile_y);
    }
    int side;
    uint16_t index;
    if (cursor_unit(interface, world, x, y, &side, &index) != NULL) {
        return unit_cursor_with_units(interface, world, input, side, index, tile_x, tile_y);
    }
    const Building *building = cursor_building(world, tile_x, tile_y, &side, &index);
    if (building != NULL) return building_cursor_with_units(interface, world, input, flags, side, building);
    return interface_ground_cursor(interface, world, flags, input->ctrl);
}

/* Repair mode (0x42b9fd .. 0x42baf2): the turning spanner over an own
   damaged real building, or with no building there over an own damaged
   vehicle on the cell while the side owns a repair pad; else the
   crossed-out spanner. */
static int repair_cursor(const Interface *interface, World *world, int x, int y)
{
    int tile_x = (x + interface->view.scroll_x) / TILE_PIXELS, tile_y = (y - VIEW_TOP + interface->view.scroll_y) / TILE_PIXELS;
    if (!map_contains(&world->map, tile_x, tile_y)) return CURSOR_REPAIR;
    int side;
    uint16_t index;
    const Building *building = cursor_building(world, tile_x, tile_y, &side, &index);
    if (building != NULL) {
        const BuildingTemplate *template = &world->data->templates.buildings[building->template_index];
        bool fixable = side == interface->local_side && building->hit_points < template->hit_points && (template->initial_flags & BUILDING_REAL);
        return fixable ? CURSOR_REPAIR_OK : CURSOR_REPAIR;
    }
    int map_x = tile_x * TILE_PIXELS - interface->view.scroll_x, map_y = tile_y * TILE_PIXELS - interface->view.scroll_y + VIEW_TOP;
    const Unit *unit = cursor_unit(interface, world, map_x, map_y, &side, &index);
    if (unit == NULL || side != interface->local_side || !side_owns_kind(world, side, BUILDING_KIND_REPAIR_PAD)) return CURSOR_REPAIR;
    const UnitTemplate *template = &world->data->templates.units[unit->template_index];
    return unit->hit_points < template->hit_points && !template->infantry ? CURSOR_REPAIR_OK : CURSOR_REPAIR;
}

/* The radar area (0x42bb5c .. 0x42bc0f): strictly inside the map picture,
   with the map shown (no score panel) and the radar online, the radar
   move cursor while units are selected, else the arrow. */
static bool radar_cursor(const Interface *interface, const World *world, int x, int y, int *cursor)
{
    if (!in_radar_picture(world, x, y)) return false;
    if (interface->map_toggle || !radar_online(world, interface->local_side)) return false;
    *cursor = interface->selection.unit_count > 0 ? CURSOR_RADAR : CURSOR_ARROW;
    return true;
}

static void choose_cursor(Interface *interface, World *world, const InputState *input)
{
    int x = input->mouse_x, y = input->mouse_y;
    if (interface->dragging) return;    /* 0x42b327: while a box is dragged only the edge scroll runs; the cursor stays */
    interface->cursor_id = CURSOR_ARROW;
    if (!in_view(x, y)) {
        radar_cursor(interface, world, x, y, &interface->cursor_id);
        return;
    }
    switch (interface->cursor_mode) {
    case CURSOR_MODE_REPAIR: interface->cursor_id = repair_cursor(interface, world, x, y); break;
    case CURSOR_MODE_SELL: {
        int tile_x = (x + interface->view.scroll_x) / TILE_PIXELS, tile_y = (y - VIEW_TOP + interface->view.scroll_y) / TILE_PIXELS;
        int side = -1;
        uint16_t index;
        bool own = map_contains(&world->map, tile_x, tile_y) && cursor_building(world, tile_x, tile_y, &side, &index) != NULL
                && side == interface->local_side;
        interface->cursor_id = own ? CURSOR_SELL_OK : CURSOR_SELL;    /* 0x42baf7 */
        break;
    }
    case CURSOR_MODE_ORNITHOPTER: interface->cursor_id = CURSOR_ORNITHOPTER; break;
    case CURSOR_MODE_DEATH_HAND: interface->cursor_id = CURSOR_DEATH_HAND; break;
    case CURSOR_MODE_PLACE: interface->cursor_id = CURSOR_ARROW; break;
    default: interface->cursor_id = normal_cursor(interface, world, input, x, y); break;
    }
}
/* 0x4a2580: one of the selected units is infantry. */
static bool selection_has_infantry(const Interface *interface, const World *world)
{
    const Side *side = &world->sides[interface->local_side];
    for (int i = 0; i < interface->selection.unit_count; i++) {
        const Unit *unit = &side_object_const(side, interface->selection.units[i])->as.unit;
        if (world->data->templates.units[unit->template_index].infantry) return true;
    }
    return false;
}

int interface_ground_cursor(const Interface *interface, const World *world, uint32_t cell_flags, bool ctrl)
{
    if (ctrl && selection_has_armed_unit(interface, world)) return CURSOR_ATTACK;    /* 0x42b72e */
    bool drive_on = (cell_flags & CELL_DRIVE_ON) != 0;
    bool walk_on = (cell_flags & CELL_WALK_ON) != 0;
    if (drive_on && walk_on) {
        /* 0x42b755: spice under an all-harvester selection is "attacked" (harvested) */
        if ((cell_flags & CELL_SPICE_MASK) && selection_all_of_kind(interface, world, KIND_HARVESTER)) {
            return CURSOR_ATTACK;
        }
        return CURSOR_MOVE;
    }
    if (walk_on && !drive_on && selection_has_infantry(interface, world)) return CURSOR_INFANTRY_MOVE;    /* 0x42b778 */
    return CURSOR_NO_ACTION;    /* 0x42b78d */
}


/* 0x42e5d0: one of the eight upgrade slots can be upgraded (0x42b0b0). */
static bool any_upgrade_possible(const World *world, const Side *side)
{
    for (int slot = 0; slot < STARPORT_OFFERS; slot++) {
        int type = side->starport_upgrades[slot];
        if (type != 0xff && production_can_upgrade(world, side, type)) return true;
    }
    return false;
}

/* The page tabs, as the main loop sets them each frame (0x431313..0x4313c5).
   Without a starport (0x42a7f0 kind 13) the starport page closes (order 44,
   the build page's scroll buttons back, the starport buttons gone) and the
   STARPORT tab is hidden; with one, the tab is shown again once the build
   page is up. Likewise the UPGRADE tab is hidden while nothing can be
   upgraded (0x42e5d0) and shown again on the build page when something can.
   Neither test switches away from the upgrade page, which stays open with
   nothing left to upgrade. */
static void update_tabs(Interface *interface, World *world)
{
    const Side *side = &world->sides[interface->local_side];
    bool starport = false;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT && !starport; i = side_object_const(side, i)->next) {
        const Building *building = &side_object_const(side, i)->as.building;
        starport = world->data->templates.buildings[building->template_index].kind == BUILDING_KIND_STARPORT;
    }
    uint8_t *state = interface->button_state;
    if (!starport) {
        if (interface->sidebar_page == PAGE_STARPORT) {
            interface->sidebar_page = PAGE_BUILD;
            queue_parameter_order(interface, world, ORDER_STARPORT_CANCEL, 0, 0, 0);
            show_scroll_buttons(interface, true);
            state[UI_BUTTON_STARPORT_CANCEL] = 0;
            state[UI_BUTTON_STARPORT_ORDER] = 0;
        }
        state[UI_BUTTON_PAGE_STARPORT] = 0;
    } else if (state[UI_BUTTON_PAGE_STARPORT] == 0 && interface->sidebar_page == PAGE_BUILD) {
        state[UI_BUTTON_PAGE_STARPORT] = 1;
    }
    if (!any_upgrade_possible(world, side)) {
        state[UI_BUTTON_PAGE_BUILD] = 0;
    } else if (state[UI_BUTTON_PAGE_BUILD] == 0 && interface->sidebar_page == PAGE_BUILD) {
        state[UI_BUTTON_PAGE_BUILD] = 1;
    }
}

/* The fade counter 0x50efec of the radar area, as the frame hub drives it:
   the score panel of the map toggle sets it to 1 whenever it redraws (on
   ticks with bit 4 clear, 0x40d468 / 0x40d78d); an online radar clears
   it (0x40d84b); the radar-off emblem (0x40d7a0) blends with weight
   counter / 64 while the counter is at most 64 (ColourFadeIn 0x40d200)
   and counts on, after which the emblem stays. */
static void update_radar_fade(Interface *interface, const World *world)
{
    interface->radar_fade_step = -1;
    if (interface->map_toggle) {
        if (!(world->ticks & 0x10)) interface->radar_fade_next = 1;
        return;
    }
    if (radar_online(world, interface->local_side)) {
        interface->radar_fade_next = 0;
        return;
    }
    if (interface->radar_fade_next <= 64) interface->radar_fade_step = interface->radar_fade_next++;
}

/* Edge scrolling (0x42bc1b..0x42be85). The mouse on the bottom or top row
   of the screen moves the view 20 pixels (0x4e6cf0) down or up, on the
   right or left column (or, while a selection box is dragged, anywhere
   right of the map view) right or left. The arrow cursor of the
   direction is returned, or its barred twin once the view stops at the
   map's end; a diagonal is shown only when both directions move, and a
   blocked side next to a moving one keeps the moving one's arrow.
   -1 when the mouse is not at an edge. In the retail game the arrow keys
   take part only with the debug byte 0x4e6cc8 cleared, which never
   happens, so they do not scroll the map. */
static int edge_scroll(Interface *interface, const World *world, int x, int y)
{
    int max_x = world->map.width * TILE_PIXELS - VIEW_WIDTH, max_y = world->map.height * TILE_PIXELS - VIEW_HEIGHT;
    int vertical = -1;
    if (y >= SCREEN_HEIGHT - 1) {
        interface->view.scroll_y += SCROLL_STEP;
        vertical = CURSOR_SCROLL_DOWN;
        if (interface->view.scroll_y > max_y) {
            interface->view.scroll_y = max_y;
            vertical = CURSOR_END_DOWN;
        }
    } else if (y < 1) {
        interface->view.scroll_y -= SCROLL_STEP;
        vertical = CURSOR_SCROLL_UP;
        if (interface->view.scroll_y < 0) {
            interface->view.scroll_y = 0;
            vertical = CURSOR_END_UP;
        }
    }
    bool right = x >= SCREEN_WIDTH - 1 || (interface->dragging && x > VIEW_WIDTH);
    if (right) {
        interface->view.scroll_x += SCROLL_STEP;
        if (interface->view.scroll_x <= max_x) {
            if (vertical == CURSOR_SCROLL_DOWN) return CURSOR_SCROLL_DOWN_RIGHT;
            if (vertical == CURSOR_SCROLL_UP) return CURSOR_SCROLL_UP_RIGHT;
            return CURSOR_SCROLL_RIGHT;
        }
        interface->view.scroll_x = max_x;
        if (vertical == CURSOR_END_DOWN) return CURSOR_END_DOWN_RIGHT;
        if (vertical == CURSOR_END_UP) return CURSOR_END_UP_RIGHT;
        if (vertical == CURSOR_SCROLL_UP || vertical == CURSOR_SCROLL_DOWN) return vertical;
        return CURSOR_END_RIGHT;
    }
    if (x < 1) {
        interface->view.scroll_x -= SCROLL_STEP;
        if (interface->view.scroll_x >= 0) {
            if (vertical == CURSOR_SCROLL_DOWN) return CURSOR_SCROLL_DOWN_LEFT;
            if (vertical == CURSOR_SCROLL_UP) return CURSOR_SCROLL_UP_LEFT;
            return CURSOR_SCROLL_LEFT;
        }
        interface->view.scroll_x = 0;
        if (vertical == CURSOR_END_DOWN) return CURSOR_END_DOWN_LEFT;
        if (vertical == CURSOR_END_UP) return CURSOR_END_UP_LEFT;
        if (vertical == CURSOR_SCROLL_UP || vertical == CURSOR_SCROLL_DOWN) return vertical;
        return CURSOR_END_LEFT;
    }
    return vertical;
}

/* 0x42be8d: on the build page the held Down arrow moves both icon columns
   one icon down while more icons follow, the Up arrow one icon up; every
   frame and silently. Left and right arrows do nothing in the retail
   game. */
static void arrow_keys_scroll_sidebar(Interface *interface, const World *world, const InputState *input)
{
    if (interface->sidebar_page != PAGE_BUILD) return;
    int list[TYPE_COUNT];
    int buildings = interface_buildable_buildings(world, interface->local_side, list, TYPE_COUNT);
    int units = interface_buildable_units(world, interface->local_side, list, TYPE_COUNT);
    if (input->key_down) {
        if (interface->building_scroll + ICON_COLUMN_SIZE < buildings) interface->building_scroll++;
        if (interface->unit_scroll + ICON_COLUMN_SIZE < units) interface->unit_scroll++;
    } else if (input->key_up) {
        if (interface->building_scroll > 0) interface->building_scroll--;
        if (interface->unit_scroll > 0) interface->unit_scroll--;
    }
}

/* A drag released more than 3 pixels from its anchor in both axes (anchor
   taken back to the screen with the current scroll, 0x42c807 .. 0x42c89d)
   makes a box in map pixels, which in any cursor mode ends that mode and,
   when it held a unit, answers with the selection voice (0x42c88b,
   0x42d111); true then. A shorter drag goes on as a plain release. */
static bool release_box(Interface *interface, World *world, int x, int y)
{
    int anchor_x = interface->drag_x - interface->view.scroll_x;
    int anchor_y = interface->drag_y + VIEW_TOP - interface->view.scroll_y;
    if (abs(anchor_x - x) <= DRAG_THRESHOLD || abs(anchor_y - y) <= DRAG_THRESHOLD) return false;
    if (box_select(interface, world, interface->drag_x, interface->drag_y, x + interface->view.scroll_x,
                   y - VIEW_TOP + interface->view.scroll_y)) {
        interface->response_count = 1;
        interface->response_confirm = false;
    }
    interface->cursor_mode = CURSOR_MODE_NORMAL;
    return true;
}

/* A left release over the radar picture (0x42cb78 .. 0x42cc35): with an
   online radar (an outpost and power at 100 or more) and units selected,
   they move to the cell (0x440df0) and confirm (0x4874a0(1)); nothing
   otherwise. */
static void release_on_radar(Interface *interface, World *world, int x, int y)
{
    if (!radar_online(world, interface->local_side) || interface->selection.unit_count == 0) return;
    int tile_x, tile_y;
    radar_cell(world, x, y, &tile_x, &tile_y);
    queue_selection_order(interface, world, ORDER_MOVE, tile_x, tile_y, 0, NO_OBJECT);
}

/* The left button coming up (0x42c747 .. 0x42d911): the Options button
   held down opens the in-game menu wherever the pointer is now (0x42c753);
   every held-down button shows up again (0x42c7f0); then a long drag makes
   its box, else the release acts where it is - in the icon area on the
   page's icons, over the radar picture (unless the score panel is shown,
   0x42cb6b) on the radar, else in the view as a map click of the cursor
   mode. The drag ends (0x42d911). */
static void release_left(Interface *interface, World *world, const InputState *input)
{
    int x = input->mouse_x, y = input->mouse_y;
    if (interface->button_state[UI_BUTTON_OPTIONS] == 2) {
        interface->menu_requested = true;
        interface->button_state[UI_BUTTON_OPTIONS] = 1;
    }
    for (int b = 0; b < UI_BUTTON_COUNT; b++) {
        if (interface->button_state[b] == 2) interface->button_state[b] = 1;
    }
    bool dragging = interface->dragging;
    interface->dragging = false;
    if (dragging && release_box(interface, world, x, y)) return;
    if (interface_in_icon_area(x, y)) release_on_icons(interface, world, x, y);
    else if (!interface->map_toggle && in_radar_picture(world, x, y)) release_on_radar(interface, world, x, y);
    else if (in_view(x, y)) click_map(interface, world, input);
}

/* The left button held over the radar picture (0x42bf18 .. 0x42c06f),
   every frame: unless a drag runs or the score panel is shown, with an
   online radar and no unit selected the view centres on the cell, the
   origin clamped to the map (the larger limit first). */
static void hold_on_radar(Interface *interface, const World *world, int x, int y)
{
    if (interface->dragging || interface->map_toggle || !in_radar_picture(world, x, y)) return;
    if (!radar_online(world, interface->local_side) || interface->selection.unit_count > 0) return;
    int tile_x, tile_y;
    radar_cell(world, x, y, &tile_x, &tile_y);
    int max_x = world->map.width * TILE_PIXELS - VIEW_WIDTH, max_y = world->map.height * TILE_PIXELS - VIEW_HEIGHT;
    int scroll_x = tile_x * TILE_PIXELS - VIEW_WIDTH / 2, scroll_y = tile_y * TILE_PIXELS - VIEW_HEIGHT / 2;
    interface->view.scroll_x = scroll_x > max_x ? max_x : scroll_x < 0 ? 0 : scroll_x;
    interface->view.scroll_y = scroll_y > max_y ? max_y : scroll_y < 0 ? 0 : scroll_y;
}

/* The left button going down (0x42c19d .. 0x42c742): a press in the view
   anchors a drag in map pixels, any other press ends one (0x42c1a9 ..
   0x42c1f4); then the buttons of every page and of the page shown are
   tested, each chain stopping at its first hit. The icons and the radar
   act on the release (or, for the radar with nothing selected, while the
   button is held). */
static void press_left(Interface *interface, World *world, const UiResource *ui, int x, int y)
{
    interface->dragging = in_view(x, y);
    if (interface->dragging) {
        interface->drag_x = x + interface->view.scroll_x;
        interface->drag_y = y - VIEW_TOP + interface->view.scroll_y;
    }
    press_common_buttons(interface, world, ui, x, y);
    press_page_buttons(interface, world, ui, x, y);
}

/* The mouse part of HandleGameLoopEvents in the original's order: the
   held left button over the radar (0x42bf18), the right button going down
   (0x42c07d) and coming up (0x42c175: only the four scroll buttons show up
   again, 0x42c180), the left button going down (0x42c19d) and coming up
   (0x42c747). */
static void handle_mouse(Interface *interface, World *world, const InputState *input, const UiResource *ui)
{
    int x = input->mouse_x, y = input->mouse_y;
    if (input->left_held) hold_on_radar(interface, world, x, y);
    if (input->right_pressed) press_right(interface, world, ui, x, y);
    if (input->right_released) {
        for (int b = UI_BUTTON_SCROLL_BUILDINGS_UP; b <= UI_BUTTON_SCROLL_UNITS_DOWN; b++) {
            if (interface->button_state[b] == 2) interface->button_state[b] = 1;
        }
    }
    if (input->left_pressed) press_left(interface, world, ui, x, y);
    if (input->left_released) release_left(interface, world, input);
}

/* The world's announcements of the frame: every one goes to the audio
   layer (house voices); only the text entries become message lines, as
   only those callers of 0x40cf30 exist (mission messages 0x43be9c,
   palace items ready 0x42e98d, BuildingEngineered 0x4825d2,
   ReachedUnitLimit 0x43d9ec / 0x43e3f9, NeutralBecomeHostile 0x487b17;
   the others are network texts). */
static void drain_announcements(Interface *interface, World *world)
{
    GameMessage message;
    while ((message = world_next_message(world)) != MESSAGE_NONE) {
        if (interface->new_message_count < 16) interface->new_messages[interface->new_message_count++] = message;
        int text_id = world_last_message_text(world);
        if (message != MESSAGE_TEXT || world->data == NULL || text_id < 0 || (size_t)text_id >= world->data->text.count) continue;
        interface_add_message_line(interface, world->data->text.entries[text_id].value, world_last_message_tick(world));
    }
}

void interface_update(Interface *interface, World *world, const InputState *input, const UiResource *ui)
{
    interface->frame++;
    /* the steps the original takes after drawing the previous frame: the
       move markers advance (0x40fa00) and an expired message line goes
       (0x40cf09) */
    interface_advance_move_markers(interface, world);
    interface_expire_message_line(interface, world->ticks);
    interface->building_scroll_drawn = interface->building_scroll;    /* 0x43101b */
    interface->unit_scroll_drawn = interface->unit_scroll;
    update_radar_fade(interface, world);
    update_tabs(interface, world);
    interface->response_count = 0;
    interface->response_unit = NO_OBJECT;
    interface->ui_sample_count = 0;
    interface->new_message_count = 0;
    if ((interface->frame % 3) == 0) interface->cursor_frame = (interface->cursor_frame + 1) & 7;
    prune_selection(interface, world);
    int x = input->mouse_x, y = input->mouse_y;
    interface->hover_x = x;
    interface->hover_y = y;

    int scroll_cursor = edge_scroll(interface, world, x, y);
    arrow_keys_scroll_sidebar(interface, world, input);

    handle_mouse(interface, world, input, ui);
    /* HandleGameLoopEvents' keys come after the mouse (0x42d918) */
    handle_keys(interface, world, input);
    if (interface->cursor_mode == CURSOR_MODE_PLACE) {
        int tile_x = (x + interface->view.scroll_x) / TILE_PIXELS, tile_y = (y - VIEW_TOP + interface->view.scroll_y) / TILE_PIXELS;
        int template_index = building_house_version(world, &world->sides[interface->local_side], interface->place_type);
        interface->placement_valid = in_view(x, y) && template_index >= 0
                                  && interface_placement_valid(world, interface->local_side, template_index, tile_x, tile_y);
    }
    /* the page drawn steps its own counter: the build page (BlitUIIcons,
       0x40e700) and the upgrade page (0x40f0a8), 0..40 */
    if (interface->sidebar_page == PAGE_BUILD) interface->build_blink = interface->build_blink >= 40 ? 0 : interface->build_blink + 1;
    if (interface->sidebar_page == PAGE_UPGRADE) interface->upgrade_blink = interface->upgrade_blink >= 40 ? 0 : interface->upgrade_blink + 1;
    choose_cursor(interface, world, input);
    if (scroll_cursor >= 0 && interface->cursor_mode == CURSOR_MODE_NORMAL && !interface->dragging) {
        interface->cursor_id = scroll_cursor;
    }
    drain_announcements(interface, world);
}
