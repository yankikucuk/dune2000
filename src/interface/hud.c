#include "interface/hud.h"
#include "core/building.h"
#include "core/credits.h"
#include "core/production.h"
#include "core/shroud.h"
#include "core/unit.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define COLOUR_BLACK 0
#define SELECTION_CLASS_COUNT 6
#define POWER_BAR_HEIGHT 200
#define MESSAGE_LIFETIME 300

static const int SELECTION_HEIGHT[SELECTION_CLASS_COUNT] = {19, 24, 32, 64, 96, 32};

static const ClipRect SCREEN_CLIP = {0, 0, SCREEN_WIDTH, SCREEN_HEIGHT};
#define CURSOR_CELL_HALF 24
static const ClipRect VIEW_CLIP = {0, VIEW_TOP, VIEW_WIDTH, SCREEN_HEIGHT};

/* Interface pictures (UI_ENG.R8 / .R16) in either depth. */
static void blit_image(Framebuffer *buffer, const ClipRect *clip, const ResourceImage *image, int x, int y)
{
    framebuffer_blit_image(buffer, clip, image, x, y, NULL);
}

/* A DATA sprite (selection marks, digits, icons): the set of the frame's depth. */
static void blit_sprite(Framebuffer *buffer, const ClipRect *clip, const GameData *data, int sprite, int x, int y)
{
    const Resource *sprites = game_data_sprites(data, buffer->true_colour);
    if (sprite == SPRITE_NONE || (size_t)sprite >= sprites->count) return;
    const ResourceImage *image = &sprites->images[sprite];
    framebuffer_blit_image(buffer, clip, image, x - image->hot_spot_x, y - image->hot_spot_y, NULL);
}

/* ---- text ---- */

void hud_draw_text(Framebuffer *buffer, const HudAssets *assets, int x, int y, const char *text, uint8_t colour)
{
    const Font *font = assets->font;
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        if (*p == ' ') {
            x += font->space_advance;
            continue;
        }
        const Glyph *glyph = font_glyph(font, assets->font_map, *p);
        if (glyph == NULL) continue;
        framebuffer_blit_mono(buffer, &SCREEN_CLIP, x, y, glyph->pixels, glyph->width, glyph->height, colour);
        x += glyph->width + font->spacing;
    }
}

void hud_draw_text_colour(Framebuffer *buffer, const HudAssets *assets, int x, int y, const char *text)
{
    const Font *font = assets->font_colour;
    uint8_t remap[256] = {0};
    memcpy(remap, assets->font_colour_remap, 16);
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        if (*p == ' ') {
            x += font->space_advance;
            continue;
        }
        const Glyph *glyph = font_glyph(font, assets->font_map, *p);
        if (glyph == NULL) continue;
        framebuffer_blit_remap(buffer, &SCREEN_CLIP, x, y, glyph->pixels, glyph->width, glyph->height, remap);
        x += glyph->width + font->spacing;
    }
}

/* The pulsing green of "Ready" and its frame: the blink counter 0x50b7c8
   runs 0..40, (R, G, B) = (c + 20, c + 210, c + 20). */
static uint8_t ready_green(const HudAssets *assets, const Interface *interface)
{
    int counter = (int)(interface->frame % 41);
    return palette_nearest_in_range(assets->palette, (counter + 20) >> 2, (counter + 210) >> 2, (counter + 20) >> 2, 1, 240);
}

/* The frame around a finished icon (0x415260 from 0x40ea3d / 0x40ee00): a
   one-pixel outline in the Ready green over the rectangle (x, y) ..
   (x + width - 1, y + height - 1), its right and bottom lines one pixel
   inside like every 0x415260 box. */
static void draw_ready_frame(Framebuffer *buffer, const HudAssets *assets, const Interface *interface, int x, int y)
{
    uint8_t green = ready_green(assets, interface);
    int right = x + ICON_WIDTH - 1, bottom = y + ICON_HEIGHT - 1;
    framebuffer_vline(buffer, &SCREEN_CLIP, x, y, bottom - y, green);
    framebuffer_hline(buffer, &SCREEN_CLIP, x, bottom - 1, right - x, green);
    framebuffer_vline(buffer, &SCREEN_CLIP, right - 1, y, bottom - y, green);
    framebuffer_hline(buffer, &SCREEN_CLIP, x, y, right - x, green);
}

/* "Ready" / "Hold" over a sidebar icon (BlitUIIcons 0x40e670): the colour font
   centred in the 60-pixel icon width, 16 pixels down (GL_DrawStringCentered
   0x4161d0). Its palette handle is rewritten every frame from the blink counter
   0x50b7c8 (0..40): entries 2..15 become (R, G, B) = (c + 20, c + 210, c + 20),
   a pulsing green; entry 1 keeps the black outline of FONTCOL.FPL. */
static void draw_icon_label(Framebuffer *buffer, const HudAssets *assets, const Interface *interface,
                            int x, int y, const char *text)
{
    const Font *font = assets->font_colour;
    uint8_t remap[256] = {0};
    remap[1] = palette_nearest_in_range(assets->palette, 0, 0, 0, 1, 240);
    uint8_t green = ready_green(assets, interface);
    for (int i = 2; i < 16; i++) remap[i] = green;
    int width = font_string_width(font, assets->font_map, text);
    int left = x + (ICON_WIDTH - width) / 2;
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        if (*p == ' ') {
            left += font->space_advance;
            continue;
        }
        const Glyph *glyph = font_glyph(font, assets->font_map, *p);
        if (glyph == NULL) continue;
        framebuffer_blit_remap(buffer, &SCREEN_CLIP, left, y + ICON_LABEL_Y, glyph->pixels, glyph->width, glyph->height, remap);
        left += glyph->width + font->spacing;
    }
}

