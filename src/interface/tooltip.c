/* In-game tool tips (UpdateToolTip 0x4333a0, drawn by DrawTipBox 0x40b3d0;
   engine-spec-v2/09-interface-ingame/tooltips.md). */
#include "interface/tooltip.h"

#include "core/building.h"
#include "core/combat.h"
#include "core/production.h"
#include "core/shroud.h"

#include <stdio.h>
#include <string.h>

/* Sidebar geometry the tooltip reads (0x4de394..0x4de3b8). */
#define SIDEBAR_LEFT (BUILDING_COLUMN_X)                          /* 0x4de3a4: 501 */
#define SIDEBAR_RIGHT (UNIT_COLUMN_X + ICON_WIDTH)                /* 0x4de3ac + 0x4de398: 623 */
#define SIDEBAR_BOTTOM (ICON_COLUMN_Y + ICON_COLUMN_SIZE * ICON_PITCH)   /* 372 */
#define BUTTON_TOOLTIP_Y 160                                     /* the row of the button tooltips */
#define MAP_TOOLTIP_OFFSET 14                                    /* below and right of the pointer */

/* Text colours (0x51006c, 0x510138), 8 bits per channel. */
enum { TEXT_RED = 230, TEXT_GREEN = 230, TEXT_BLUE = 30, TERRAIN_GREY = 150 };

/* The candidate a branch of 0x4333a0 produces. */
typedef struct Candidate {
    const char *text;           /* NULL: no tooltip */
    int price;                  /* -1: no price line */
    bool terrain;
    int anchor_x, anchor_y;     /* top left of the box before it is pushed inside */
    int right_limit;            /* the box ends left of this x (ebx) */
} Candidate;

void tooltip_init(Tooltip *tooltip)
{
    memset(tooltip, 0, sizeof *tooltip);
    tooltip->last_map_x = -1;
    tooltip->last_map_y = -1;
}

void tooltip_hide(Tooltip *tooltip)
{
    tooltip->visible = false;
}

/* lookup_text (0x475f90) + GetTextString (0x475ff0): NULL when the key is missing. */
static const char *text_for_key(const TooltipSources *sources, const char *key)
{
    int row = uib_find_key_nocase(sources->text, key);
    return row >= 0 ? sources->text->entries[row].value : NULL;
}

/* The name tables 0x50ff78 / 0x510150 (filled at start-up from the type name
   blocks 22 / 23, e.g. "LIGHT_INF" -> "Light Infantry"), read through the
   template's type id. */
static const char *unit_name(const World *world, const TooltipSources *sources, int template_index)
{
    const Templates *templates = &world->data->templates;
    int type = templates->units[template_index].type_id;
    return type < MAX_UNIT_TEMPLATES ? text_for_key(sources, templates->unit_type_names[type]) : NULL;
}

static const char *building_name(const World *world, const TooltipSources *sources, int template_index)
{
    const Templates *templates = &world->data->templates;
    int type = templates->buildings[template_index].type_id;
    return type < MAX_BUILDING_TEMPLATES ? text_for_key(sources, templates->building_type_names[type]) : NULL;
}

/* ---- the map view ---- */

/* An object under the pointer: its own name for the local side and allies,
   otherwise what it is to the player (diplomacy 0x7944d8: 0 friendly, 2 neutral). */
static const char *object_text(const World *world, const TooltipSources *sources, ObjectKind kind, int side,
                               uint16_t index)
{
    int relation = world->diplomacy[world->local_side][side];
    const GameObject *object = side_object_const(&world->sides[side], index);
    if (kind == OBJECT_UNIT) {
        const Unit *unit = &object->as.unit;
        if (relation == 0) return unit_name(world, sources, unit->template_index);
        if (unit->flags & UNIT_HIDDEN) return NULL;
        return text_for_key(sources, relation == 2 ? "NeutralUnit" : "EnemyUnit");
    }
    const Building *building = &object->as.building;
    if (relation == 0) return building_name(world, sources, building->template_index);
    return text_for_key(sources, relation == 2 ? "NeutralStructure" : "EnemyStructure");
}

