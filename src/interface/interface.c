/* The in-game input (HandleGameLoopEvents 0x42b280,
   engine-spec-v2/09-interface-ingame/) and the interface state around it:
   move markers, message lines, sidebar buttons and pages. The orders go
   through the generators of core/order_generators.c; the selection lives
   in the objects (interface/selection.c). docs/coverage-v2/interface-ingame.md
   holds the comparison with the original, part by part. */
#include "interface/interface.h"
#include "core/building.h"
#include "core/combat.h"
#include "core/order_generators.h"
#include "core/orders.h"
#include "core/production.h"
#include "core/shroud.h"
#include "core/unit.h"
#include "interface/selection.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SELECTION_CLASS_COUNT 6

static const int SELECTION_WIDTH[SELECTION_CLASS_COUNT] = {16, 24, 32, 64, 96, 32};
static const int SELECTION_HEIGHT[SELECTION_CLASS_COUNT] = {19, 24, 32, 64, 96, 32};

void interface_init(Interface *interface, const World *world, int local_side)
{
    memset(interface, 0, sizeof *interface);
    interface->local_side = local_side;
    interface->sidebar_page = PAGE_BUILD;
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
    /* the building icon list +0x260bc in its own order (templates; the
       port's building record and orders carry their groups) */
    const Side *owner = &world->sides[side];
    int count = 0;
    for (int i = 0; i < owner->building_icon_count && i < ICON_LIST_SIZE && count < capacity; i++) {
        if (owner->building_icons[i] == 0xff) continue;
        types[count++] = world->data->templates.buildings[owner->building_icons[i]].type_id;
    }
    return count;
}

int interface_buildable_units(const World *world, int side, int *templates, int capacity)
{
    /* the unit icon list +0x261b4 in its own order */
    const Side *owner = &world->sides[side];
    int count = 0;
    for (int i = 0; i < owner->unit_icon_count && i < ICON_LIST_SIZE && count < capacity; i++) {
        if (owner->unit_icons[i] == 0xff) continue;
        templates[count++] = owner->unit_icons[i];
    }
    return count;
}