/* ---- selection marks ---- */

/* A sprite at its plain top-left corner: the selection pass blits through
   BlitClipTImage (0x4188a0), which ignores the hot spot. */
static void blit_plain(Framebuffer *buffer, const GameData *data, int sprite, int x, int y)
{
    const Resource *sprites = game_data_sprites(data, buffer->true_colour);
    if (sprite == SPRITE_NONE || (size_t)sprite >= sprites->count) return;
    framebuffer_blit_image(buffer, &VIEW_CLIP, &sprites->images[sprite], x, y, NULL);
}

static const ResourceImage *sprite_image(const Framebuffer *buffer, const GameData *data, int sprite)
{
    static const ResourceImage EMPTY = {0};
    const Resource *sprites = game_data_sprites(data, buffer->true_colour);
    if (sprite == SPRITE_NONE || (size_t)sprite >= sprites->count) return &EMPTY;
    return &sprites->images[sprite];
}

/* The selection box of the display list pass (0x4115fe..0x411a19): the bar
   image of the box class at (left, top), the four corners 4 pixels below
   it (the right ones aligned to the bar's right edge, the bottom ones
   `height` lower), and the health line, two pixels thick on rows 1 and 2
   of the bar from left + 1, (bar width - 3) * hp / max hp long, red below
   a third, yellow below half, green otherwise (colours 0x50ee2c /
   0x50ee30 / 0x50ee24: nearest to 50/0/0, 55/55/0, 0/50/0 in 6 bits). */
static void draw_selection_box(Framebuffer *buffer, const GameData *data, int left, int top, int class, int hp, int max_hp)
{
    if (class < 0 || class >= SELECTION_CLASS_COUNT) class = 0;
    const SpriteIndex *index = &data->sprite_index;
    const ResourceImage *bar = sprite_image(buffer, data, index->health_bar[class]);
    const ResourceImage *top_right = sprite_image(buffer, data, index->selection_corner[1]);
    int right = left + bar->width - top_right->width;
    int bottom = top + SELECTION_HEIGHT[class] + 4 - top_right->height;
    blit_plain(buffer, data, index->health_bar[class], left, top);
    blit_plain(buffer, data, index->selection_corner[0], left, top + 4);
    blit_plain(buffer, data, index->selection_corner[1], right, top + 4);
    blit_plain(buffer, data, index->selection_corner[2], left, bottom);
    blit_plain(buffer, data, index->selection_corner[3], right, bottom);
    if (max_hp <= 0) max_hp = 1;
    int length = (bar->width - 3) * hp / max_hp;
    int red = palette_nearest_index(&data->palette, 50, 0, 0);
    int yellow = palette_nearest_index(&data->palette, 55, 55, 0);
    int green = palette_nearest_index(&data->palette, 0, 50, 0);
    uint8_t colour = (uint8_t)(hp < max_hp / 3 ? red : hp < max_hp / 2 ? yellow : green);
    /* 0x418a20 draws from left + 1 to left + 1 + length inclusive */
    framebuffer_hline(buffer, &VIEW_CLIP, left + 1, top + 1, length + 1, colour);
    framebuffer_hline(buffer, &VIEW_CLIP, left + 1, top + 2, length + 1, colour);
}