static Candidate map_candidate(Tooltip *tooltip, const Interface *interface, const World *world,
                               const TooltipSources *sources, bool resting)
{
    Candidate candidate = {NULL, -1, false, 0, 0, VIEW_WIDTH};
    if (!resting) return candidate;
    candidate.anchor_x = interface->hover_x + MAP_TOOLTIP_OFFSET;
    candidate.anchor_y = interface->hover_y + MAP_TOOLTIP_OFFSET;
    if (++tooltip->rest_frames < TOOLTIP_REST_FRAMES) return candidate;
    const MapView *view = &interface->view;
    int tile_x = (interface->hover_x + view->scroll_x) / TILE_PIXELS;
    int tile_y = (interface->hover_y - VIEW_TOP + view->scroll_y) / TILE_PIXELS;
    if (!map_contains(&world->map, tile_x, tile_y)) return candidate;
    const MapCell *cell = &world->map.cells[tile_y * world->map.width + tile_x];
    if (shroud_is_hidden(cell)) {
        candidate.text = text_for_key(sources, "Unrevealed");
        return candidate;
    }
    /* 0x433518: UnitAtPoint at the pointer's map pixel, cloaked units
       included; then the building on the cell (0x4a22f0) */
    int side = 0;
    GameObject *unit = combat_unit_on_tile((World *)world, interface->hover_x + view->scroll_x,
                                           interface->hover_y - VIEW_TOP + view->scroll_y, false, &side);
    if (unit != NULL) {
        candidate.text = object_text(world, sources, OBJECT_UNIT, side, unit->index);
        return candidate;
    }
    GameObject *building = building_on_cell((World *)world, tile_x, tile_y, &side);
    if (building != NULL) {
        candidate.text = object_text(world, sources, OBJECT_BUILDING, side, building->index);
        return candidate;
    }
    /* the terrain name of the tile (TILEATR text ids; 0 means none) */
    int32_t text_id = cell->tile < 800 ? sources->attributes->text_id[cell->tile] : -1;
    if (text_id > 0 && (size_t)text_id < sources->text->count) {
        candidate.text = sources->text->entries[text_id].value;
        candidate.terrain = true;
    }
    return candidate;
}

/* ---- the sidebar icons (no rest needed) ---- */

static Candidate sidebar_candidate(const Interface *interface, const World *world, const TooltipSources *sources)
{
    Candidate candidate = {NULL, -1, false, 0, 0, SIDEBAR_LEFT};
    const Side *side = &world->sides[interface->local_side];
    int mouse_x = interface->hover_x, mouse_y = interface->hover_y;
    int column = (mouse_x - SIDEBAR_LEFT) / ICON_WIDTH;
    int row = (mouse_y - ICON_COLUMN_Y) / ICON_PITCH;
    candidate.anchor_x = SIDEBAR_LEFT + column * ICON_WIDTH + ICON_WIDTH / 2;
    candidate.anchor_y = ICON_COLUMN_Y + row * ICON_PITCH + ICON_HEIGHT / 2;
    if (column > 1) column = 1;
    int slot = row * 2 + column;
    if (slot > STARPORT_OFFERS - 1) slot = STARPORT_OFFERS - 1;
    candidate.right_limit = (slot & 1) ? UNIT_COLUMN_X : BUILDING_COLUMN_X;
    if (interface->sidebar_page == PAGE_STARPORT) {
        int template_index = side->starport_offers[slot];
        if (template_index == 0xff) return candidate;
        candidate.text = unit_name(world, sources, template_index);
        candidate.price = side->starport_price[template_index];
        return candidate;
    }
    if (interface->sidebar_page == PAGE_UPGRADE) {
        int template_index = side->starport_upgrades[slot];    /* the slot's template, 0xff empty */
        if (template_index == 0xff) return candidate;
        int type = world->data->templates.buildings[template_index].type_id;
        if (side->buildings_of_type[type] == 0) return candidate;
        candidate.text = building_name(world, sources, template_index);
        /* the template's price of the next level, while an upgrade is possible */
        if (production_can_upgrade(world, side, type)) {
            candidate.price = world->data->templates.buildings[template_index].cost[side->upgrade_level[type] + 1];
        }
        return candidate;
    }
    /* the icon lists +0x260bc / +0x261b4 (templates, -1 empty: no tip) */
    if (mouse_x < BUILDING_COLUMN_X + ICON_WIDTH) {
        int index = interface->building_scroll + row;
        int template_index = index >= 0 && index < ICON_LIST_SIZE ? side->building_icons[index] : 0xff;
        if (template_index == 0xff) return candidate;
        candidate.text = building_name(world, sources, template_index);
        candidate.price = production_building_cost(world, side, template_index, 0);
        candidate.right_limit = BUILDING_COLUMN_X;
    } else if (mouse_x > UNIT_COLUMN_X) {
        int index = interface->unit_scroll + row;
        int template_index = index >= 0 && index < ICON_LIST_SIZE ? side->unit_icons[index] : 0xff;
        if (template_index == 0xff) return candidate;
        candidate.text = unit_name(world, sources, template_index);
        candidate.price = production_unit_cost(world, side, template_index);
        candidate.right_limit = UNIT_COLUMN_X;
    }
    return candidate;
}

/* ---- the sidebar buttons and the power bar ---- */