bool interface_button_visible(const Interface *interface, int button)
{
    return button >= 0 && button < UI_BUTTON_COUNT && interface->button_state[button] != 0;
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

bool interface_in_icon_area(int x, int y)
{
    return x > BUILDING_COLUMN_X && x < UNIT_COLUMN_X + ICON_WIDTH
        && y > ICON_COLUMN_Y && y < ICON_COLUMN_Y + ICON_COLUMN_SIZE * ICON_PITCH;
}

int interface_upgrade_slot_at(int x, int y)
{
    if (!interface_in_icon_area(x, y)) return -1;
    return (y - ICON_COLUMN_Y) / ICON_PITCH * 2 + (x > BUILDING_COLUMN_X + ICON_WIDTH ? 1 : 0);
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

/* ---- speech requests ---- */

static SpeechRequest *new_speech(Interface *interface, SpeechKind kind)
{
    if (interface->speech_count >= SPEECH_REQUESTS) return NULL;
    SpeechRequest *request = &interface->speech[interface->speech_count++];
    memset(request, 0, sizeof *request);
    request->kind = (uint8_t)kind;
    return request;
}

/* PlaySpeech_458760(FindSampleId_4760c0(key), 0, 0, 0). */
static void play_sample_key(Interface *interface, const char *key)
{
    SpeechRequest *request = new_speech(interface, SPEECH_SAMPLE_KEY);
    if (request != NULL) request->key = key;
}

/* PlaySpeech_458760(sample, 0, 0, 0) with a sample id. */
static void play_sample_id(Interface *interface, int sample)
{
    SpeechRequest *request = new_speech(interface, SPEECH_SAMPLE_ID);
    if (request != NULL) request->sample = sample;
}

/* PlayHouseSpeech_458840 with the S_ / O_ / H_ triple of `message`. */
static void play_house_speech(Interface *interface, GameMessage message)
{
    SpeechRequest *request = new_speech(interface, SPEECH_HOUSE);
    if (request != NULL) request->message = message;
}

/* PlayUnitResponse_4874a0(confirm): the selection is read at the call. */
static void play_unit_response(Interface *interface, const World *world, bool confirm)
{
    SpeechRequest *request = new_speech(interface, SPEECH_UNIT_RESPONSE);
    if (request == NULL) return;
    request->confirm = confirm;
    const Side *side = &world->sides[world->local_side];
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(side, i)->next) {
        if (side_object_const(side, i)->as.unit.selected != 0) request->selected[i / 8] |= (uint8_t)(1u << (i % 8));
    }
}

bool interface_said(const Interface *interface, GameMessage message)
{
    for (int i = 0; i < interface->speech_count; i++) {
        if (interface->speech[i].kind == SPEECH_HOUSE && interface->speech[i].message == message) return true;
    }
    return false;
}

int interface_response_units(const SpeechRequest *request, uint16_t *units, int capacity)
{
    int count = 0;
    for (int slot = 0; slot < SIDE_POOL_SIZE && count < capacity; slot++) {
        if (request->selected[slot / 8] & (1u << (slot % 8))) units[count++] = (uint16_t)slot;
    }
    return count;
}

/* ---- the pass ---- */

/* The state of one HandleGameLoopEvents pass (its locals, 0x42b280). */
typedef struct Pass {
    Interface *interface;
    World *world;
    const InputState *input;
    const UiResource *ui;
    Side *me;                    /* [esp + 0x1c]: GetSide_4a1250(gSideId_7941d4) */
    int local;                   /* gSideId_7941d4 */
    uint32_t radar_width;        /* gRadarBackImages_6d18d8[0]->width / height */
    uint32_t radar_height;
    int32_t radar_off_x;         /* [esp + 0x30]: (width - map width) / 2 */
    int32_t radar_off_y;         /* [esp + 0x2c] */
} Pass;

/* SetPointerMode_434200: the pointer mode request (kept until changed). */
static void set_pointer_mode(Interface *interface, int mode)
{
    interface->cursor_id = mode;
}

static bool ctrl_held(const Pass *pass)
{
    return pass->input->held[KEY_CONTROL] || pass->input->ctrl;
}

static bool shift_held(const Pass *pass)
{
    return pass->input->held[KEY_SHIFT] || pass->input->shift;
}

static bool alt_held(const Pass *pass)
{
    return pass->input->held[KEY_ALT] || pass->input->alt;
}

/* g_7944d8[local * 8 + side]: the local side's attitude to `side`, 0 friendly. */
static bool hostile_to(const Pass *pass, int side)
{
    return pass->world->diplomacy[pass->local][side & 0xff] != 0;
}

/* HasBuildingOfClass_42a7f0: the side owns a building of template class +0x5c. */
static bool has_building_of_class(const World *world, int side, int class_id)
{
    const Side *owner = &world->sides[side];
    for (uint16_t i = side_first(owner, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(owner, i)->next) {
        if (world->data->templates.buildings[side_object_const(owner, i)->as.building.template_index].kind == class_id) return true;
    }
    return false;
}

/* The radar test of GameLoop and the input code (0x42bb97 .. 0x42bbbb):
   an outpost (class 1) and power +0x245b0 of 100 or more (unsigned). */
static bool radar_online(const Pass *pass)
{
    return has_building_of_class(pass->world, pass->local, BUILDING_KIND_OUTPOST)
        && (uint32_t)pass->me->power_ratio >= 100;
}

/* ButtonHit_42af20(i, mark) at the current pointer. */
static bool button_hit(Pass *pass, int button, bool mark)
{
    if (pass->ui == NULL) return false;
    if (!interface_button_hit(pass->interface, pass->ui, button, pass->input->mouse_x, pass->input->mouse_y)) return false;
    if (mark) pass->interface->button_state[button] = 2;
    return true;
}

static const MapCell *cell_at(const World *world, uint32_t x, uint32_t y)
{
    return map_cell((Map *)&world->map, (int)x, (int)y);
}

static bool cell_inside(const World *world, uint32_t x, uint32_t y)
{
    return x < (uint32_t)world->map.width && y < (uint32_t)world->map.height;
}

/* UnitAtPoint_4a1e70(px, py, &side, &slot, skip): the unit on the cell
   under the map pixel, or NULL; *side receives the cell's side. */
static GameObject *unit_at_point(Pass *pass, uint32_t px, uint32_t py, bool skip_cloaked, int *side)
{
    return combat_unit_on_tile(pass->world, (int)px, (int)py, skip_cloaked, side);
}

/* BuildingOnCell_4a2240(cx, cy, &building, &side, &slot). */
static GameObject *building_at_cell(Pass *pass, uint32_t cx, uint32_t cy, int *side)
{
    if (!cell_inside(pass->world, cx, cy)) return NULL;
    return building_on_cell(pass->world, (int)cx, (int)cy, side);
}

static const BuildingTemplate *building_template(const World *world, const GameObject *building)
{
    return &world->data->templates.buildings[building->as.building.template_index];
}

static const UnitTemplate *unit_template(const World *world, const GameObject *unit)
{
    return &world->data->templates.units[unit->as.unit.template_index];
}

/* MoreThanOnePrimaryCapable_42b1d0(type): the local side owns more than
   one building of the type's group (+0x245c1) and its class is one of
   2, 7, 8, 9, 11, 12, 13, 17, 18, 19 (the tables at 0x42b228 / 0x42b23c). */
static bool more_than_one_primary_capable(const World *world, const BuildingTemplate *template)
{
    if (world->sides[world->local_side].buildings_of_type[template->type_id] <= 1) return false;
    switch (template->kind) {
    case 2: case 7: case 8: case 9: case 11: case 12: case 13: case 17: case 18: case 19:
        return true;
    default:
        return false;
    }
}

/* An entry of an icon list (+0x260bc / +0x261b4, 60 entries, -1 empty);
   past the list's end the original reads the next fields of the side
   record, which the port reads as empty (docs/KNOWN-DIFFERENCES.md). */
static int icon_entry(const uint8_t *icons, uint32_t index)
{
    if (index >= ICON_LIST_SIZE) return -1;
    return icons[index] == 0xff ? -1 : icons[index];
}

/* ---- 0x42b280 .. 0x42bc1b: the pointer mode ---- */

/* 0x42b3f8 .. 0x42b594: units selected, a usable unit under the pointer. */
static int mode_over_unit(Pass *pass, GameObject *unit, int side, uint32_t cx, uint32_t cy, uint32_t cell_flags)
{
    World *world = pass->world;
    bool ctrl = ctrl_held(pass);
    if (unit->as.unit.selected != 0 && side == pass->local && !ctrl) {
        if (shift_held(pass)) return CURSOR_SELECT;
        switch (unit_template(world, unit)->special_kind) {
        case KIND_MCV: return building_mcv_area_free(world, (int)cx, (int)cy) ? CURSOR_DEPLOY : CURSOR_NO_DEPLOY;
        case KIND_DEVASTATOR: return CURSOR_DEPLOY;
        case KIND_THUMPER: return (cell_flags & 0x10000u) ? CURSOR_DEPLOY : CURSOR_NO_DEPLOY;
        case KIND_SABOTEUR: return unit->as.unit.cargo >= 0xa0 ? CURSOR_DEPLOY : CURSOR_NO_DEPLOY;
        default: return CURSOR_ARROW;
        }
    }
    if (!hostile_to(pass, side) && !ctrl) return CURSOR_SELECT;    /* 0x42b50e: friendly unit */
    if (alt_held(pass) && unit_template(world, unit)->infantry != 0 && side != pass->local) {
        if (selection_any_unit_with_template35(world) && (cell_flags & 0x2000u)) return CURSOR_MOVE;
        return selection_any_unit_armed(world) ? CURSOR_ATTACK : CURSOR_NO_ACTION;
    }
    return selection_any_other_unit_armed(world, unit) ? CURSOR_ATTACK : CURSOR_NO_ACTION;
}

/* 0x42b594 .. 0x42b72e: units selected, a building on the cell. */
static int mode_over_building(Pass *pass, GameObject *building, int side, uint32_t cell_flags)
{
    World *world = pass->world;
    int class_id = building_template(world, building)->kind;
    if (side == pass->local && !ctrl_held(pass)) {
        if (class_id == BUILDING_KIND_REPAIR_PAD && selection_any_unit_not_infantry(world)) return CURSOR_ENTER;
        if (selection_all_units_of_class(world, KIND_HARVESTER) && class_id == BUILDING_KIND_REFINERY) return CURSOR_ENTER;
        if (!(cell_flags & 0x400u)) return CURSOR_SELECT;
        return class_id == BUILDING_KIND_TURRET ? CURSOR_SELECT : CURSOR_NO_ACTION;
    }
    if (!hostile_to(pass, side) && !ctrl_held(pass)) {
        if (!(cell_flags & 0x400u)) return CURSOR_SELECT;
        return class_id == BUILDING_KIND_TURRET ? CURSOR_SELECT : CURSOR_NO_ACTION;
    }
    if (selection_any_unit_armed(world)) return CURSOR_ATTACK;
    if (selection_any_unit_of_class(world, KIND_SABOTEUR)) {
        if (side == pass->local || !(building->as.building.flags & 0x200u)) return CURSOR_NO_ACTION;
        return CURSOR_SABOTAGE;
    }
    if (!selection_any_unit_of_class(world, KIND_ENGINEER)) return CURSOR_NO_ACTION;
    if (side == pass->local || !(building->as.building.flags & 0x400u)) return CURSOR_NO_ACTION;
    return CURSOR_ENTER;
}

int interface_ground_cursor(const Interface *interface, const World *world, uint32_t cell_flags, bool ctrl)
{
    (void)interface;
    if (ctrl && selection_any_unit_armed(world)) return CURSOR_ATTACK;    /* 0x42b72e */
    if (cell_flags & 0x2000u) {
        if (!(cell_flags & 0x4000u)) return CURSOR_NO_ACTION;
        if ((cell_flags & 0x700000u) && selection_all_units_of_class(world, KIND_HARVESTER)) return CURSOR_ATTACK;
        return CURSOR_MOVE;
    }
    if ((cell_flags & 0x4000u) && selection_any_infantry(world)) return CURSOR_INFANTRY_MOVE;    /* 0x42b778 */
    return CURSOR_NO_ACTION;
}

/* 0x42b794 .. 0x42b9fd: no unit selected. */
static int mode_without_units(Pass *pass, uint32_t cx, uint32_t cy, uint32_t cell_flags)
{
    World *world = pass->world;
    int side;
    GameObject *turret = selection_building_with_turret(world);
    if (turret != NULL) {
        if (!(cell_flags & 0x3f8u)) return CURSOR_ARROW;
        side = (int)(cell_flags & 7u);
        if (!hostile_to(pass, side) && !ctrl_held(pass)) {
            if (!(cell_flags & 0x400u)) return CURSOR_SELECT;
            GameObject *building = building_at_cell(pass, cx, cy, &side);
            if (building == NULL || building_template(world, building)->kind != BUILDING_KIND_TURRET) return CURSOR_ARROW;
            return CURSOR_SELECT;
        }
        GameObject *building = building_at_cell(pass, cx, cy, &side);
        if (building != NULL) {
            if (building->as.building.selected != 0 && side == pass->local) return CURSOR_ARROW;
            int target_x, target_y;
            return building_can_attack_building(world, turret, &building->as.building, &target_x, &target_y) ? CURSOR_ATTACK : CURSOR_ARROW;
        }
        return building_can_attack_tile(world, turret, (int)cx, (int)cy, false) ? CURSOR_ATTACK : CURSOR_ARROW;
    }
    if (selection_any_building(world)) {
        if (!(cell_flags & 0x3f8u)) return CURSOR_ARROW;
        GameObject *building = building_at_cell(pass, cx, cy, &side);
        if (building == NULL) return CURSOR_SELECT;
        const BuildingTemplate *template = building_template(world, building);
        if (building->as.building.selected != 0 && side == pass->local) {
            if (!more_than_one_primary_capable(world, template)) return CURSOR_ARROW;
            return (building->as.building.flags & 0x80u) ? CURSOR_ARROW : CURSOR_DEPLOY;
        }
        if (!(cell_flags & 0x400u)) return CURSOR_SELECT;
        return template->kind == BUILDING_KIND_TURRET ? CURSOR_SELECT : CURSOR_ARROW;
    }
    /* 0x42b953: nothing selected */
    if (!(cell_flags & 0x3f8u)) return CURSOR_ARROW;
    if (cell_flags & 0x400u) {
        GameObject *building = building_at_cell(pass, cx, cy, &side);
        if (building == NULL || building_template(world, building)->kind != BUILDING_KIND_TURRET) return CURSOR_ARROW;
        return CURSOR_SELECT;
    }
    side = (int)(cell_flags & 7u);
    if (side == pass->local || !(cell_flags & 0x3e8u)) return CURSOR_SELECT;
    /* quirk: the cell's top-left pixel, not the pointer */
    return unit_at_point(pass, cx << 5, cy << 5, true, &side) != NULL ? CURSOR_SELECT : CURSOR_ARROW;
}

/* 0x42b9fd .. 0x42bb5c: command modes 2 .. 5 over the map view. Modes 2
   and 3 set the pointer twice (8 then 0xb, 7 then 0xa); -1 leaves the
   first setting. */
static int mode_in_command(Pass *pass, uint32_t cx, uint32_t cy)
{
    World *world = pass->world;
    Interface *interface = pass->interface;
    int side;
    if (interface->cursor_mode == CURSOR_MODE_REPAIR) {
        set_pointer_mode(interface, CURSOR_REPAIR);
        GameObject *building = building_at_cell(pass, cx, cy, &side);
        if (building != NULL) {
            if (side != pass->local) return -1;
            const BuildingTemplate *template = building_template(world, building);
            if ((uint32_t)building->as.building.hit_points >= (uint32_t)template->hit_points) return -1;
            if (!(template->initial_flags & 0x200u)) return -1;
            return CURSOR_REPAIR_OK;
        }
        GameObject *unit = unit_at_point(pass, cx << 5, cy << 5, false, &side);
        if (unit == NULL) return -1;
        if (!has_building_of_class(world, pass->local, BUILDING_KIND_REPAIR_PAD)) return -1;
        if (side != pass->local) return -1;
        const UnitTemplate *template = unit_template(world, unit);
        if ((uint32_t)unit->as.unit.hit_points >= (uint32_t)template->hit_points) return -1;
        if (template->infantry != 0) return -1;
        return CURSOR_REPAIR_OK;
    }
    if (interface->cursor_mode == CURSOR_MODE_SELL) {
        set_pointer_mode(interface, CURSOR_SELL);
        GameObject *building = building_at_cell(pass, cx, cy, &side);
        if (building == NULL || side != pass->local) return -1;
        return CURSOR_SELL_OK;
    }
    if (interface->cursor_mode == CURSOR_MODE_ORNITHOPTER) return CURSOR_ORNITHOPTER;
    if (interface->cursor_mode == CURSOR_MODE_DEATH_HAND) return CURSOR_DEATH_HAND;
    return CURSOR_ARROW;
}

/* 0x42bb5c .. 0x42bc11: the pointer outside the map view. */
static int mode_outside_view(Pass *pass)
{
    const InputState *input = pass->input;
    uint32_t mouse_x = (uint32_t)input->mouse_x, mouse_y = (uint32_t)input->mouse_y;
    if (mouse_x <= (uint32_t)(RADAR_X + pass->radar_off_x)) return CURSOR_ARROW;
    if (mouse_x >= (uint32_t)(RADAR_X - pass->radar_off_x) + pass->radar_width) return CURSOR_ARROW;
    if (mouse_y <= (uint32_t)(RADAR_Y + pass->radar_off_y)) return CURSOR_ARROW;
    if (mouse_y >= (uint32_t)(RADAR_Y - pass->radar_off_y) + pass->radar_height) return CURSOR_ARROW;
    if (pass->interface->map_toggle) return CURSOR_ARROW;
    if (!radar_online(pass)) return CURSOR_ARROW;
    /* 0x42bbc1: a cell outside the map is the fatal 'Invalid index to
       gGameMap.map (2)'; the port shows the arrow instead */
    uint32_t mx = mouse_x - (uint32_t)pass->radar_off_x - RADAR_X;
    uint32_t my = mouse_y - (uint32_t)pass->radar_off_y - RADAR_Y;
    if (!cell_inside(pass->world, mx, my)) return CURSOR_ARROW;
    return selection_any_unit(pass->world) ? CURSOR_RADAR : CURSOR_ARROW;
}

/* 0x42b280 .. 0x42bc1b: the pointer mode from what lies under the pointer;
   nothing while a box is dragged. The asserts on an odd map size and on a
   cell outside the map end the original; the port leaves the mode alone
   there (docs/KNOWN-DIFFERENCES.md). */
static void choose_pointer_mode(Pass *pass)
{
    Interface *interface = pass->interface;
    World *world = pass->world;
    const InputState *input = pass->input;
    if (interface->dragging) return;
    if (input->mouse_x >= VIEW_WIDTH || (uint32_t)input->mouse_y <= VIEW_TOP) {
        set_pointer_mode(interface, mode_outside_view(pass));
        return;
    }
    uint32_t px = (uint32_t)(interface->view.scroll_x + input->mouse_x);
    uint32_t py = (uint32_t)(interface->view.scroll_y - VIEW_TOP + input->mouse_y);
    uint32_t cx = px >> 5, cy = py >> 5;
    if (!cell_inside(world, cx, cy)) return;
    const MapCell *cell = cell_at(world, cx, cy);
    uint32_t cell_flags = cell->flags;
    bool hidden = shroud_is_hidden(cell);    /* g_4d9ce4 is 1 and never written */
    int mode;
    if (interface->cursor_mode != CURSOR_MODE_NORMAL) {
        mode = mode_in_command(pass, cx, cy);
        if (mode < 0) return;
    } else if (hidden) {
        mode = selection_any_unit(world) ? CURSOR_MOVE : CURSOR_ARROW;
    } else if (!selection_any_unit(world)) {
        mode = mode_without_units(pass, cx, cy, cell_flags);
    } else {
        int side = (int)(cell_flags & 7u);
        bool skip = side != pass->local && (cell_flags & 0x3e8u) != 0;
        GameObject *unit = unit_at_point(pass, px, py, skip, &side);
        if (unit != NULL && (unit->as.unit.flags & UNIT_HIDDEN) && hostile_to(pass, side)) unit = NULL;
        if (unit != NULL) {
            mode = mode_over_unit(pass, unit, side, cx, cy, cell_flags);
        } else {
            GameObject *building = building_at_cell(pass, cx, cy, &side);
            mode = building != NULL ? mode_over_building(pass, building, side, cell_flags)
                                    : interface_ground_cursor(interface, world, cell_flags, ctrl_held(pass));
        }
    }
    set_pointer_mode(interface, mode);
}

/* ---- 0x42bc1b .. 0x42be8d: edge scrolling ---- */

/* The horizontal step's pointer (0x42bd6f .. 0x42be83): the diagonals
   are built from the mode left by the vertical step (or by an earlier
   frame, a faithful quirk); at the map's end a vertical arrow is kept. */
static void horizontal_scroll_mode(Interface *interface, bool right, bool at_end)
{
    int mode = interface->cursor_id;
    if (!at_end) {
        if (mode == CURSOR_SCROLL_DOWN) set_pointer_mode(interface, right ? CURSOR_SCROLL_DOWN_RIGHT : CURSOR_SCROLL_DOWN_LEFT);
        else if (mode == CURSOR_SCROLL_UP) set_pointer_mode(interface, right ? CURSOR_SCROLL_UP_RIGHT : CURSOR_SCROLL_UP_LEFT);
        else set_pointer_mode(interface, right ? CURSOR_SCROLL_RIGHT : CURSOR_SCROLL_LEFT);
        return;
    }
    if (mode == CURSOR_END_DOWN) set_pointer_mode(interface, right ? CURSOR_END_DOWN_RIGHT : CURSOR_END_DOWN_LEFT);
    else if (mode == CURSOR_END_UP) set_pointer_mode(interface, right ? CURSOR_END_UP_RIGHT : CURSOR_END_UP_LEFT);
    else if (mode != CURSOR_SCROLL_UP && mode != CURSOR_SCROLL_DOWN) set_pointer_mode(interface, right ? CURSOR_END_RIGHT : CURSOR_END_LEFT);
}

/* 0x42bc1b: the arrow keys take part only while byte 0x4e6cc8 is 0; it
   is 1 in the file and never written, so they never scroll the map. */
static void edge_scroll(Pass *pass)
{
    Interface *interface = pass->interface;
    const InputState *input = pass->input;
    int32_t max_y = pass->world->map.height * 32 - VIEW_HEIGHT;
    bool pointer_free = interface->cursor_mode == CURSOR_MODE_NORMAL && !interface->dragging;
    if (input->mouse_y >= SCREEN_HEIGHT - 1) {
        int32_t y = interface->view.scroll_y + SCROLL_STEP;
        bool at_end = y > max_y;
        interface->view.scroll_y = at_end ? max_y : y;
        if (pointer_free) set_pointer_mode(interface, at_end ? CURSOR_END_DOWN : CURSOR_SCROLL_DOWN);
    } else if (input->mouse_y < 1) {
        int32_t y = interface->view.scroll_y - SCROLL_STEP;
        bool at_end = y < 0;
        interface->view.scroll_y = at_end ? 0 : y;
        if (pointer_free) set_pointer_mode(interface, at_end ? CURSOR_END_UP : CURSOR_SCROLL_UP);
    }
    bool drag = interface->dragging;
    bool right = input->mouse_x >= SCREEN_WIDTH - 1 || (input->mouse_x > VIEW_WIDTH && drag);
    if (right) {
        int32_t max_x = pass->world->map.width * 32 - VIEW_WIDTH;
        int32_t x = interface->view.scroll_x + SCROLL_STEP;
        bool at_end = x > max_x;
        interface->view.scroll_x = at_end ? max_x : x;
        if (interface->cursor_mode == CURSOR_MODE_NORMAL && !drag) horizontal_scroll_mode(interface, true, at_end);
    } else if (input->mouse_x < 1) {
        int32_t x = interface->view.scroll_x - SCROLL_STEP;
        bool at_end = x < 0;
        interface->view.scroll_x = at_end ? 0 : x;
        if (interface->cursor_mode == CURSOR_MODE_NORMAL && !drag) horizontal_scroll_mode(interface, false, at_end);
    }
}

/* 0x42be8d: on the build page the held Down key moves each icon column
   one row down while four rows from the new top still fit, else the
   held Up key each column above row 0 one up; every frame, silently. */
static void arrow_keys_scroll_sidebar(Pass *pass)
{
    Interface *interface = pass->interface;
    if (interface->sidebar_page != PAGE_BUILD) return;
    if (pass->input->held[KEY_DOWN]) {
        if ((uint32_t)(ICON_COLUMN_SIZE + interface->building_scroll) < (uint32_t)pass->me->building_icon_count) interface->building_scroll++;
        if ((uint32_t)(ICON_COLUMN_SIZE + interface->unit_scroll) < (uint32_t)pass->me->unit_icon_count) interface->unit_scroll++;
        return;
    }
    if (pass->input->held[KEY_UP]) {
        if (interface->building_scroll > 0) interface->building_scroll--;
        if (interface->unit_scroll > 0) interface->unit_scroll--;
    }
}

/* ---- 0x42bf18 .. 0x42c079: the left button held on the radar ---- */

static bool over_radar_picture(const Pass *pass, uint32_t x, uint32_t y)
{
    return x > (uint32_t)(pass->radar_off_x + RADAR_X) && x < (uint32_t)(RADAR_X - pass->radar_off_x) + pass->radar_width
        && y > (uint32_t)(pass->radar_off_y + RADAR_Y) && y < (uint32_t)(RADAR_Y - pass->radar_off_y) + pass->radar_height;
}

static void hold_on_radar(Pass *pass)
{
    Interface *interface = pass->interface;
    const InputState *input = pass->input;
    if (!input->left_held || interface->dragging || interface->map_toggle) return;
    if (!over_radar_picture(pass, (uint32_t)input->mouse_x, (uint32_t)input->mouse_y)) return;
    if (!radar_online(pass) || selection_any_unit(pass->world)) return;
    int32_t x = (input->mouse_x - pass->radar_off_x - RADAR_X) * 32 - VIEW_WIDTH / 2;
    int32_t y = (input->mouse_y - pass->radar_off_y - RADAR_Y) * 32 - VIEW_HEIGHT / 2;
    interface->view.scroll_x = x;
    interface->view.scroll_y = y;
    int32_t max_x = pass->world->map.width * 32 - VIEW_WIDTH;
    if (x > max_x) interface->view.scroll_x = max_x;
    else if (x < 0) interface->view.scroll_x = 0;
    int32_t max_y = pass->world->map.height * 32 - VIEW_HEIGHT;
    if (y > max_y) interface->view.scroll_y = max_y;
    else if (y < 0) interface->view.scroll_y = 0;
}

/* ---- the right button ---- */

/* The icon index of the starport and upgrade pages: two to a row, the
   right one from x 562 on (the split at 501 + 60 lies two pixels left of
   the second column's x 563, a faithful quirk). */
static uint32_t page_icon_index(uint32_t x, uint32_t y)
{
    uint32_t index = (y - ICON_COLUMN_Y) / ICON_PITCH * 2;
    if (x > BUILDING_COLUMN_X + ICON_WIDTH) index++;
    return index;
}

static bool in_icon_grid(uint32_t x, uint32_t y)
{
    return x > BUILDING_COLUMN_X && x < UNIT_COLUMN_X + ICON_WIDTH
        && y > ICON_COLUMN_Y && y < ICON_PITCH * ICON_COLUMN_SIZE + ICON_COLUMN_Y;
}

/* The right press's deselection over the map view or the radar frame (0x42e497 .. 0x42e4ed). */
static void right_press_elsewhere(Pass *pass)
{
    uint32_t x = (uint32_t)pass->input->mouse_x, y = (uint32_t)pass->input->mouse_y;
    bool in_view = (int32_t)x < VIEW_WIDTH && y > VIEW_TOP;
    bool in_radar = x > RADAR_X && x < RADAR_X + pass->radar_width && y > RADAR_Y && y < pass->radar_height + RADAR_Y;
    if (in_view || in_radar) selection_clear_all(pass->world);
}

/* 0x42e323 .. 0x42e481: the scroll buttons page a column by four with the
   right button. Down needs an icon below the shown ones and moves four
   when four more follow, else to count - 1 (quirk, GameLoop clamps it);
   up moves four, or back to the top. */
static const char *page_column(int *scroll, bool down, uint32_t count)
{
    if (down) {
        if ((uint32_t)(ICON_COLUMN_SIZE + *scroll) >= count) return "S_ENDSCROLL";
        if (count - ICON_COLUMN_SIZE - (uint32_t)*scroll >= ICON_COLUMN_SIZE) *scroll += ICON_COLUMN_SIZE;
        else *scroll = (int)count - 1;
        return "S_ICONSCROLL";
    }
    if (*scroll <= 0) return "S_ENDSCROLL";
    if ((uint32_t)*scroll >= ICON_COLUMN_SIZE) *scroll -= ICON_COLUMN_SIZE;
    else *scroll = 0;
    return "S_ICONSCROLL";
}

/* 0x42e1e1 .. 0x42e500: a right press on the build page. */
static void right_press_build_page(Pass *pass)
{
    Interface *interface = pass->interface;
    World *world = pass->world;
    uint32_t x = (uint32_t)pass->input->mouse_x, y = (uint32_t)pass->input->mouse_y;
    bool rows = y > ICON_COLUMN_Y && y < ICON_PITCH * ICON_COLUMN_SIZE + ICON_COLUMN_Y;
    if (rows && x > BUILDING_COLUMN_X && x < BUILDING_COLUMN_X + ICON_WIDTH) {
        /* 'Miscalculation in UI' cannot fire inside these rows */
        uint32_t row = (y - ICON_COLUMN_Y) / ICON_PITCH;
        int type = icon_entry(pass->me->building_icons, row + (uint32_t)interface->building_scroll);
        if (type >= 0) generate_build_building_cancel_order(world, pass->local, (uint32_t)type);    /* the icon's template */
        return;
    }
    if (rows && x > UNIT_COLUMN_X && x < UNIT_COLUMN_X + ICON_WIDTH) {
        uint32_t row = (y - ICON_COLUMN_Y) / ICON_PITCH;
        int type = icon_entry(pass->me->unit_icons, row + (uint32_t)interface->unit_scroll);
        if (type < 0) return;
        int class_id = world->data->templates.units[type].special_kind;
        if (class_id == KIND_ORNITHOPTER || class_id == KIND_DEATH_HAND || class_id == KIND_SABOTEUR || class_id == KIND_FREMEN) return;
        generate_build_unit_cancel_order(world, pass->local, (uint32_t)type);
        return;
    }
    const char *sound;
    if (button_hit(pass, UI_BUTTON_SCROLL_BUILDINGS_DOWN, true)) {
        sound = page_column(&interface->building_scroll, true, (uint32_t)pass->me->building_icon_count);
    } else if (button_hit(pass, UI_BUTTON_SCROLL_BUILDINGS_UP, true)) {
        sound = page_column(&interface->building_scroll, false, 0);
    } else if (button_hit(pass, UI_BUTTON_SCROLL_UNITS_DOWN, true)) {
        sound = page_column(&interface->unit_scroll, true, (uint32_t)pass->me->unit_icon_count);
    } else if (button_hit(pass, UI_BUTTON_SCROLL_UNITS_UP, true)) {
        sound = page_column(&interface->unit_scroll, false, 0);
    } else {
        right_press_elsewhere(pass);
        return;
    }
    play_sample_key(interface, sound);
}

/* 0x42c07d .. 0x42c171, 0x42e11d .. 0x42e1e1: a right press ends the
   command mode and a box drag, then acts by page. */
static void right_press(Pass *pass)
{
    Interface *interface = pass->interface;
    World *world = pass->world;
    if (!pass->input->right_pressed) return;
    interface->cursor_mode = CURSOR_MODE_NORMAL;
    interface->dragging = false;
    uint32_t x = (uint32_t)pass->input->mouse_x, y = (uint32_t)pass->input->mouse_y;
    if (interface->sidebar_page == PAGE_STARPORT) {
        if (!in_icon_grid(x, y)) {
            selection_clear_all(world);
            return;
        }
        if (pass->me->starport_order_pending) return;    /* +0x262a5 */
        int type = pass->me->starport_offers[page_icon_index(x, y)];
        /* an empty slot (-1) passes the 'Invalid unitType' test and is sent
           as 255, which the handler uses far outside the side's arrays; the
           port sends nothing (docs/KNOWN-DIFFERENCES.md) */
        if (type == 0xff) return;
        generate_starport_unpick_order(world, pass->local, (uint32_t)type);
        return;
    }
    if (interface->sidebar_page != PAGE_UPGRADE) {
        right_press_build_page(pass);
        return;
    }
    if (!in_icon_grid(x, y)) {
        selection_clear_all(world);
        return;
    }
    /* 0x42e1a4: the slot's template, -1 for an empty slot too (quirk:
       queued as 255, which matches no upgrade) */
    int template_index = pass->me->starport_upgrades[page_icon_index(x, y)];
    generate_upgrade_cancel_order(world, pass->local, (uint32_t)template_index);
}

/* ---- 0x42c175 .. 0x42c384: the right release, the left press, the command buttons ---- */

static void right_release(Pass *pass)
{
    if (!pass->input->right_released) return;
    for (int b = UI_BUTTON_SCROLL_BUILDINGS_UP; b <= UI_BUTTON_SCROLL_UNITS_DOWN; b++) {
        if (pass->interface->button_state[b] == 2) pass->interface->button_state[b] = 1;
    }
}

/* Button 7 and the G key: guard with an armed unit selected. */
static void guard_selection(Pass *pass)
{
    if (!selection_any_unit_armed(pass->world)) return;
    generate_unit_guard_order(pass->world, pass->local);
    play_house_speech(pass->interface, MESSAGE_GUARDING);
}

/* Button 8 and the R key: retreat to the base centre (GetBaseCentre_457310). */
static void retreat_selection(Pass *pass)
{
    int x, y;
    if (!selection_any_unit(pass->world)) return;
    if (!building_retreat_point(pass->world, pass->me, &x, &y)) return;
    generate_unit_retreat_order(pass->world, pass->local, (uint32_t)x, (uint32_t)y);
    play_house_speech(pass->interface, MESSAGE_RETREAT);
}

/* 0x42c1fb .. 0x42c384: the first command button hit. */
static void press_command_buttons(Pass *pass)
{
    Interface *interface = pass->interface;
    if (button_hit(pass, UI_BUTTON_REPAIR, true)) {
        interface->cursor_mode = interface->cursor_mode != CURSOR_MODE_REPAIR ? CURSOR_MODE_REPAIR : CURSOR_MODE_NORMAL;
        play_sample_key(interface, "BUTTON");
    } else if (button_hit(pass, UI_BUTTON_SELL, true)) {
        interface->cursor_mode = interface->cursor_mode != CURSOR_MODE_SELL ? CURSOR_MODE_SELL : CURSOR_MODE_NORMAL;
        play_sample_key(interface, "BUTTON");
    } else if (pass->world->game_type != GAME_CAMPAIGN && button_hit(pass, UI_BUTTON_MAP, true)) {
        /* byte 0x4e6cc8, which would allow it in the campaign, is never 0 */
        interface->map_toggle = !interface->map_toggle;
    } else if (button_hit(pass, UI_BUTTON_GUARD, true)) {
        guard_selection(pass);
    } else if (button_hit(pass, UI_BUTTON_RETREAT, true)) {
        retreat_selection(pass);
    } else {
        button_hit(pass, UI_BUTTON_OPTIONS, true);    /* the press clears g_790068 */
    }
}

static void set_buttons(Interface *interface, const int *buttons, int count, uint8_t state)
{
    for (int i = 0; i < count; i++) interface->button_state[buttons[i]] = state;
}

static const int SCROLL_BUTTONS[4] = {
    UI_BUTTON_SCROLL_BUILDINGS_DOWN, UI_BUTTON_SCROLL_BUILDINGS_UP, UI_BUTTON_SCROLL_UNITS_DOWN, UI_BUTTON_SCROLL_UNITS_UP
};

/* HasStarportOrder_42b250: a non-zero ordered count (+0x24268). */
static bool has_starport_order(const Side *side)
{
    for (int i = 0; i < MAX_UNIT_TEMPLATES; i++) {
        if (side->starport_ordered[i] != 0) return true;
    }
    return false;
}

/* The left button scrolls a column by one icon (0x42c39f .. 0x42c46e). */
static const char *scroll_column(int *scroll, bool down, uint32_t count)
{
    if (down) {
        if ((uint32_t)(ICON_COLUMN_SIZE + *scroll) >= count) return "S_ENDSCROLL";
        (*scroll)++;
        return "S_ICONSCROLL";
    }
    if (*scroll <= 0) return "S_ENDSCROLL";
    (*scroll)--;
    return "S_ICONSCROLL";
}

/* 0x42c384 .. 0x42c51f: the build page's buttons. */
static void press_build_page_buttons(Pass *pass)
{
    Interface *interface = pass->interface;
    const char *sound = NULL;
    if (button_hit(pass, UI_BUTTON_SCROLL_BUILDINGS_DOWN, true)) {
        sound = scroll_column(&interface->building_scroll, true, (uint32_t)pass->me->building_icon_count);
    } else if (button_hit(pass, UI_BUTTON_SCROLL_BUILDINGS_UP, true)) {
        sound = scroll_column(&interface->building_scroll, false, 0);
    } else if (button_hit(pass, UI_BUTTON_SCROLL_UNITS_DOWN, true)) {
        sound = scroll_column(&interface->unit_scroll, true, (uint32_t)pass->me->unit_icon_count);
    } else if (button_hit(pass, UI_BUTTON_SCROLL_UNITS_UP, true)) {
        sound = scroll_column(&interface->unit_scroll, false, 0);
    } else if (button_hit(pass, UI_BUTTON_PAGE_BUILD, true)) {
        /* record 9, the upgrade tab */
        interface->sidebar_page = PAGE_UPGRADE;
        set_buttons(interface, SCROLL_BUTTONS, 4, 0);
        interface->button_state[UI_BUTTON_PAGE_BUILD] = 0;
        interface->button_state[UI_BUTTON_PAGE_UPGRADE] = 1;
    } else if (button_hit(pass, UI_BUTTON_PAGE_STARPORT, true)) {
        interface->sidebar_page = PAGE_STARPORT;
        set_buttons(interface, SCROLL_BUTTONS, 4, 0);
        interface->button_state[UI_BUTTON_PAGE_STARPORT] = 0;
        interface->button_state[UI_BUTTON_STARPORT_CANCEL] = 1;
        interface->button_state[UI_BUTTON_STARPORT_ORDER] = 1;
    }
    if (sound != NULL) play_sample_key(interface, sound);
}

/* 0x42c51f .. 0x42c6ba: the starport page's buttons. */
static void press_starport_page_buttons(Pass *pass)
{
    Interface *interface = pass->interface;
    World *world = pass->world;
    if (button_hit(pass, UI_BUTTON_STARPORT_ORDER, true)) {
        interface->sidebar_page = PAGE_BUILD;
        set_buttons(interface, SCROLL_BUTTONS, 4, 1);
        interface->button_state[UI_BUTTON_STARPORT_CANCEL] = 0;
        interface->button_state[UI_BUTTON_STARPORT_ORDER] = 0;
        if (!has_starport_order(pass->me)) return;
        generate_starport_purchase_order(world, pass->local);
        play_house_speech(interface, MESSAGE_PORT_ORDER);
        return;
    }
    if (button_hit(pass, UI_BUTTON_STARPORT_CANCEL, true)) {
        interface->sidebar_page = PAGE_BUILD;
        set_buttons(interface, SCROLL_BUTTONS, 4, 1);
        interface->button_state[UI_BUTTON_PAGE_STARPORT] = 1;
        interface->button_state[UI_BUTTON_STARPORT_CANCEL] = 0;
        interface->button_state[UI_BUTTON_STARPORT_ORDER] = 0;
    } else if (button_hit(pass, UI_BUTTON_PAGE_BUILD, true)) {
        interface->sidebar_page = PAGE_UPGRADE;
        interface->button_state[UI_BUTTON_PAGE_BUILD] = 0;
        interface->button_state[UI_BUTTON_PAGE_UPGRADE] = 1;
        interface->button_state[UI_BUTTON_STARPORT_CANCEL] = 0;
        interface->button_state[UI_BUTTON_STARPORT_ORDER] = 0;
        interface->button_state[UI_BUTTON_PAGE_STARPORT] = 1;
    } else {
        return;
    }
    if (!has_starport_order(pass->me)) return;
    generate_starport_cancel_order(world, pass->local);
    play_house_speech(interface, MESSAGE_CANCELLED);
}

/* 0x42c6ba .. 0x42c742: the upgrade page's buttons. */
static void press_upgrade_page_buttons(Pass *pass)
{
    Interface *interface = pass->interface;
    if (button_hit(pass, UI_BUTTON_PAGE_UPGRADE, true)) {
        interface->sidebar_page = PAGE_BUILD;
        set_buttons(interface, SCROLL_BUTTONS, 4, 1);
        interface->button_state[UI_BUTTON_PAGE_BUILD] = 1;
        interface->button_state[UI_BUTTON_PAGE_UPGRADE] = 0;
    } else if (button_hit(pass, UI_BUTTON_PAGE_STARPORT, true)) {
        interface->sidebar_page = PAGE_STARPORT;
        interface->button_state[UI_BUTTON_PAGE_STARPORT] = 0;
        interface->button_state[UI_BUTTON_STARPORT_CANCEL] = 1;
        interface->button_state[UI_BUTTON_STARPORT_ORDER] = 1;
        interface->button_state[UI_BUTTON_PAGE_BUILD] = 1;
        interface->button_state[UI_BUTTON_PAGE_UPGRADE] = 0;
    }
}

/* 0x42c19d .. 0x42c742: the left press. A press in the map view (at the
   press position) starts a box drag, any other ends one; then the command
   buttons and the page's buttons at the current pointer. */
static void left_press(Pass *pass)
{
    Interface *interface = pass->interface;
    const InputState *input = pass->input;
    if (!input->left_pressed) return;
    if (input->left_press_x < VIEW_WIDTH && (uint32_t)input->left_press_y > VIEW_TOP) {
        interface->dragging = true;
        interface->drag_x = interface->view.scroll_x + input->left_press_x;
        interface->drag_y = interface->view.scroll_y - VIEW_TOP + input->left_press_y;
    } else {
        interface->dragging = false;
    }
    press_command_buttons(pass);
    switch (interface->sidebar_page) {
    case PAGE_BUILD: press_build_page_buttons(pass); break;
    case PAGE_STARPORT: press_starport_page_buttons(pass); break;
    case PAGE_UPGRADE: press_upgrade_page_buttons(pass); break;
    default: break;
    }
}

/* ---- 0x42c742 .. 0x42d903: the left release ---- */

/* 0x42c8a2 .. 0x42cb6b: a release on the icons (release position). */
static void release_on_icons(Pass *pass, uint32_t x, uint32_t y)
{
    Interface *interface = pass->interface;
    World *world = pass->world;
    Side *me = pass->me;
    if (interface->sidebar_page == PAGE_UPGRADE) {
        int template_index = me->starport_upgrades[page_icon_index(x, y)];
        if (template_index == 0xff) return;
        /* 0x42c911: the order carries the slot template's group (+0x88) */
        int group = world->data->templates.buildings[template_index].type_id;
        if (!production_can_upgrade(world, me, group)) return;
        generate_upgrade_pick_order(world, pass->local, (uint32_t)group);
        return;
    }
    if (interface->sidebar_page == PAGE_STARPORT) {
        if (me->starport_order_pending) return;
        int type = me->starport_offers[page_icon_index(x, y)];
        /* no test for an empty slot in the original (sent as 255, used far
           outside the arrays); the port sends nothing for it */
        if (type == 0xff) return;
        generate_starport_pick_order(world, pass->local, (uint32_t)type);
        return;
    }
    uint32_t row = (y - ICON_COLUMN_Y) / ICON_PITCH;
    if (x < BUILDING_COLUMN_X + ICON_WIDTH) {
        const ProductionRecord *record = &me->building_build;
        if (record->type >= 0 && (uint16_t)record->progress >= PROGRESS_COMPLETE) {
            if (record->placement_pending == 0) interface->cursor_mode = CURSOR_MODE_PLACE;
            return;
        }
        int type = icon_entry(me->building_icons, row + (uint32_t)interface->building_scroll);
        if (type >= 0) generate_build_building_pick_order(world, pass->local, (uint32_t)type);    /* the icon's template (0x42ca45) */
        return;
    }
    int type = icon_entry(me->unit_icons, row + (uint32_t)interface->unit_scroll);
    if (type < 0) return;
    int class_id = world->data->templates.units[type].special_kind;
    if (class_id != KIND_ORNITHOPTER && class_id != KIND_DEATH_HAND && class_id != KIND_SABOTEUR && class_id != KIND_FREMEN) {
        generate_build_unit_pick_order(world, pass->local, (uint32_t)type);
        return;
    }
    bool found = false;
    for (int i = 0; i < UNIT_QUEUE_SLOTS; i++) {
        ProductionRecord *entry = &me->unit_queue[i];
        if (entry->type != type || (uint16_t)entry->progress != PROGRESS_COMPLETE || entry->launched != 0) continue;
        found = true;
        if (class_id == KIND_SABOTEUR || class_id == KIND_FREMEN) entry->launched = 1;
    }
    if (!found) return;
    if (class_id == KIND_ORNITHOPTER) interface->cursor_mode = CURSOR_MODE_ORNITHOPTER;
    else if (class_id == KIND_DEATH_HAND) interface->cursor_mode = CURSOR_MODE_DEATH_HAND;
    else generate_special_weapon_order(world, pass->local, (uint32_t)class_id, 0, 0);
}

static bool in_view_at(uint32_t x, uint32_t y)
{
    return (int32_t)x < VIEW_WIDTH && y > VIEW_TOP;
}

/* 0x42cd0e .. 0x42ceb6: command mode 2 at the current pointer. */
static void release_repair(Pass *pass)
{
    World *world = pass->world;
    const InputState *input = pass->input;
    int32_t px = pass->interface->view.scroll_x + input->mouse_x;
    uint32_t py = (uint32_t)(pass->interface->view.scroll_y - VIEW_TOP + input->mouse_y);
    int side;
    GameObject *building = building_at_cell(pass, (uint32_t)(px / 32), py >> 5, &side);
    if (building != NULL) {
        if (side != pass->local) return;
        const BuildingTemplate *template = building_template(world, building);
        if (!(template->initial_flags & 0x200u)) return;
        if (building->as.building.hit_points >= template->hit_points) return;
        generate_toggle_repair_order(world, side, building->index);
        return;
    }
    GameObject *unit = unit_at_point(pass, (uint32_t)px, py, false, &side);
    if (unit == NULL) return;
    if (!has_building_of_class(world, pass->local, BUILDING_KIND_REPAIR_PAD)) return;
    if (side != pass->local) return;
    const UnitTemplate *template = unit_template(world, unit);
    if ((uint32_t)unit->as.unit.hit_points >= (uint32_t)template->hit_points) return;
    if (template->infantry != 0) return;
    /* 0x42ce5f: the unit's order voice, template +0x80 [house * 3 + ticks % 3] */
    unsigned house = world->sides[pass->local].house;
    if (house < 3) play_sample_id(pass->interface, template->confirm_voice[house * 3 + world->ticks % 3]);
    selection_flash_unit(unit);
    generate_one_unit_repair_order(world, side, unit->index);
}

/* 0x42cfd1 .. 0x42d111: modes 4 and 5, the side power's target. */
static void release_special_target(Pass *pass, int class_id)
{
    const InputState *input = pass->input;
    uint32_t px = (uint32_t)(pass->interface->view.scroll_x + input->mouse_x);
    uint32_t py = (uint32_t)(pass->interface->view.scroll_y - VIEW_TOP + input->mouse_y);
    bool marked = false;
    for (int i = 0; i < UNIT_QUEUE_SLOTS; i++) {
        ProductionRecord *entry = &pass->me->unit_queue[i];
        if (entry->type < 0 || pass->world->data->templates.units[entry->type].special_kind != class_id) continue;
        if ((uint16_t)entry->progress != PROGRESS_COMPLETE || entry->launched != 0) continue;
        marked = true;
        entry->launched = 1;
    }
    if (marked) generate_special_weapon_order(pass->world, pass->local, (uint32_t)class_id, px >> 5, py >> 5);
    pass->interface->cursor_mode = CURSOR_MODE_NORMAL;
}

/* 0x42d2e3 .. 0x42d3d3: a click on an own unit without Ctrl. */
static void click_own_unit(Pass *pass, GameObject *unit, int owner, uint32_t cx, uint32_t cy)
{
    World *world = pass->world;
    uint16_t slot = unit->index;
    if (shift_held(pass)) {
        selection_select_unit(world, owner, slot, true);
        play_unit_response(pass->interface, world, false);
        return;
    }
    if (unit->as.unit.selected == 0) {
        selection_select_unit(world, owner, slot, false);
        play_unit_response(pass->interface, world, false);
        return;
    }
    switch (unit_template(world, unit)->special_kind) {
    case KIND_MCV:
        if (building_mcv_area_free(world, (int)(cx & 0xff), (int)(cy & 0xff))) generate_unit_special_action_order(world, owner, slot);
        else play_house_speech(pass->interface, MESSAGE_CANT_DEPLOY);
        return;
    case KIND_DEVASTATOR:
        if (unit->as.unit.state == UNIT_STATE_SELF_DESTRUCT) return;    /* countdown running (state 0x1f) */
        generate_unit_special_action_order(world, owner, slot);
        play_unit_response(pass->interface, world, false);
        return;
    case KIND_THUMPER:
        if (!(cell_at(world, cx & 0xff, cy & 0xff)->flags & 0x10000u)) break;
        generate_unit_special_action_order(world, owner, slot);
        play_unit_response(pass->interface, world, false);
        return;
    case KIND_SABOTEUR:
        if (unit->as.unit.cargo < 0xa0) break;
        generate_unit_special_action_order(world, owner, slot);
        play_unit_response(pass->interface, world, false);
        return;
    default:
        break;
    }
    /* L_42d3a5 / L_42d3bc */
    selection_select_unit(world, owner, slot, false);
    play_unit_response(pass->interface, world, false);
}

/* 0x42d3d3 .. 0x42d520: another side's unit, or any unit with Ctrl. */
static void click_other_unit(Pass *pass, GameObject *unit, int owner, uint32_t cx, uint32_t cy, uint32_t cell_flags)
{
    World *world = pass->world;
    uint16_t slot = unit->index;
    if (!hostile_to(pass, owner) && !ctrl_held(pass)) {
        selection_select_unit(world, owner, slot, false);    /* no voice */
        return;
    }
    if (selection_any_unit(world)) {
        selection_flash_unit(unit);
        if (alt_held(pass) && unit_template(world, unit)->infantry != 0 && owner != pass->local
            && selection_any_unit_with_template35(world) && (cell_flags & 0x2000u)) {
            generate_unit_move_order(world, pass->local, cx, cy);
        } else {
            generate_unit_attack_unit_order(world, pass->local, owner, slot);
        }
        play_unit_response(pass->interface, world, true);
        return;
    }
    GameObject *turret = selection_building_with_turret(world);
    if (turret != NULL && building_can_attack_tile(world, turret, (int)(cx & 0xff), (int)(cy & 0xff), false)) {
        selection_flash_unit(unit);
        generate_building_attack_unit_order(world, pass->local, owner, slot);
        return;
    }
    selection_select_unit(world, owner, slot, false);
}

/* 0x42d520 .. 0x42d6ad: an own building without Ctrl. */
static void click_own_building(Pass *pass, GameObject *building)
{
    World *world = pass->world;
    const BuildingTemplate *template = building_template(world, building);
    uint16_t slot = building->index;
    if (selection_all_units_of_class(world, KIND_HARVESTER) && template->kind == BUILDING_KIND_REFINERY) {
        generate_harvester_refinery_order(world, pass->local, slot);
        play_unit_response(pass->interface, world, true);
        selection_flash_building(building);
        return;
    }
    if (selection_any_unit(world) && template->kind == BUILDING_KIND_REPAIR_PAD && selection_any_unit_not_infantry(world)) {
        generate_unit_repair_order(world, pass->local, slot);
        play_unit_response(pass->interface, world, true);
        selection_flash_building(building);
        return;
    }
    if (!(template->initial_flags & 0x200u)) return;
    if (building->as.building.selected == 0) {
        selection_select_building(world, pass->local, slot);
        return;
    }
    if (!more_than_one_primary_capable(world, template)) return;
    if (building->as.building.flags & 0x80u) return;
    generate_set_primary_order(world, pass->local);
    play_house_speech(pass->interface, MESSAGE_PRIMARY);
}

/* 0x42d6ad .. 0x42d894: another side's building, or any with Ctrl. */
static void click_other_building(Pass *pass, GameObject *building, int owner)
{
    World *world = pass->world;
    const BuildingTemplate *template = building_template(world, building);
    uint16_t slot = building->index;
    bool real = (template->initial_flags & 0x200u) != 0;
    if (!hostile_to(pass, owner) && !ctrl_held(pass)) {
        if (real) selection_select_building(world, owner, slot);
        return;
    }
    GameObject *turret = selection_building_with_turret(world);
    if (turret != NULL) {
        int target_x, target_y;
        if (building_can_attack_building(world, turret, &building->as.building, &target_x, &target_y)) {
            selection_flash_building(building);
            generate_building_attack_building_order(world, pass->local, owner, slot);
            return;
        }
        if (real) selection_select_building(world, owner, slot);
        return;
    }
    if (!selection_any_unit(world)) {
        if (real) selection_select_building(world, owner, slot);
        return;
    }
    if (owner == pass->local && !selection_any_unit_armed(world)) return;
    uint32_t flags = building->as.building.flags;
    if (selection_all_units_of_class(world, KIND_SABOTEUR) && !(flags & 0x200u)) return;
    if (!selection_all_units_of_class(world, KIND_SABOTEUR) && selection_all_units_of_class(world, KIND_ENGINEER) && !(flags & 0x400u)) return;
    selection_flash_building(building);
    generate_unit_attack_building_order(world, pass->local, owner, slot);
    play_unit_response(pass->interface, world, true);
}

/* L_42d8d6 .. L_42d8f9: the move order to the cell, the click puff and the
   order voice. */
static void move_to_cell(Pass *pass, uint32_t cx, uint32_t cy, uint32_t px, uint32_t py)
{
    generate_unit_move_order(pass->world, pass->local, cx, cy);
    interface_add_move_marker(pass->interface, pass->world, (int)px, (int)py);
    play_unit_response(pass->interface, pass->world, true);
}

/* 0x42d120 .. 0x42d903: a plain click at the current pointer. */
static void release_plain_click(Pass *pass)
{
    World *world = pass->world;
    const InputState *input = pass->input;
    uint32_t px = (uint32_t)(pass->interface->view.scroll_x + input->mouse_x);
    uint32_t py = (uint32_t)(pass->interface->view.scroll_y - VIEW_TOP + input->mouse_y);
    uint32_t cx = px >> 5, cy = py >> 5;
    if (!cell_inside(world, cx, cy)) return;
    const MapCell *cell = cell_at(world, cx, cy);
    uint32_t cell_flags = cell->flags;
    if (shroud_is_hidden(cell)) {
        if (selection_any_unit(world)) move_to_cell(pass, cx, cy, px, py);
        return;
    }
    int side = (int)(cell_flags & 7u);
    bool skip = side != pass->local && (cell_flags & 0x3e8u) != 0;
    GameObject *unit = unit_at_point(pass, px, py, skip, &side);
    if (unit != NULL && !((unit->as.unit.flags & UNIT_HIDDEN) && hostile_to(pass, side))) {
        if (side != pass->local || ctrl_held(pass)) click_other_unit(pass, unit, side, cx, cy, cell_flags);
        else click_own_unit(pass, unit, side, cx, cy);
        return;
    }
    GameObject *building = building_at_cell(pass, cx, cy, &side);
    if (building != NULL) {
        if (side == pass->local && !ctrl_held(pass)) click_own_building(pass, building);
        else click_other_building(pass, building, side);
        return;
    }
    if (ctrl_held(pass)) {
        if (!selection_any_unit_armed(world)) return;
        generate_unit_attack_tile_order(world, pass->local, (uint16_t)(cx & 0xff), (uint16_t)(cy & 0xff));
        interface_add_move_marker(pass->interface, world, (int)px, (int)py);
        play_unit_response(pass->interface, world, true);
        return;
    }
    if (selection_any_unit(world)) move_to_cell(pass, cx, cy, px, py);
}

/* 0x42cc50 .. 0x42cd0e: command mode 1, placed at the release position
   while the pointer is in the view; row 0 is sent as row 1. */
static void release_place(Pass *pass, uint32_t release_x, uint32_t release_y)
{
    Interface *interface = pass->interface;
    if (!interface->placement_valid) {
        play_house_speech(interface, MESSAGE_CANT_BUILD);
        return;
    }
    uint32_t my = release_y + (uint32_t)interface->view.scroll_y - VIEW_TOP;
    uint32_t cy = (my & 0xffffffe0u) < 0x20 ? 1 : my >> 5;
    int32_t cx = (interface->view.scroll_x + (int32_t)release_x) / 32;
    generate_build_place_building_order(pass->world, pass->local, (uint8_t)pass->me->building_build.type, (uint32_t)cx, cy);
    pass->me->building_build.placement_pending = 1;
    interface->cursor_mode = CURSOR_MODE_NORMAL;
}

/* 0x42cebb .. 0x42cfd1: command mode 3 at the release position. The
   capture path for another side's building needs byte 0x4e6cc8 at 0,
   which never happens. */
static void release_sell(Pass *pass, uint32_t release_x, uint32_t release_y)
{
    int side;
    int32_t px = pass->interface->view.scroll_x + (int32_t)release_x;
    uint32_t py = (uint32_t)(pass->interface->view.scroll_y - VIEW_TOP) + release_y;
    GameObject *building = building_at_cell(pass, (uint32_t)(px / 32), py >> 5, &side);
    if (building == NULL || side != pass->local) return;
    if (building->as.building.flags & 6u) return;    /* the dead capture path */
    generate_sell_order(pass->world, side, building->index);
}

/* The release on the map and the radar (0x42cb6b .. 0x42d903). */
static void release_on_map(Pass *pass, uint32_t release_x, uint32_t release_y)
{
    Interface *interface = pass->interface;
    World *world = pass->world;
    uint32_t mouse_x = (uint32_t)pass->input->mouse_x, mouse_y = (uint32_t)pass->input->mouse_y;
    if (!interface->map_toggle && over_radar_picture(pass, mouse_x, mouse_y)) {
        if (!radar_online(pass) || !selection_any_unit(world)) return;
        generate_unit_move_order(world, pass->local, mouse_x - (uint32_t)pass->radar_off_x - RADAR_X,
                                 mouse_y - (uint32_t)pass->radar_off_y - RADAR_Y);
        play_unit_response(interface, world, true);
        return;
    }
    bool pointer_in_view = in_view_at(mouse_x, mouse_y);
    switch (interface->cursor_mode) {
    case CURSOR_MODE_PLACE:
        if (pointer_in_view) release_place(pass, release_x, release_y);
        return;
    case CURSOR_MODE_REPAIR:
        if (pointer_in_view) release_repair(pass);
        return;
    case CURSOR_MODE_SELL:
        if (pointer_in_view) release_sell(pass, release_x, release_y);
        return;
    case CURSOR_MODE_ORNITHOPTER:
        if (pointer_in_view) release_special_target(pass, KIND_ORNITHOPTER);
        return;
    case CURSOR_MODE_DEATH_HAND:
        if (pointer_in_view) release_special_target(pass, KIND_DEATH_HAND);
        return;
    default:
        if (pointer_in_view) release_plain_click(pass);
        return;
    }
}

/* 0x42c742 .. 0x42d918: the left release. The Options button held down
   opens the in-game menu (not after the mission's end outside a network
   game); every held-down button shows up again; a box larger than 3
   pixels both ways selects; else the icons, the radar or the map. The
   drag ends. */
static void left_release(Pass *pass)
{
    Interface *interface = pass->interface;
    World *world = pass->world;
    const InputState *input = pass->input;
    if (!input->left_released) return;
    if (interface->button_state[UI_BUTTON_OPTIONS] == 2) {
        bool ended = world->won || world->lost;    /* g_50ff70 */
        if (!ended) interface->menu_requested = true;
        interface->button_state[UI_BUTTON_OPTIONS] = 1;
    }
    for (int b = 0; b < UI_BUTTON_COUNT; b++) {
        if (interface->button_state[b] == 2) interface->button_state[b] = 1;
    }
    uint32_t release_x = (uint32_t)input->left_release_x, release_y = (uint32_t)input->left_release_y;
    if (interface->dragging
        && abs(interface->drag_x - interface->view.scroll_x - (int32_t)release_x) > 3
        && abs(VIEW_TOP + interface->drag_y - interface->view.scroll_y - (int32_t)release_y) > 3) {
        if (selection_box(world, interface->drag_x, interface->drag_y, interface->view.scroll_x + (int32_t)release_x,
                          interface->view.scroll_y - VIEW_TOP + (int32_t)release_y)) {
            play_unit_response(interface, world, false);
        }
        interface->cursor_mode = CURSOR_MODE_NORMAL;
    } else if (in_icon_grid(release_x, release_y)) {
        release_on_icons(pass, release_x, release_y);
    } else {
        release_on_map(pass, release_x, release_y);
    }
    interface->dragging = false;    /* 0x42d911 */
}

/* ---- 0x42d918 .. 0x42e11d: the keys ---- */

/* 0x42d918 .. 0x42dbd6: the order and view keys, in the original's order. */
static void order_keys(Pass *pass)
{
    Interface *interface = pass->interface;
    World *world = pass->world;
    const InputState *input = pass->input;
    if (input->pressed[KEY_S]) generate_stop_order(world, pass->local);
    /* 'A' (alliance, 0x4414f0) acts only in a network game; network play is not ported */
    if (input->pressed[KEY_X]) generate_unit_scatter_order(world, pass->local);
    if (input->pressed[KEY_P]) generate_set_primary_order(world, pass->local);
    if (input->pressed[KEY_G]) guard_selection(pass);
    if (input->pressed[KEY_R]) retreat_selection(pass);
    if (input->pressed[KEY_H]) interface_home_view(interface, world, true);
    if (input->pressed[KEY_E]) {
        selection_box(world, interface->view.scroll_x, interface->view.scroll_y, interface->view.scroll_x + VIEW_WIDTH,
                      interface->view.scroll_y + VIEW_HEIGHT);
    }
    if (input->pressed[KEY_N]) {
        selection_select_next_unit(world);
        selection_centre_on_units(world, pass->local, &interface->view.scroll_x, &interface->view.scroll_y);
    }
    if (input->pressed[KEY_T]) interface->cursor_mode = CURSOR_MODE_REPAIR;
    if (input->pressed[KEY_Y]) interface->cursor_mode = CURSOR_MODE_SELL;
    if (input->pressed[KEY_HOME]
        && !selection_centre_on_units(world, pass->local, &interface->view.scroll_x, &interface->view.scroll_y)) {
        selection_centre_on_buildings(world, pass->local, &interface->view.scroll_x, &interface->view.scroll_y);
    }
}

/* 0x42db9e .. 0x42dbf2: F9..F12 held: with Ctrl the view is stored in the
   slot, without it the slot is loaded; the highest held key wins, and the
   origin is written back every frame. */
static void bookmark_keys(Pass *pass)
{
    Interface *interface = pass->interface;
    int32_t x = interface->view.scroll_x, y = interface->view.scroll_y;
    bool ctrl = ctrl_held(pass);
    for (int slot = 0; slot < VIEW_BOOKMARKS; slot++) {
        if (!pass->input->held[KEY_F9 + slot]) continue;
        if (ctrl) {
            interface->bookmark_x[slot] = x;
            interface->bookmark_y[slot] = y;
        } else {
            x = interface->bookmark_x[slot];
            y = interface->bookmark_y[slot];
        }
    }
    interface->view.scroll_y = y;
    interface->view.scroll_x = x;
}

/* The deselection of every other side after a group key (0x42dd15, 0x42ddb6). */
static void deselect_other_sides(Pass *pass)
{
    for (int side = 0; side < SIDE_COUNT; side++) {
        if (side == pass->local) continue;
        selection_deselect_units(pass->world, side);
        selection_deselect_buildings(pass->world, side);
    }
}

/* 0x42dbf2 .. 0x42de1f: the digit keys, held: Ctrl assigns the group, Alt
   selects it (voice once per press) and centres the view on it every
   frame, Shift adds it, a plain digit selects it (voice and the other
   sides' deselection once per press). Quirk: with Shift the latch test is
   inverted, so the voice and the deselection come every frame only while
   the latch is already set. */
static void group_keys(Pass *pass)
{
    Interface *interface = pass->interface;
    World *world = pass->world;
    for (int digit = 0; digit < CONTROL_GROUPS; digit++) {
        bool *latch = &interface->group_key_latched[digit];
        uint8_t group = (uint8_t)digit;
        if (!pass->input->held[KEY_DIGIT_0 + digit]) {
            *latch = false;
            continue;
        }
        if (ctrl_held(pass)) {
            selection_set_unit_group(world, group);
            continue;
        }
        if (alt_held(pass)) {
            if (!selection_select_group(world, pass->local, group, true)) continue;
            if (!*latch) {
                play_unit_response(interface, world, false);
                *latch = true;
            }
            selection_group_view_origin(world, pass->local, group, &interface->view.scroll_x, &interface->view.scroll_y);
            continue;
        }
        if (shift_held(pass)) {
            if (!selection_select_group(world, pass->local, group, false)) continue;
            if (!*latch) continue;
            *latch = true;
            play_unit_response(interface, world, false);
            deselect_other_sides(pass);
            continue;
        }
        if (!selection_select_group(world, pass->local, group, true)) continue;
        if (*latch) continue;
        *latch = true;
        play_unit_response(interface, world, false);
        deselect_other_sides(pass);
    }
}

/* HandleGameLoopEvents (0x42b280), every part in the original's order. The
   network chat and paging keys (F1..F8, 0x42de1f .. 0x42e115) act only in
   network games, which are not ported. */
static void handle_game_loop_events(Pass *pass)
{
    choose_pointer_mode(pass);
    edge_scroll(pass);
    arrow_keys_scroll_sidebar(pass);
    hold_on_radar(pass);
    right_press(pass);
    right_release(pass);
    left_press(pass);
    left_release(pass);
    /* 0x42d918: the keys only while no page is open; the Options release
       above opens one in this pass */
    if (pass->interface->menu_requested) return;
    order_keys(pass);
    bookmark_keys(pass);
    group_keys(pass);
}

/* ---- GetSideViewOrigin ---- */

/* The clamp of GetSideViewOrigin_455e30 (0x455f10 .. 0x455f7a): at least
   0, at most map * 32 - view - 1 (signed). */
static void side_view_clamp(const World *world, int32_t x, int32_t y, int32_t *out_x, int32_t *out_y)
{
    int32_t view_x = x - VIEW_WIDTH / 2;
    int32_t view_y = y - VIEW_HEIGHT / 2;
    if (view_x <= 0) view_x = 0;
    if (view_y <= 0) view_y = 0;
    int32_t max_x = world->map.width * 32 - VIEW_WIDTH - 1;
    int32_t max_y = world->map.height * 32 - VIEW_HEIGHT - 1;
    *out_x = view_x >= max_x ? max_x : view_x;
    *out_y = view_y >= max_y ? max_y : view_y;
}

void interface_home_view(Interface *interface, World *world, bool select_mcv)
{
    Side *mine = &world->sides[interface->local_side];
    const Templates *templates = &world->data->templates;
    uint16_t home = mine->primary[building_primary_slot(BUILDING_KIND_CONSTRUCTION_YARD)];
    if (home == NO_OBJECT) {
        /* 0x455e57: the building of the lowest group byte (+0x88), the first of equals */
        for (uint16_t i = side_first(mine, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(mine, i)->next) {
            if (home == NO_OBJECT
                || templates->buildings[side_object(mine, i)->as.building.template_index].type_id
                       < templates->buildings[side_object(mine, home)->as.building.template_index].type_id) {
                home = i;
            }
        }
    }
    if (home != NO_OBJECT) {
        /* 0x455ebb: the left edge and half the picture height above the bottom edge */
        const Building *building = &side_object(mine, home)->as.building;
        const BuildingTemplate *template = &templates->buildings[building->template_index];
        /* 0x455ee8..0x455f10: the TImage's +0xc of the building's picture is
           its y offset (offsetY_c, 10-render/timage.md: the image's hot spot),
           not its height; half of it, rounded toward zero, is subtracted */
        int offset_y = 0;
        if (template->element >= 0 && template->element < MAX_GRAPHICS_ELEMENTS) {
            int sprite = world->data->sprite_index.building_frame[template->element][0];
            if (sprite >= 0 && (size_t)sprite < world->data->sprites.count) offset_y = world->data->sprites.images[sprite].hot_spot_y;
        }
        side_view_clamp(world, building->x / 0x10000, building->y / 0x10000 - offset_y / 2,
                        &interface->view.scroll_x, &interface->view.scroll_y);
        return;
    }
    /* 0x455f8d: the last MCV, else the first unit; with none the view stays */
    uint16_t unit_index = NO_OBJECT;
    for (uint16_t i = side_first(mine, OBJECT_UNIT); i != NO_OBJECT; i = side_object(mine, i)->next) {
        if (unit_index == NO_OBJECT || templates->units[side_object(mine, i)->as.unit.template_index].special_kind == KIND_MCV) {
            unit_index = i;
        }
    }
    if (unit_index == NO_OBJECT) return;
    Unit *unit = &side_object(mine, unit_index)->as.unit;
    int32_t x, y;
    side_view_clamp(world, unit->x / 0x10000, unit->y / 0x10000, &x, &y);
    if (select_mcv && templates->units[unit->template_index].special_kind == KIND_MCV) {
        selection_clear_side(world, world->local_side);    /* sub_4a2350(gSideId_7941d4) */
        unit->selected = 1;
    }
    interface->view.scroll_x = x;
    interface->view.scroll_y = y;
}

/* ---- the frame ---- */

/* 0x42e5d0: one of the eight upgrade slots can be upgraded (0x42b0b0). */
static bool any_upgrade_possible(const World *world, const Side *side)
{
    for (int slot = 0; slot < STARPORT_OFFERS; slot++) {
        int template_index = side->starport_upgrades[slot];
        if (template_index == 0xff) continue;
        /* 0x42e60c: CanUpgrade of the template's group (+0x88) */
        if (production_can_upgrade(world, side, world->data->templates.buildings[template_index].type_id)) return true;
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
    bool starport = has_building_of_class(world, interface->local_side, BUILDING_KIND_STARPORT);
    uint8_t *state = interface->button_state;
    if (!starport) {
        if (interface->sidebar_page == PAGE_STARPORT) {
            interface->sidebar_page = PAGE_BUILD;
            generate_starport_cancel_order(world, interface->local_side);
            set_buttons(interface, SCROLL_BUTTONS, 4, 1);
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
    const Side *side = &world->sides[interface->local_side];
    if (has_building_of_class(world, interface->local_side, BUILDING_KIND_OUTPOST) && (uint32_t)side->power_ratio >= 100) {
        interface->radar_fade_next = 0;
        return;
    }
    if (interface->radar_fade_next <= 64) interface->radar_fade_step = interface->radar_fade_next++;
}

/* The world's announcements of the frame: every one goes to the audio
   layer (house voices); only the text entries become message lines, as
   only those callers of 0x40cf30 exist (mission messages 0x43be9c,
   palace items ready 0x42e98d, BuildingEngineered 0x4825d2,
   ReachedUnitLimit 0x43d9ec / 0x43e3f9, NeutralBecomeHostile 0x487b17,
   and the alliance order's composed lines 0x43fbe7 / 0x43fcd6 / 0x43fd82;
   the others are network texts). They were raised by the model tick that
   ran after the previous pass, so they are spoken before this pass's
   requests. */
static const char *text_of_key(const World *world, const char *key)
{
    int id = uib_find_key_nocase(&world->data->text, key);
    return id >= 0 ? world->data->text.entries[id].value : "";
}

/* The single-player alliance lines of order 27 (0x43fbb0, 0x43fc9f,
   0x43fd4b): "%s %s %s" of the player's name, the Ally or BreakAlly text
   and the UI_Computer text, the last one with the two names swapped. */
static bool add_alliance_line(Interface *interface, const World *world, GameMessage message)
{
    if (message != MESSAGE_ALLY_LINE && message != MESSAGE_BREAK_ALLY_LINE && message != MESSAGE_BROKEN_ALLY_LINE) return false;
    if (world->data == NULL) return true;
    const char *player = interface->player_name != NULL ? interface->player_name : "";
    const char *computer = text_of_key(world, "UI_Computer");
    const char *verb = text_of_key(world, message == MESSAGE_ALLY_LINE ? "Ally" : "BreakAlly");
    char line[MESSAGE_LINE_SIZE];
    if (message == MESSAGE_BROKEN_ALLY_LINE) snprintf(line, sizeof line, "%s %s %s", computer, verb, player);
    else snprintf(line, sizeof line, "%s %s %s", player, verb, computer);
    interface_add_message_line(interface, line, world_last_message_tick(world));
    return true;
}

static void drain_announcements(Interface *interface, World *world)
{
    GameMessage message;
    while ((message = world_next_message(world)) != MESSAGE_NONE) {
        if (add_alliance_line(interface, world, message)) continue;
        play_house_speech(interface, message);
        int text_id = world_last_message_text(world);
        if (message != MESSAGE_TEXT || world->data == NULL || text_id < 0 || (size_t)text_id >= world->data->text.count) continue;
        interface_add_message_line(interface, world->data->text.entries[text_id].value, world_last_message_tick(world));
    }
}

void interface_drain_announcements(Interface *interface, World *world)
{
    interface->speech_count = 0;
    drain_announcements(interface, world);
}

/* GameLoop's own keys around the input pass (0x431567, 0x431b09): Escape
   or Space opens the in-game menu (the pass is then skipped and the
   pointer mode reset); after the mission's end Escape held cuts the wait
   before the score screen short. */
static bool game_loop_keys(Interface *interface, World *world, const InputState *input)
{
    if (world->won || world->lost) {
        if (input->held[KEY_ESCAPE] && world->campaign.end_countdown > 0) world->campaign.end_countdown = 0;
        if (world->campaign.ended) interface->continue_requested = true;    /* the countdown was 0 in the outcome pass */
        return false;
    }
    if (!input->pressed[KEY_ESCAPE] && !input->pressed[KEY_SPACE]) return false;
    interface->menu_requested = true;
    set_pointer_mode(interface, CURSOR_ARROW);
    return true;
}

/* The radar area's image (gRadarBackImages_6d18d8[0]) gives the radar's
   size and the margins that centre the map in it (0x42b2f1 .. 0x42b323). */
static void radar_geometry(Pass *pass)
{
    uint32_t width = RADAR_SIZE, height = RADAR_SIZE;
    if (pass->ui != NULL && pass->ui->singles[UI_SINGLE_RADAR_FRAME_FIRST].pixels != NULL) {
        width = (uint32_t)pass->ui->singles[UI_SINGLE_RADAR_FRAME_FIRST].width;
        height = (uint32_t)pass->ui->singles[UI_SINGLE_RADAR_FRAME_FIRST].height;
    }
    pass->radar_width = width;
    pass->radar_height = height;
    pass->radar_off_x = (int32_t)(width - (uint32_t)pass->world->map.width) / 2;
    pass->radar_off_y = (int32_t)(height - (uint32_t)pass->world->map.height) / 2;
}

void interface_draw_steps(Interface *interface, World *world)
{
    interface->draw_steps_done = true;
    interface_advance_move_markers(interface, world);
    /* GameLoop's scroll clamps before the sidebar draw (0x430f0f..0x430f5d,
       unsigned): a column scrolled past its last full page comes back to
       count - 4 rows (0 with fewer icons); this undoes the right click's
       count - 1 (0x42e36c / 0x42e422) on the next frame */
    const Side *mine = &world->sides[interface->local_side];
    uint32_t rows = ICON_COLUMN_SIZE;
    uint32_t unit_count = (uint32_t)mine->unit_icon_count, building_count = (uint32_t)mine->building_icon_count;
    if (rows + (uint32_t)interface->unit_scroll > unit_count) {
        interface->unit_scroll = unit_count > rows ? (int)(unit_count - rows) : 0;
    }
    if (rows + (uint32_t)interface->building_scroll > building_count) {
        interface->building_scroll = building_count > rows ? (int)(building_count - rows) : 0;
    }
    /* the build page's draw keeps the rows it drew (0x43101b) */
    if (interface->sidebar_page == PAGE_BUILD) {
        interface->building_scroll_drawn = interface->building_scroll;
        interface->unit_scroll_drawn = interface->unit_scroll;
    }
    /* the page drawn steps its own counter: the build page (BlitUIIcons,
       0x40e700) and the upgrade page (0x40f0a8), 0..40 */
    if (interface->sidebar_page == PAGE_BUILD) interface->build_blink = interface->build_blink >= 40 ? 0 : interface->build_blink + 1;
    if (interface->sidebar_page == PAGE_UPGRADE) interface->upgrade_blink = interface->upgrade_blink >= 40 ? 0 : interface->upgrade_blink + 1;
    update_radar_fade(interface, world);
    update_tabs(interface, world);
}

void interface_update(Interface *interface, World *world, const InputState *input, const UiResource *ui)
{
    interface->frame++;
    interface->speech_count = 0;
    /* the steps the original's draw of this frame takes before the input */
    if (!interface->draw_steps_done) interface_draw_steps(interface, world);
    interface->draw_steps_done = false;
    /* the previous tick's message lines (AddMessage 0x40cf30 runs inside
       the tick), then the frame draw's drop of an expired line (0x40cf09):
       with five lines held a new line replaces the oldest before the
       expiry test looks at the next one */
    drain_announcements(interface, world);
    interface_expire_message_line(interface, world->ticks);
    interface->hover_x = input->mouse_x;
    interface->hover_y = input->mouse_y;
    interface->left_held = input->left_held;
    if (!game_loop_keys(interface, world, input)) {
        Pass pass = {interface, world, input, ui, &world->sides[interface->local_side], interface->local_side, 0, 0, 0, 0};
        radar_geometry(&pass);
        handle_game_loop_events(&pass);
    }
    /* the footprint the map draw tests while placing (0x410480): its
       result is the placement test of the next release */
    const Side *mine = &world->sides[interface->local_side];
    interface->place_type = mine->building_build.type;
    /* gPlacementFits_50efad is written only by the footprint draw of the
       placement mode (0x4104fb); otherwise it keeps its last value */
    if (interface->cursor_mode == CURSOR_MODE_PLACE) {
        int x = input->mouse_x, y = input->mouse_y;
        int tile_x = (x + interface->view.scroll_x) / TILE_PIXELS, tile_y = (y - VIEW_TOP + interface->view.scroll_y) / TILE_PIXELS;
        int template_index = interface->place_type;
        interface->placement_valid = x < VIEW_WIDTH && y > VIEW_TOP && template_index >= 0
                                  && interface_placement_valid(world, interface->local_side, template_index, tile_x, tile_y);
    }
}