void hud_draw_selection(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data)
{
    const Side *side = &world->sides[interface->local_side];
    const SpriteIndex *index = &data->sprite_index;
    for (int i = 0; i < interface->selection.unit_count; i++) {
        const GameObject *object = side_object_const(side, interface->selection.units[i]);
        if (object->kind != OBJECT_UNIT) continue;
        const Unit *unit = &object->as.unit;
        const UnitTemplate *template = &data->templates.units[unit->template_index];
        int class = template->selection_class < SELECTION_CLASS_COUNT ? template->selection_class : 0;
        int x = (unit->x >> 16) - interface->view.scroll_x;
        int y = (unit->y >> 16) - (unit->altitude >> 16) - interface->view.scroll_y + VIEW_TOP;
        /* units: the bar centred on the unit, 5/8 of the box height above it,
           8 pixels more for infantry (0x4115ac) */
        int left = x - sprite_image(buffer, data, index->health_bar[class])->width / 2;
        int top = y - SELECTION_HEIGHT[class] * 5 / 8 - (template->infantry ? 8 : 0);
        draw_selection_box(buffer, data, left, top, class, unit->hit_points, template->hit_points);
        int digit_offset = 6;
        if (template->special_kind == KIND_HARVESTER) {
            /* seven cargo blobs 3 pixels apart below the box, full ones first (0x411a5b) */
            for (int blob = 0; blob < 7; blob++) {
                int sprite = blob < unit->cargo ? index->blob[1] : index->blob[0];
                blit_plain(buffer, data, sprite, left - 1 + 3 * (blob + 1), top + SELECTION_HEIGHT[class] - 1);
            }
            digit_offset = 10;
        }
        if (unit->group < 10) {
            /* the control group number in the lower left corner (0x411bed) */
            blit_plain(buffer, data, index->digit[unit->group], left + 2, top + SELECTION_HEIGHT[class] - digit_offset);
        }
    }
    if (interface->selection.building != NO_OBJECT) {
        const GameObject *object = side_object_const(side, interface->selection.building);
        if (object->kind == OBJECT_BUILDING) {
            const Building *building = &object->as.building;
            const BuildingTemplate *template = &data->templates.buildings[building->template_index];
            int class = template->selection_class < SELECTION_CLASS_COUNT ? template->selection_class : 0;
            /* buildings: the bar at the building's left edge and the top of its
               body image (the hot spot of image A of the display record, the
               base image when there is none), 6 pixels higher for silos and 12
               with a turret (0x411523..0x4115aa) */
            int left = (building->x >> 16) - interface->view.scroll_x;
            int top = (building->y >> 16) - interface->view.scroll_y + VIEW_TOP;
            int element = template->element;
            if (element >= 0 && element < MAX_GRAPHICS_ELEMENTS) {
                const ResourceImage *body = sprite_image(buffer, data, index->building_frame[element][0]);
                if (body->width == 0) body = sprite_image(buffer, data, index->building_base[element]);
                top -= body->hot_spot_y;
            }
            if (template->kind == BUILDING_KIND_SILO) top -= 6;
            if (template->turret_element != -1) top -= 12;
            draw_selection_box(buffer, data, left, top, class, building->hit_points, template->hit_points);
            const ResourceImage *top_right = sprite_image(buffer, data, index->selection_corner[1]);
            if (building->flags & BUILDING_PRIMARY) {
                /* the primary marker (num1, 0x411738) */
                blit_plain(buffer, data, index->digit[1], left + 2, top - top_right->height + SELECTION_HEIGHT[class] - 4);
            }
            /* refinery and silo fill (0x4117a1): 15 or 7 blobs 3 pixels apart
               below the box, full ones first, n = spice * 16 / capacity
               (refinery) or * 8 (silo), at most 15 / 7 */
            int total = template->kind == BUILDING_KIND_REFINERY ? 16 : template->kind == BUILDING_KIND_SILO ? 8 : 0;
            if (total > 0 && side->spice_capacity > 0) {
                int full = (int)((int64_t)side->spice * total / side->spice_capacity);
                if (full > total - 1) full = total - 1;
                for (int blob = 0; blob < total - 1; blob++) {
                    blit_plain(buffer, data, blob < full ? index->blob[1] : index->blob[0], left - 1 + 3 * (blob + 1),
                               top + SELECTION_HEIGHT[class] - 1);
                }
            }
            /* the repair spanner is drawn by the map pass on every repairing building */
        }
    }
}

/* ---- overlays ---- */

void hud_draw_overlays(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data)
{
    if (interface->cursor_mode == CURSOR_MODE_PLACE && interface->place_type >= 0) {
        const Side *side = &world->sides[interface->local_side];
        int template_index = building_house_version(world, side, interface->place_type);
        if (template_index >= 0) {
            const BuildingTemplate *template = &data->templates.buildings[template_index];
            int tile_x = (interface->hover_x + interface->view.scroll_x) / TILE_PIXELS;
            int tile_y = (interface->hover_y - VIEW_TOP + interface->view.scroll_y) / TILE_PIXELS;
            /* each cell shows its own fitness (0x410039): green on bare
               ground, the concrete mark on own slab, red where it cannot go */
            uint32_t mask = building_placement_mask(template);
            bool valid;
            uint16_t ok = interface_placement_cells(world, interface->local_side, template_index, tile_x, tile_y, &valid);
            for (int row = 0; row < 4; row++) {
                for (int column = 0; column < 4; column++) {
                    if (!((mask >> (row * 4 + column)) & 1u)) continue;
                    int cx = tile_x + column, cy = tile_y + row;
                    int sprite = data->sprite_index.placement_blocked;
                    if ((ok >> (row * 4 + column)) & 1u) {
                        const MapCell *cell = &world->map.cells[cy * world->map.width + cx];
                        sprite = (cell->flags & CELL_CONCRETE) ? data->sprite_index.placement_concrete : data->sprite_index.placement_ok;
                    }
                    blit_sprite(buffer, &VIEW_CLIP, data, sprite,
                                cx * TILE_PIXELS - interface->view.scroll_x, cy * TILE_PIXELS - interface->view.scroll_y + VIEW_TOP);
                }
            }
        }
    }
    if (interface->dragging) {
        int x0 = interface->drag_x, y0 = interface->drag_y, x1 = interface->hover_x, y1 = interface->hover_y;
        if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
        if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
        uint8_t colour = palette_nearest_index(&data->palette, 63, 63, 63);
        framebuffer_hline(buffer, &VIEW_CLIP, x0, y0, x1 - x0, colour);
        framebuffer_hline(buffer, &VIEW_CLIP, x0, y1, x1 - x0, colour);
        framebuffer_vline(buffer, &VIEW_CLIP, x0, y0, y1 - y0, colour);
        framebuffer_vline(buffer, &VIEW_CLIP, x1, y0, y1 - y0, colour);
    }
}

/* ---- the sidebar ---- */