static Candidate button_candidate(Tooltip *tooltip, const Interface *interface, const World *world,
                                  const TooltipSources *sources, bool resting, char *power_text, size_t power_size)
{
    Candidate candidate = {NULL, -1, false, 0, 0, 0};
    if (!resting || ++tooltip->rest_frames < TOOLTIP_REST_FRAMES) return candidate;
    int mouse_x = interface->hover_x, mouse_y = interface->hover_y;
    /* 0x433cc3 .. 0x433dd3: ButtonHit without set (0x42af20) on Repair,
       Sell, MapToggle, Guard and Retreat in that order - a button held
       down (state 2) or hidden is not hit, nor a zero pixel of its
       picture */
    static const int TIPPED[] = {UI_BUTTON_REPAIR, UI_BUTTON_SELL, UI_BUTTON_MAP, UI_BUTTON_GUARD, UI_BUTTON_RETREAT};
    int button = -1;
    for (size_t i = 0; i < sizeof TIPPED / sizeof TIPPED[0] && button < 0; i++) {
        if (interface_button_hit(interface, sources->ui, TIPPED[i], mouse_x, mouse_y)) button = TIPPED[i];
    }
    const char *key = NULL;
    switch (button) {
    case UI_BUTTON_REPAIR: key = "REPAIR"; break;
    case UI_BUTTON_SELL: key = "SELLBUILDING"; break;
    case UI_BUTTON_MAP: key = world->game_type != GAME_CAMPAIGN ? "MapToggle" : NULL; break;
    case UI_BUTTON_GUARD: key = "GUARD"; break;
    case UI_BUTTON_RETREAT: key = "RETREAT"; break;
    default: break;
    }
    if (key != NULL) {
        /* left of the button, on the row at y 160 */
        candidate.text = text_for_key(sources, key);
        candidate.anchor_x = sources->ui->buttons[button].x;
        candidate.anchor_y = BUTTON_TOOLTIP_Y;
        candidate.right_limit = candidate.anchor_x;
        return candidate;
    }
    const ResourceImage *bar = &sources->ui->singles[UI_SINGLE_POWER_BACK];
    if (mouse_x >= POWER_BAR_X && mouse_y >= POWER_BAR_Y && mouse_x <= POWER_BAR_X + bar->width && mouse_y <= SCREEN_HEIGHT) {
        const char *power = text_for_key(sources, "POWER");
        if (power == NULL) return candidate;
        snprintf(power_text, power_size, "%s %d%%", power, (int)world->sides[interface->local_side].power_ratio);
        candidate.text = power_text;
        candidate.anchor_x = mouse_x;
        candidate.anchor_y = mouse_y;
        candidate.right_limit = POWER_BAR_X;
    }
    return candidate;
}

/* ---- layout ---- */

static void shift_box(TooltipBox *box, int dx, int dy)
{
    box->left += dx;
    box->right += dx;
    box->top += dy;
    box->bottom += dy;
}

/* The name box, the price box joined one pixel up below it, both pushed
   above the screen bottom and left of the right limit (0x433f44..0x434187). */
static void lay_out(Tooltip *tooltip, const Candidate *candidate, const TooltipSources *sources)
{
    int height = sources->font->line_height;
    int name_width = font_string_width(sources->font, sources->font_map, tooltip->text);
    tooltip->name_box = (TooltipBox){candidate->anchor_x, candidate->anchor_y,
                                     candidate->anchor_x + name_width + 5, candidate->anchor_y + height + 2};
    int bottom = tooltip->name_box.bottom;
    int right = tooltip->name_box.right;
    if (tooltip->price[0] != 0) {
        int price_width = font_string_width(sources->font, sources->font_map, tooltip->price);
        int top = tooltip->name_box.bottom - 1;
        tooltip->price_box = (TooltipBox){candidate->anchor_x, top, candidate->anchor_x + price_width + 5, top + height};
        bottom = tooltip->price_box.bottom;
        if (tooltip->price_box.right > right) right = tooltip->price_box.right;
    }
    int dy = bottom > SCREEN_HEIGHT ? SCREEN_HEIGHT - bottom : 0;
    int dx = right > candidate->right_limit ? candidate->right_limit - right : 0;
    shift_box(&tooltip->name_box, dx, dy);
    shift_box(&tooltip->price_box, dx, dy);
}