void hud_build_grey_remap(HudAssets *assets, const Palette *palette)
{
    assets->grey_remap[0] = 0;
    for (int i = 1; i < 256; i++) {
        int grey = (palette->red[i] + palette->green[i] + palette->blue[i]) / 3 + 3;
        if (grey > 255) grey = 255;
        assets->grey_remap[i] = palette_nearest_in_range(palette, grey >> 2, grey >> 2, grey >> 2, 1, 240);
    }
}

/* The icon of a record in production (BlitUIIcons 0x40e670): the construction
   image holds a greyscale copy of the icon (0x41a810) and UpdateIconImage
   (0x40dba0) copies the coloured pixels back as a clock sweep from 12 o'clock. */
static void draw_icon_with_progress(Framebuffer *buffer, const GameData *data, const HudAssets *assets, int icon, int x, int y,
                                    int progress)
{
    const Resource *sprites = game_data_sprites(data, buffer->true_colour);
    if (icon == SPRITE_NONE || (size_t)icon >= sprites->count) return;
    const ResourceImage *image = &sprites->images[icon];
    if (image->pixels == NULL) return;
    bool paletted = buffer->true_colour && image->palette != NULL;
    double sweep = (double)progress * 360.0 / PROGRESS_COMPLETE;
    for (int row = 0; row < image->height; row++) {
        for (int column = 0; column < image->width; column++) {
            double dx = column - image->width / 2.0, dy = row - image->height / 2.0;
            double angle = atan2(dx, -dy) * 180.0 / 3.14159265358979;
            if (angle < 0) angle += 360.0;
            bool revealed = progress >= PROGRESS_COMPLETE || (progress > 0 && angle <= sweep);
            uint8_t value = image->pixels[row * image->width + column];
            int sx = x + column, sy = y + row;
            if (sx < 0 || sx >= SCREEN_WIDTH || sy < 0 || sy >= SCREEN_HEIGHT) continue;
            if (paletted) {
                /* 16-bit: the icon's own palette, greyed per channel where not yet revealed (0x41a810) */
                uint16_t colour = image->palette[value] & 0x7fff;
                if (!revealed) {
                    int grey = (((colour >> 10) & 31) + ((colour >> 5) & 31) + (colour & 31)) / 3 + 3;
                    if (grey > 31) grey = 31;
                    colour = (uint16_t)((grey << 10) | (grey << 5) | grey);
                }
                buffer->rgb[sy * SCREEN_WIDTH + sx] = colour;
            } else {
                framebuffer_put(buffer, sx, sy, revealed ? value : assets->grey_remap[value]);
            }
        }
    }
}

static void draw_icon(Framebuffer *buffer, const GameData *data, const HudAssets *assets, int icon, int x, int y, bool greyed)
{
    const Resource *sprites = game_data_sprites(data, buffer->true_colour);
    if (icon == SPRITE_NONE || (size_t)icon >= sprites->count) return;
    const ResourceImage *image = &sprites->images[icon];
    if (image->pixels == NULL) return;
    if (buffer->true_colour && image->palette != NULL) {
        if (greyed) framebuffer_blit_paletted_grey(buffer, &SCREEN_CLIP, x, y, image->pixels, image->width, image->height, image->palette);
        else framebuffer_blit_paletted(buffer, &SCREEN_CLIP, x, y, image->pixels, image->width, image->height, image->palette, false);
    } else if (greyed) {
        framebuffer_blit_remap(buffer, &SCREEN_CLIP, x, y, image->pixels, image->width, image->height, assets->shade->darken[16]);
    } else {
        framebuffer_blit_opaque(buffer, &SCREEN_CLIP, x, y, image->pixels, image->width, image->height);
    }
}

/* The credits counter (0x40cd80 / 0x40ccc0): eight digit cells of the
   UI_0to9 sprites from x 390 at the top of the screen, 10 px apart,
   leading zeros drawn with the blank cell, the value capped at 9,999,999. */
static void draw_credits(Framebuffer *buffer, const GameData *data, int value)
{
    const Resource *sprites = game_data_sprites(data, buffer->true_colour);
    if (value < 0) value = 0;
    if (value > 9999999) value = 9999999;
    int x = CREDITS_X;
    bool started = false;
    for (int divisor = 10000000; divisor >= 1; divisor /= 10) {
        int digit = value / divisor;
        value -= digit * divisor;
        if (digit != 0) started = true;
        int sprite = (started || divisor == 1) ? data->sprite_index.small_digit[digit] : data->sprite_index.small_digit[10];
        if (sprite != SPRITE_NONE && (size_t)sprite < sprites->count && sprites->images[sprite].pixels != NULL) {
            framebuffer_blit_image(buffer, &SCREEN_CLIP, &sprites->images[sprite], x, CREDITS_Y, NULL);
        }
        x += CREDITS_DIGIT_PITCH;
    }
}

static void draw_build_page(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                            const HudAssets *assets)
{
    const Side *side = &world->sides[interface->local_side];
    int list[TYPE_COUNT];
    int count = interface_buildable_buildings(world, interface->local_side, list, TYPE_COUNT);
    for (int row = 0; row < ICON_COLUMN_SIZE; row++) {
        int slot = interface->building_scroll + row;
        int y = ICON_COLUMN_Y + row * ICON_PITCH;
        if (slot >= count) {
            draw_icon(buffer, data, assets, data->sprite_index.blank_icon, BUILDING_COLUMN_X, y, false);
            continue;
        }
        int type = list[slot];
        int template_index = side->buildable_building[type];
        int icon = data->sprite_index.building_icon[template_index];
        if (side->building_build.type == type) {
            draw_icon_with_progress(buffer, data, assets, icon, BUILDING_COLUMN_X, y, side->building_build.progress);
            if (side->building_build.on_hold) {
                draw_icon_label(buffer, assets, interface, BUILDING_COLUMN_X, y, "Hold");
            } else if (side->building_build.progress >= PROGRESS_COMPLETE) {
                draw_icon_label(buffer, assets, interface, BUILDING_COLUMN_X, y, "Ready");
                draw_ready_frame(buffer, assets, interface, BUILDING_COLUMN_X, y);
            }
        } else if (side->building_build.type >= 0) {
            /* another building is in production: the greyscale copy (0x40ea62) */
            draw_icon_with_progress(buffer, data, assets, icon, BUILDING_COLUMN_X, y, 0);
        } else {
            draw_icon(buffer, data, assets, icon, BUILDING_COLUMN_X, y, false);
        }
    }
    count = interface_buildable_units(world, interface->local_side, list, TYPE_COUNT);
    for (int row = 0; row < ICON_COLUMN_SIZE; row++) {
        int slot = interface->unit_scroll + row;
        int y = ICON_COLUMN_Y + row * ICON_PITCH;
        if (slot >= count) {
            draw_icon(buffer, data, assets, data->sprite_index.blank_icon, UNIT_COLUMN_X, y, false);
            continue;
        }
        int template_index = list[slot];
        int icon = data->sprite_index.unit_icon[template_index];
        const ProductionRecord *record = NULL;
        for (int q = 0; q < UNIT_QUEUE_SLOTS; q++) {
            if (side->unit_queue[q].type == template_index) record = &side->unit_queue[q];
        }
        if (record != NULL) {
            draw_icon_with_progress(buffer, data, assets, icon, UNIT_COLUMN_X, y, record->progress);
            if (record->on_hold) draw_icon_label(buffer, assets, interface, UNIT_COLUMN_X, y, "Hold");
            else if (record->progress >= PROGRESS_COMPLETE) {
                draw_icon_label(buffer, assets, interface, UNIT_COLUMN_X, y, "Ready");
                draw_ready_frame(buffer, assets, interface, UNIT_COLUMN_X, y);
            }
        } else {
            /* 0x40ec7f: while its factory trains another unit the icon is the
               greyscale copy (0x41a810), and so is a palace item that is not
               charging; the others stay in colour */
            int kind = data->templates.units[template_index].special_kind;
            bool palace_item = kind == KIND_ORNITHOPTER || kind == KIND_DEATH_HAND || kind == KIND_SABOTEUR || kind == KIND_FREMEN;
            bool greyed = palace_item || !production_can_build_unit(world, side, template_index);
            draw_icon(buffer, data, assets, icon, UNIT_COLUMN_X, y, greyed);
        }
    }
}

static void draw_starport_page(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                               const HudAssets *assets)
{
    const Side *side = &world->sides[interface->local_side];
    int ordered = 0;
    for (int i = 0; i < MAX_UNIT_TEMPLATES; i++) ordered += side->starport_ordered[i];
    for (int slot = 0; slot < STARPORT_OFFERS; slot++) {
        int x = (slot & 1) ? UNIT_COLUMN_X : BUILDING_COLUMN_X;
        int y = ICON_COLUMN_Y + (slot / 2) * ICON_PITCH;
        int template_index = side->starport_offers[slot];
        if (template_index == 0xff) {
            draw_icon(buffer, data, assets, data->sprite_index.blank_icon, x, y, false);
            continue;
        }
        bool available = side->starport_stock[template_index] > 0 && !side->starport_order_pending && ordered < 6;
        draw_icon(buffer, data, assets, data->sprite_index.unit_icon[template_index], x, y, !available);
        if (side->starport_ordered[template_index] > 0) {
            blit_sprite(buffer, &SCREEN_CLIP, data, data->sprite_index.digit[side->starport_ordered[template_index] % 10], x + 4, y + 4);
        }
        char price[16];
        snprintf(price, sizeof price, "%d", side->starport_price[template_index]);
        hud_draw_text(buffer, assets, x + 4, y + ICON_HEIGHT - 14, price, 255);
    }
}

static void draw_upgrade_page(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                              const HudAssets *assets)
{
    const Side *side = &world->sides[interface->local_side];
    for (int slot = 0; slot < STARPORT_OFFERS; slot++) {
        int x = (slot & 1) ? UNIT_COLUMN_X : BUILDING_COLUMN_X;
        int y = ICON_COLUMN_Y + (slot / 2) * ICON_PITCH;
        int type = side->starport_upgrades[slot];
        if (type == 0xff) {
            draw_icon(buffer, data, assets, data->sprite_index.blank_icon, x, y, false);
            continue;
        }
        int template_index = building_house_version(world, side, type);
        if (template_index < 0) continue;
        int icon = data->sprite_index.building_icon[template_index];
        if (side->upgrade_build.type == type) {
            draw_icon_with_progress(buffer, data, assets, icon, x, y, side->upgrade_build.progress);
            if (side->upgrade_build.on_hold) draw_icon_label(buffer, assets, interface, x, y, "Hold");
        } else if (production_can_upgrade(world, side, type)) {
            draw_icon(buffer, data, assets, icon, x, y, false);
        } else {
            /* not upgradeable now: the greyscale copy (0x41a810, the panel 0x40f090) */
            draw_icon_with_progress(buffer, data, assets, icon, x, y, 0);
        }
    }
}