void tooltip_update(Tooltip *tooltip, const Interface *interface, const World *world, const TooltipSources *sources)
{
    int mouse_x = interface->hover_x, mouse_y = interface->hover_y;
    int map_x = mouse_x + interface->view.scroll_x;
    int map_y = mouse_y + interface->view.scroll_y;
    bool resting = map_x == tooltip->last_map_x && map_y == tooltip->last_map_y;
    char power_text[64];
    Candidate candidate;
    if (mouse_x > 0 && mouse_x < VIEW_WIDTH && mouse_y > VIEW_TOP && mouse_y < SCREEN_HEIGHT) {
        candidate = map_candidate(tooltip, interface, world, sources, resting);
    } else if (mouse_x > SIDEBAR_LEFT && mouse_x < SIDEBAR_RIGHT && mouse_y > ICON_COLUMN_Y && mouse_y < SIDEBAR_BOTTOM) {
        candidate = sidebar_candidate(interface, world, sources);
    } else {
        candidate = button_candidate(tooltip, interface, world, sources, resting, power_text, sizeof power_text);
    }
    tooltip->visible = candidate.text != NULL;
    if (tooltip->visible) {
        snprintf(tooltip->text, sizeof tooltip->text, "%s", candidate.text);
        tooltip->terrain = candidate.terrain;
        /* '$%d' for every price but -1; a price of 0 then becomes -1 (0x434002), no line */
        if (candidate.price != -1 && candidate.price != 0) snprintf(tooltip->price, sizeof tooltip->price, "$%d", candidate.price);
        else tooltip->price[0] = 0;
        lay_out(tooltip, &candidate, sources);
        tooltip->was_visible = true;
    } else if (tooltip->was_visible) {
        /* the tooltip went away: the rest starts again */
        tooltip->was_visible = false;
        tooltip->rest_frames = 0;
    }
    tooltip->last_map_x = map_x;
    tooltip->last_map_y = map_y;
}

/* ---- drawing ---- */

/* FillRect (0x415310) and the lines of DrawBevelBox (0x415780) in a pen:
   right and bottom exclusive. */
static void fill_pen(Framebuffer *buffer, int left, int top, int width, int height, HudPen pen)
{
    for (int y = top; y < top + height; y++) {
        for (int x = left; x < left + width; x++) {
            if (x < 0 || x >= SCREEN_WIDTH || y < 0 || y >= SCREEN_HEIGHT) continue;
            if (buffer->true_colour) buffer->rgb[y * SCREEN_WIDTH + x] = pen.pixel;
            else buffer->pixels[y * SCREEN_WIDTH + x] = pen.index;
        }
    }
}

/* DrawBevelBox (0x415780): the fill, then left (light), bottom (dark),
   right (dark) and top (light); the tool tip passes its colour as both. */
static void draw_box(Framebuffer *buffer, const TooltipBox *box, HudPen fill, HudPen frame)
{
    int width = box->right - box->left, height = box->bottom - box->top;
    fill_pen(buffer, box->left, box->top, width, height, fill);
    fill_pen(buffer, box->left, box->top, 1, height, frame);
    fill_pen(buffer, box->left, box->bottom - 1, width, 1, frame);
    fill_pen(buffer, box->right - 1, box->top, 1, height, frame);
    fill_pen(buffer, box->left, box->top, width, 1, frame);
}

/* DrawTipBox (0x40b3d0): the name box filled black (the four zero bytes
   at [esp + 4]) and framed in the tip colour (0x510128: 0x51006c (230,
   230, 30), or 0x510138 (150, 150, 150) for terrain); with a price the
   price box the same way, the shared edge opened with a black line of the
   narrower inner width (0x40b472) and the price text at (left + 3, top);
   then the name text at (gTipX + 3, gTipY). Shapes and text take the
   colours as 0x00RRGGBB (DrawString with -1). */
void tooltip_draw(Framebuffer *buffer, const Tooltip *tooltip, const HudAssets *assets)
{
    if (!tooltip->visible) return;
    HudPen colour = tooltip->terrain ? hud_pen(assets, TERRAIN_GREY, TERRAIN_GREY, TERRAIN_GREY)
                                     : hud_pen(assets, TEXT_RED, TEXT_GREEN, TEXT_BLUE);
    HudPen black = hud_pen(assets, 0, 0, 0);
    draw_box(buffer, &tooltip->name_box, black, colour);
    if (tooltip->price[0] != 0) {
        const TooltipBox *price = &tooltip->price_box;
        draw_box(buffer, price, black, colour);
        int width = price->right - price->left - 2;
        int name_inner = tooltip->name_box.right - tooltip->name_box.left + -2;
        if (width >= name_inner) width = name_inner;
        fill_pen(buffer, price->left + 1, price->top, width, 1, black);
        hud_draw_text_pen(buffer, assets, price->left + 3, price->top, tooltip->price, colour);
    }
    hud_draw_text_pen(buffer, assets, tooltip->name_box.left + 3, tooltip->name_box.top, tooltip->text, colour);
}