static const char *text_of(const GameData *data, const char *key, const char *fallback)
{
    int row = uib_find_key_nocase(&data->text, key);
    return row >= 0 ? data->text.entries[row].value : fallback;
}

/* The score panel of the map toggle (0x40d460): the plain radar frame, the
   headings UI_Name / UI_Score, then one row per listed side 12 pixels apart
   from 20 below the top: the name on the left and the units plus buildings
   it destroyed right-aligned to the frame's right edge, in the side's text
   colour (palette 128 + colour * 16 + 9). Outside network games the rows
   are the local side under the player's name and every active computer
   opponent as "Computer" (0x40d685 .. 0x40d6eb); other sides get no row. */
static void draw_score_panel(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                             const HudAssets *assets)
{
    blit_image(buffer, &SCREEN_CLIP, &assets->ui->singles[UI_SINGLE_RADAR_FRAME_FIRST + 3], RADAR_X, RADAR_Y);
    const Font *font = assets->font;
    uint8_t heading = palette_nearest_in_range(assets->palette, 0xc8 >> 2, 0xc8 >> 2, 0xdc >> 2, 1, 128);
    int right = RADAR_X + RADAR_SIZE - 4;
    hud_draw_text(buffer, assets, RADAR_X + 4, RADAR_Y + 4, text_of(data, "UI_Name", "Name"), heading);
    const char *score_heading = text_of(data, "UI_Score", "Score");
    hud_draw_text(buffer, assets, right - font_string_width(font, assets->font_map, score_heading), RADAR_Y + 4, score_heading, heading);
    int y = RADAR_Y + 20;
    for (int s = 0; s < SIDE_COUNT; s++) {
        const Side *side = &world->sides[s];
        if (!side->active) continue;
        if (s != interface->local_side && !world->opponents[s].active) continue;
        uint8_t colour = (uint8_t)(128 + (side->colour & 7) * 16 + 9);
        const char *name = s == interface->local_side && assets->player_name != NULL && assets->player_name[0]
                         ? assets->player_name : text_of(data, "UI_Computer", "Computer");
        hud_draw_text(buffer, assets, RADAR_X + 4, y, name, colour);
        char score[16];
        snprintf(score, sizeof score, "%d", side->enemy_units_destroyed + side->enemy_buildings_destroyed);
        hud_draw_text(buffer, assets, right - font_string_width(font, assets->font_map, score), y, score, colour);
        y += 12;
    }
}

/* The minimap pixels, the units on it and the view rectangle. */
static void draw_radar_map(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data)
{
    const Radar *radar = &world->radar;
    int offset_x = RADAR_X + (RADAR_SIZE - radar->width) / 2;
    int offset_y = RADAR_Y + (RADAR_SIZE - radar->height) / 2;
    for (int y = 0; y < radar->height; y++) {
        for (int x = 0; x < radar->width; x++) {
            framebuffer_put(buffer, offset_x + x, offset_y + y, radar->visible[y * radar->width + x]);
        }
    }
    for (int s = 0; s < SIDE_COUNT; s++) {
        const Side *owner = &world->sides[s];
        for (uint16_t i = side_first(owner, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(owner, i)->next) {
            const Unit *unit = &side_object_const(owner, i)->as.unit;
            if (!map_contains(&world->map, unit->tile_x, unit->tile_y)) continue;
            if (!shroud_is_revealed(&world->map.cells[unit->tile_y * world->map.width + unit->tile_x])) continue;
            if ((unit->flags & UNIT_AIR) && data->templates.units[unit->template_index].special_kind != KIND_ORNITHOPTER) continue;
            framebuffer_put(buffer, offset_x + unit->tile_x, offset_y + unit->tile_y, radar->colours.side[s]);
        }
    }
    int view_x = offset_x + interface->view.scroll_x / TILE_PIXELS, view_y = offset_y + interface->view.scroll_y / TILE_PIXELS;
    int view_w = VIEW_WIDTH / TILE_PIXELS, view_h = VIEW_HEIGHT / TILE_PIXELS;
    uint8_t white = palette_nearest_index(&data->palette, 63, 63, 63);
    ClipRect radar_clip = {offset_x, offset_y, offset_x + radar->width, offset_y + radar->height};
    framebuffer_hline(buffer, &radar_clip, view_x, view_y, view_w, white);
    framebuffer_hline(buffer, &radar_clip, view_x, view_y + view_h, view_w, white);
    framebuffer_vline(buffer, &radar_clip, view_x, view_y, view_h, white);
    framebuffer_vline(buffer, &radar_clip, view_x + view_w, view_y, view_h, white);
}

/* One 5:5:5 channel of ColourFadeIn: (emblem * step + under * (64 - step)) / 64. */
static uint16_t blend15(uint16_t under, uint16_t emblem, int weight)
{
    uint16_t result = 0;
    for (int shift = 0; shift <= 10; shift += 5) {
        int a = (under >> shift) & 31, b = (emblem >> shift) & 31;
        result |= (uint16_t)(((b * weight + a * (64 - weight)) / 64) << shift);
    }
    return result;
}

/* The emblem fading in over the last radar picture (16-bit only; the 8-bit
   path of 0x40d200 blits it plainly). The original blends into a screen it
   does not redraw, so the picture under step n is already the blend of
   steps 1..n-1; replaying those steps over the redrawn map gives the same
   result. */
static void draw_radar_fade(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                            const ResourceImage *emblem)
{
    static uint16_t under[RADAR_SIZE * RADAR_SIZE * 4];
    int width = emblem->width, height = emblem->height;
    if (width * height > (int)(sizeof under / sizeof under[0])) {
        blit_image(buffer, &SCREEN_CLIP, emblem, RADAR_X, RADAR_Y);
        return;
    }
    if (interface->radar_seen) {
        blit_image(buffer, &SCREEN_CLIP, emblem, RADAR_X, RADAR_Y);
        draw_radar_map(buffer, interface, world, data);
    } else {
        ClipRect area = {RADAR_X, RADAR_Y, RADAR_X + width, RADAR_Y + height};
        framebuffer_fill(buffer, &area, RADAR_X, RADAR_Y, width, height, 0);
    }
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) under[y * width + x] = buffer->rgb[(RADAR_Y + y) * SCREEN_WIDTH + RADAR_X + x];
    }
    blit_image(buffer, &SCREEN_CLIP, emblem, RADAR_X, RADAR_Y);
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            uint16_t *pixel = &buffer->rgb[(RADAR_Y + y) * SCREEN_WIDTH + RADAR_X + x];
            uint16_t picture = under[y * width + x];
            for (int step = 1; step <= interface->radar_fade_step; step++) picture = blend15(picture, *pixel, step);
            *pixel = picture;
        }
    }
}

static void draw_radar(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                       const HudAssets *assets)
{
    const Side *side = &world->sides[interface->local_side];
    bool outpost = false;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(side, i)->next) {
        if (data->templates.buildings[side_object_const(side, i)->as.building.template_index].kind == BUILDING_KIND_OUTPOST) outpost = true;
    }
    if (interface->map_toggle) {
        draw_score_panel(buffer, interface, world, data, assets);
        return;
    }
    int frame_index = UI_SINGLE_RADAR_FRAME_FIRST + (side->house < 3 ? side->house : 3);
    const ResourceImage *emblem = &assets->ui->singles[frame_index];
    if (outpost && side->power_ratio >= 100) {
        blit_image(buffer, &SCREEN_CLIP, emblem, RADAR_X, RADAR_Y);
        draw_radar_map(buffer, interface, world, data);
    } else if (buffer->true_colour && interface->radar_fade_step > 0 && emblem->pixels != NULL) {
        draw_radar_fade(buffer, interface, world, data, emblem);
    } else {
        blit_image(buffer, &SCREEN_CLIP, emblem, RADAR_X, RADAR_Y);
    }
}

/* The power bar (0x40d070): the background image, then the bar image of the
   level cut to `ratio` pixels from the bottom (the ratio is the supply as a
   percentage of the demand, at most the 200-pixel image height): red at
   50 % or less, yellow below 100 %, green from 100 %. */
static void draw_power_bar(Framebuffer *buffer, const World *world, const Interface *interface, const HudAssets *assets)
{
    const Side *side = &world->sides[interface->local_side];
    blit_image(buffer, &SCREEN_CLIP, &assets->ui->singles[UI_SINGLE_POWER_BACK], POWER_BAR_X, POWER_BAR_Y);
    int ratio = side->power_ratio;
    if (ratio <= 0) return;
    const ResourceImage *bar = &assets->ui->singles[ratio >= 100 ? UI_SINGLE_POWER_GREEN : ratio > 50 ? UI_SINGLE_POWER_YELLOW
                                                                                                         : UI_SINGLE_POWER_RED];
    if (bar->pixels == NULL) return;
    int height = ratio < bar->height ? ratio : bar->height;
    ClipRect clip = {POWER_BAR_X, POWER_BAR_Y + bar->height - height, POWER_BAR_X + bar->width, POWER_BAR_Y + bar->height};
    framebuffer_blit_image(buffer, &clip, bar, POWER_BAR_X, POWER_BAR_Y, NULL);
}

static const char *message_text(GameMessage message)
{
    switch (message) {
    case MESSAGE_BUILD_READY: return "Construction complete";
    case MESSAGE_UNIT_READY: return "Unit ready";
    case MESSAGE_BUILDING: return "Building";
    case MESSAGE_TRAINING: return "Training";
    case MESSAGE_ON_HOLD: return "On hold";
    case MESSAGE_CANCELLED: return "Cancelled";
    case MESSAGE_LOW_MONEY: return "Insufficient funds";
    case MESSAGE_LOW_POWER: return "Low power";
    case MESSAGE_POWER_DOWN: return "Power down";
    case MESSAGE_POWER_UP: return "Power restored";
    case MESSAGE_RADAR_ONLINE: return "Radar online";
    case MESSAGE_SILOS_NEEDED: return "Silos needed";
    case MESSAGE_NEW_OPTIONS: return "New construction options";
    case MESSAGE_CANT_BUILD: return "Cannot build there";
    case MESSAGE_FRIGATE_IN: return "Frigate arriving";
    case MESSAGE_REINFORCE: return "Reinforcements have arrived";
    case MESSAGE_PORT_ORDER: return "Starport order placed";
    case MESSAGE_SELL: return "Building sold";
    case MESSAGE_BUILDING_LOST: return "Building lost";
    case MESSAGE_CAPTURE: return "Building captured";
    case MESSAGE_UNIT_LOST: return "Unit lost";
    case MESSAGE_UNDER_ATTACK: return "Base under attack";
    case MESSAGE_HARVESTER_ATTACKED: return "Harvester under attack";
    default: return NULL;
    }
}

void hud_draw_sidebar(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                      const HudAssets *assets)
{
    const Side *side = &world->sides[interface->local_side];
    /* the interface frame: sidebar and top bar from the background image */
    if (buffer->true_colour && assets->background16 != NULL) {
        /* UIBB.R16: the 16-bit frame */
        framebuffer_copy_rect15(buffer, assets->background16, VIEW_WIDTH, 0, SCREEN_WIDTH - VIEW_WIDTH, SCREEN_HEIGHT);
        framebuffer_copy_rect15(buffer, assets->background16, 0, 0, VIEW_WIDTH, VIEW_TOP);
    } else {
        framebuffer_copy_rect(buffer, assets->background, VIEW_WIDTH, 0, SCREEN_WIDTH - VIEW_WIDTH, SCREEN_HEIGHT);
        framebuffer_copy_rect(buffer, assets->background, 0, 0, VIEW_WIDTH, VIEW_TOP);
    }
    draw_radar(buffer, interface, world, data, assets);
    draw_power_bar(buffer, world, interface, assets);
    for (int b = 0; b < UI_BUTTON_COUNT; b++) {
        if (!interface_button_visible(interface, b)) continue;
        const UiButtonImages *button = &assets->ui->buttons[b];
        bool down = interface->pressed_button == b
                 || (b == UI_BUTTON_REPAIR && interface->cursor_mode == CURSOR_MODE_REPAIR)
                 || (b == UI_BUTTON_SELL && interface->cursor_mode == CURSOR_MODE_SELL)
                 || (b == UI_BUTTON_MAP && interface->map_toggle);
        blit_image(buffer, &SCREEN_CLIP, down ? &button->down : &button->up, button->x, button->y);
    }
    switch (interface->sidebar_page) {
    case PAGE_STARPORT: draw_starport_page(buffer, interface, world, data, assets); break;
    case PAGE_UPGRADE: draw_upgrade_page(buffer, interface, world, data, assets); break;
    default: draw_build_page(buffer, interface, world, data, assets); break;
    }
    draw_credits(buffer, data, side->spice + side->cash);
    char text[32];
    if (world->mission_timer >= 0) {
        int seconds = world->mission_timer / 25;
        snprintf(text, sizeof text, "%02d:%02d", seconds / 60, seconds % 60);
        hud_draw_text(buffer, assets, 420, 24, text, 255);
    }
    int line = 0;
    for (int i = 0; i < 4; i++) {
        const char *message = message_text(interface->message_log[i]);
        if (interface->message_log[i] == MESSAGE_TEXT && interface->message_text_id[i] >= 0
            && (size_t)interface->message_text_id[i] < data->text.count) {
            message = data->text.entries[interface->message_text_id[i]].value;
        }
        if (message == NULL || interface->message_age[i] > MESSAGE_LIFETIME) continue;
        hud_draw_text(buffer, assets, 8, VIEW_TOP + 4 + line * 20, message, 255);
        line++;
    }
    if (world->won || world->lost) {
        const ResourceImage *banner = &assets->ui->singles[world->won ? UI_SINGLE_BANNER_ACCOMPLISHED : UI_SINGLE_BANNER_FAILED];
        blit_image(buffer, &SCREEN_CLIP, banner, (VIEW_WIDTH - banner->width) / 2, VIEW_TOP + 120);
        if (world->campaign.end_countdown <= 0) {
            hud_draw_text(buffer, assets, (VIEW_WIDTH - 120) / 2, VIEW_TOP + 170, "Press Enter to continue", 255);
        }
    }
}

void hud_draw_cursor(Framebuffer *buffer, const Interface *interface, const GameData *data, const uint8_t *remap)
{
    size_t sprite = (size_t)interface->cursor_id * 8 + (size_t)interface->cursor_frame;
    const Resource *cursors = game_data_cursors(data, buffer->true_colour);
    if (sprite >= cursors->count) return;
    const ResourceImage *image = &cursors->images[sprite];
    if (image->pixels == NULL) {
        sprite = (size_t)interface->cursor_id * 8;
        image = &cursors->images[sprite];
    }
    if (image->pixels == NULL) return;
    /* MOUSE.R8 cursors are cropped from 48 x 48 cells centred on the pointer: the hot
       spot is the crop offset (negative), so the cell's origin is the pointer minus 24 */
    int x = interface->hover_x - CURSOR_CELL_HALF - image->hot_spot_x;
    int y = interface->hover_y - CURSOR_CELL_HALF - image->hot_spot_y;
    if (buffer->true_colour) framebuffer_blit_image(buffer, &SCREEN_CLIP, image, x, y, NULL);
    else if (remap != NULL) framebuffer_blit_remap(buffer, &SCREEN_CLIP, x, y, image->pixels, image->width, image->height, remap);
    else framebuffer_blit_transparent(buffer, &SCREEN_CLIP, x, y, image->pixels, image->width, image->height);
}
