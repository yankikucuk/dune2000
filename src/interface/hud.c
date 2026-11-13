#include "interface/hud.h"
#include "core/building.h"
#include "core/credits.h"
#include "core/production.h"
#include "core/shroud.h"
#include "core/unit.h"
#include "render/image_blit.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define COLOUR_BLACK 0
#define POWER_BAR_HEIGHT 200


static const ClipRect SCREEN_CLIP = {0, 0, SCREEN_WIDTH, SCREEN_HEIGHT};
#define CURSOR_CELL_HALF 24

/* Interface pictures (UI_ENG.R8 / .R16) in either depth. */
static void blit_image(Framebuffer *buffer, const ClipRect *clip, const ResourceImage *image, int x, int y)
{
    framebuffer_blit_image(buffer, clip, image, x, y, NULL);
}


/* ---- text ---- */

/* The only clipping of BlitFontChar (0x419f90) and BlitFontCharRamp
   (0x41a0a0): the whole glyph is skipped when it would end at or past the
   right edge (`>=`) or past the bottom. They test neither the left nor the
   top edge; the port clips those per pixel instead of writing outside. */
static bool glyph_fits(int x, int y, const Glyph *glyph)
{
    return x + glyph->width < SCREEN_WIDTH && y + glyph->height <= SCREEN_HEIGHT;
}

void hud_draw_text(Framebuffer *buffer, const HudAssets *assets, int x, int y, const char *text, uint8_t colour)
{
    const Font *font = assets->font;
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        if (assets->font_map[*p] == ' ') {     /* the mapped character decides (0x415dd5) */
            x += font->space_advance;
            continue;
        }
        const Glyph *glyph = font_glyph(font, assets->font_map, *p);
        if (glyph == NULL) {
            x += font->spacing;
            continue;
        }
        if (glyph_fits(x, y, glyph)) {
            framebuffer_blit_mono(buffer, &SCREEN_CLIP, x, y, glyph->pixels, glyph->width, glyph->height, colour);
        }
        x += glyph->width + font->spacing;
    }
}

HudPen hud_pen(const HudAssets *assets, int red, int green, int blue)
{
    HudPen pen = {palette_nearest_index(assets->palette, red >> 2, green >> 2, blue >> 2), rgb15(red, green, blue)};
    return pen;
}

/* One pixel of a pen; the original's shapes and glyphs do not clip, the
   port leaves out what lies outside the screen. */
static void put_pen(Framebuffer *buffer, int x, int y, HudPen pen)
{
    if (x < 0 || x >= SCREEN_WIDTH || y < 0 || y >= SCREEN_HEIGHT) return;
    if (buffer->true_colour) buffer->rgb[y * SCREEN_WIDTH + x] = pen.pixel;
    else buffer->pixels[y * SCREEN_WIDTH + x] = pen.index;
}

void hud_draw_text_pen(Framebuffer *buffer, const HudAssets *assets, int x, int y, const char *text, HudPen pen)
{
    const Font *font = assets->font;
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        if (assets->font_map[*p] == ' ') {
            x += font->space_advance;
            continue;
        }
        const Glyph *glyph = font_glyph(font, assets->font_map, *p);
        if (glyph == NULL) {
            x += font->spacing;
            continue;
        }
        if (glyph_fits(x, y, glyph)) {    /* BlitFontChar 0x419f90 */
            for (int row = 0; row < glyph->height; row++) {
                for (int column = 0; column < glyph->width; column++) {
                    if (glyph->pixels[row * glyph->width + column] != 0) put_pen(buffer, x + column, y + row, pen);
                }
            }
        }
        x += glyph->width + font->spacing;
    }
}

void hud_draw_text_colour(Framebuffer *buffer, const HudAssets *assets, int x, int y, const char *text)
{
    const Font *font = assets->font_colour;
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        if (assets->font_map[*p] == ' ') {
            x += font->space_advance;
            continue;
        }
        const Glyph *glyph = font_glyph(font, assets->font_map, *p);
        if (glyph == NULL) {
            x += font->spacing;
            continue;
        }
        if (glyph_fits(x, y, glyph)) {
            for (int row = 0; row < glyph->height; row++) {
                for (int column = 0; column < glyph->width; column++) {
                    uint8_t value = glyph->pixels[row * glyph->width + column] & 15;
                    int sx = x + column, sy = y + row;
                    if (value == 0 || sx < 0 || sy < 0) continue;
                    if (buffer->true_colour) buffer->rgb[sy * SCREEN_WIDTH + sx] = assets->font_colour_ramp16[value];
                    else buffer->pixels[sy * SCREEN_WIDTH + sx] = assets->font_colour_remap[value];
                }
            }
        }
        x += glyph->width + font->spacing;
    }
}

/* The pulsing green of "READY" / "HOLD" and the ready frame (0x40e700 ..
   0x40e7cd): the build page's blink counter 0x50b7c8 runs 0..40, stepped
   each time the page is drawn; (R, G, B) = (c + 20, c + 210, c + 20),
   in 8-bit mode the nearest of palette entries 2..255 (0x419d90 with
   0, 0, 1), in 16-bit mode the exact colour (0x4174f0). */
typedef struct ReadyGreen {
    uint8_t index;
    uint16_t rgb;
} ReadyGreen;

static ReadyGreen ready_green(const HudAssets *assets, const Interface *interface)
{
    int counter = interface->build_blink;
    ReadyGreen green = {palette_nearest_in_range(assets->palette, (counter + 20) >> 2, (counter + 210) >> 2, (counter + 20) >> 2, 2, 256),
                        rgb15(counter + 20, counter + 210, counter + 20)};
    return green;
}

/* The text of a key as GetTextString (0x475f90 / 0x475ff0) gives it: the
   first key that matches without regard to case, and entry 0 when none
   does ("Hold" gives "HOLD" and "Ready" "READY" with the shipped
   text.uib). */
static const char *text_or_first(const GameData *data, const char *key)
{
    if (data->text.count == 0) return NULL;
    int row = uib_find_key_nocase(&data->text, key);
    return data->text.entries[row >= 0 ? row : 0].value;
}

static void put_ready(Framebuffer *buffer, const ClipRect *clip, int x, int y, uint8_t index, uint16_t rgb)
{
    if (x < clip->left || x >= clip->right || y < clip->top || y >= clip->bottom) return;
    if (buffer->true_colour) buffer->rgb[y * SCREEN_WIDTH + x] = rgb;
    else buffer->pixels[y * SCREEN_WIDTH + x] = index;
}

/* The frame around a finished icon (0x415260 from 0x40ea3d / 0x40ee00): a
   one-pixel outline in the Ready green over the rectangle (x, y) ..
   (x + width - 1, y + height - 1), its right and bottom lines one pixel
   inside like every 0x415260 box. */
static void draw_ready_frame(Framebuffer *buffer, const ClipRect *clip, const HudAssets *assets, const Interface *interface, int x, int y)
{
    ReadyGreen green = ready_green(assets, interface);
    int right = x + ICON_WIDTH - 1, bottom = y + ICON_HEIGHT - 1;
    for (int row = y; row < bottom; row++) {
        put_ready(buffer, clip, x, row, green.index, green.rgb);
        put_ready(buffer, clip, right - 1, row, green.index, green.rgb);
    }
    for (int column = x; column < right; column++) {
        put_ready(buffer, clip, column, y, green.index, green.rgb);
        put_ready(buffer, clip, column, bottom - 1, green.index, green.rgb);
    }
}

/* "HOLD" / "READY" over a build page icon (BlitUIIcons 0x40e989, 0x40e9e1,
   0x40ed49, 0x40eda4): GetTextString of the key "Hold" / "Ready" in the
   colour font (slot 0x50ee20 = 1) centred in the 60-pixel icon width with
   (60 - width) >> 1, 16 pixels down (GL_DrawStringCentered 0x4161d0). Its
   palette handle 0x510134 is rewritten every frame from the blink counter
   0x50b7c8: entries 2..15 become the pulsing green; entry 1 keeps the
   black outline of FONTCOL.FPL. */
static void draw_icon_label(Framebuffer *buffer, const ClipRect *clip, const HudAssets *assets, const GameData *data,
                            const Interface *interface, int x, int y, const char *key)
{
    const char *text = text_or_first(data, key);
    if (text == NULL) return;
    const Font *font = assets->font_colour;
    uint8_t black = palette_nearest_in_range(assets->palette, 0, 0, 0, 1, 240);
    ReadyGreen green = ready_green(assets, interface);
    int width = font_string_width(font, assets->font_map, text);
    int left = x + (int)((unsigned)(ICON_WIDTH - width) >> 1);
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        if (*p == ' ') {
            left += font->space_advance;
            continue;
        }
        const Glyph *glyph = font_glyph(font, assets->font_map, *p);
        if (glyph == NULL) continue;
        for (int row = 0; row < glyph->height; row++) {
            for (int column = 0; column < glyph->width; column++) {
                uint8_t value = glyph->pixels[row * glyph->width + column];
                if (value == 0 || value >= 16) continue;
                if (value == 1) put_ready(buffer, clip, left + column, y + ICON_LABEL_Y + row, black, 0);
                else put_ready(buffer, clip, left + column, y + ICON_LABEL_Y + row, green.index, green.rgb);
            }
        }
        left += glyph->width + font->spacing;
    }
}

/* ---- the sidebar ---- */

void hud_build_grey_remap(HudAssets *assets, const Palette *palette)
{
    /* 0x4a074f .. 0x4a0788: every entry, 0 included, matched with
       0x419d90(g, g, g, palette, 0, 0, 1), which skips entries 0 and 1;
       g = (uint8_t)((R8 + G8 + B8) / 6) >> 2, plus 3 (imul 0x2aaaaaab) */
    for (int i = 0; i < 256; i++) {
        int sixth = (palette->red[i] + palette->green[i] + palette->blue[i]) / 6;
        int grey = ((uint8_t)sixth >> 2) + 3;
        assets->grey_remap[i] = palette_nearest_in_range(palette, grey, grey, grey, 2, 256);
    }
}
/* The tangent table of the production clock (0x6d1ce8, filled at
   0x432ef2): entry k = tan(k * 2 pi / 360) * 256, truncated, for k
   0..89, and entry 90 a copy of entry 89; computed in extended precision
   as the x87 does. */
static const uint16_t *sweep_tangents(void)
{
    static uint16_t table[91];
    static bool built = false;
    if (!built) {
        for (int k = 0; k < 90; k++) {
            long double angle = (long double)k * 6.283185307179586 * 0.002777777777777778;
            table[k] = (uint16_t)(long)(tanl(angle) * 256.0L);
        }
        table[90] = table[89];
        built = true;
    }
    return table;
}

static int sweep_span(int step, int tangent, int half)
{
    int span = (step * tangent) >> 8;
    return span > half ? half : span;
}

/* Whether UpdateIconImage (0x40dba0) has copied the pixel (x, y) of an
   icon back in colour once the sweep reached `angle` degrees (progress
   >> 6). The routine works quadrant by quadrant with the 8.8 tangents,
   row by row from the centre (cx = width / 2, cy = height / 2): the upper
   right quarter on rows cy - i (i 1 .. cy - 1) from cx to cx + i tan a;
   the lower right on rows cy + j - 1 (j 1 .. cy - 1) between
   cx + j tan(180 - a) and cx + j tan 89; the lower left on the same rows
   from cx - j tan(a - 180) to cx; the upper left on rows cy - i from
   cx - i tan 89 to cx - i tan(360 - a). The top row and the last rows
   below cy + cy - 2 are never reached. */
bool hud_sweep_revealed(int x, int y, int width, int height, int angle)
{
    const uint16_t *tangent = sweep_tangents();
    int cx = width / 2, cy = height / 2;
    if (y <= cy && y >= 1) {
        int i = cy - y;
        if (i >= 1 && x >= cx) {
            int to = angle < 90 ? tangent[angle] : tangent[89];
            if (x < cx + sweep_span(i, to, cx)) return true;
        }
        if (angle > 270 && x < cx) {
            int to = angle < 360 ? tangent[360 - angle] : tangent[0];
            if (x >= cx - sweep_span(i, tangent[89], cx) && x < cx - sweep_span(i, to, cx)) return true;
        }
    }
    int j = y - cy + 1;
    if (j >= 1 && j <= cy - 1) {
        if (angle > 90 && x >= cx) {
            int from = angle < 180 ? tangent[180 - angle] : tangent[0];
            if (x >= cx + sweep_span(j, from, cx) && x < cx + sweep_span(j, tangent[89], cx)) return true;
        }
        if (angle > 180 && x < cx) {
            int to = angle < 270 ? tangent[angle - 180] : tangent[89];
            if (x >= cx - sweep_span(j, to, cx)) return true;
        }
    }
    return false;
}

/* The icon of a record in production (BlitUIIcons 0x40e670): the construction
   image holds a greyscale copy of the icon (0x41a810) and UpdateIconImage
   (0x40dba0) copies the coloured pixels back as a clock sweep from 12 o'clock. */
static void draw_icon_with_progress(Framebuffer *buffer, const ClipRect *clip, const GameData *data, const HudAssets *assets, int icon, int x, int y,
                                    int progress)
{
    const Resource *sprites = game_data_sprites(data, buffer->true_colour);
    if (icon == SPRITE_NONE || (size_t)icon >= sprites->count) return;
    const ResourceImage *image = &sprites->images[icon];
    if (image->pixels == NULL) return;
    bool paletted = buffer->true_colour && image->palette != NULL;
    int angle = (uint16_t)progress >> 6;    /* degrees, 0x40e883 */
    for (int row = 0; row < image->height; row++) {
        for (int column = 0; column < image->width; column++) {
            bool revealed = hud_sweep_revealed(column, row, image->width, image->height, angle);
            uint8_t value = image->pixels[row * image->width + column];
            int sx = x + column, sy = y + row;
            if (sx < clip->left || sx >= clip->right || sy < clip->top || sy >= clip->bottom) continue;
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

static void draw_icon(Framebuffer *buffer, const ClipRect *clip, const GameData *data, const HudAssets *assets, int icon, int x, int y, bool greyed)
{
    const Resource *sprites = game_data_sprites(data, buffer->true_colour);
    if (icon == SPRITE_NONE || (size_t)icon >= sprites->count) return;
    const ResourceImage *image = &sprites->images[icon];
    if (image->pixels == NULL) return;
    if (buffer->true_colour && image->palette != NULL) {
        if (greyed) framebuffer_blit_paletted_grey(buffer, clip, x, y, image->pixels, image->width, image->height, image->palette);
        else framebuffer_blit_paletted(buffer, clip, x, y, image->pixels, image->width, image->height, image->palette, false);
    } else if (greyed) {
        /* 0x41a810 8 -> 8: every pixel through the grey table 0x510300 (the
           icons have no index-0 pixels, so skipping them changes nothing) */
        framebuffer_blit_remap(buffer, clip, x, y, image->pixels, image->width, image->height, assets->grey_remap);
    } else {
        framebuffer_blit_opaque(buffer, clip, x, y, image->pixels, image->width, image->height);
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

/* The rows a column of the build page shows (BlitUIIcons 0x40e6cc ..
   0x40e6fc): normally four icons from the scroll position; in the frame
   the scroll moved (the position drawn last frame, 0x50efb8 / 0x50efbc,
   differs) the column is drawn half an icon higher with one icon more,
   from the icon before the new position when it moved down, so the
   icons pass through the half-way point. */
typedef struct IconColumn {
    int first;          /* list slot of the first row */
    int top;            /* y of the first row */
    int rows;
    ClipRect clip;      /* the column's four rows */
} IconColumn;

static IconColumn icon_column(int x, int scroll, int scroll_drawn)
{
    IconColumn column = {scroll, ICON_COLUMN_Y, ICON_COLUMN_SIZE,
                         {x, ICON_COLUMN_Y, x + ICON_WIDTH, ICON_COLUMN_Y + ICON_COLUMN_SIZE * ICON_PITCH}};
    if (scroll == scroll_drawn) return column;
    column.top -= ICON_HEIGHT / 2;
    column.rows++;
    if (scroll_drawn < scroll) column.first--;
    return column;
}

static void draw_building_column(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                                 const HudAssets *assets)
{
    const Side *side = &world->sides[interface->local_side];
    int list[TYPE_COUNT];
    int count = interface_buildable_buildings(world, interface->local_side, list, TYPE_COUNT);
    IconColumn column = icon_column(BUILDING_COLUMN_X, interface->building_scroll, interface->building_scroll_drawn);
    const ClipRect *clip = &column.clip;
    for (int row = 0; row < column.rows; row++) {
        int slot = column.first + row;
        int y = column.top + row * ICON_PITCH;
        if (slot < 0 || slot >= count) {
            draw_icon(buffer, clip, data, assets, data->sprite_index.blank_icon, BUILDING_COLUMN_X, y, false);
            continue;
        }
        int type = list[slot];
        int template_index = side->buildable_building[type];
        int icon = data->sprite_index.building_icon[template_index];
        if (side->building_build.type == type) {
            draw_icon_with_progress(buffer, clip, data, assets, icon, BUILDING_COLUMN_X, y, side->building_build.progress);
            /* no labels while the column is drawn half-way (0x40e94e); the
               two tests are apart, so a held finished record shows both */
            if (column.top == ICON_COLUMN_Y && side->building_build.on_hold) {
                draw_icon_label(buffer, clip, assets, data, interface, BUILDING_COLUMN_X, y, "Hold");
            }
            if (column.top == ICON_COLUMN_Y && side->building_build.progress >= PROGRESS_COMPLETE) {
                draw_icon_label(buffer, clip, assets, data, interface, BUILDING_COLUMN_X, y, "Ready");
                draw_ready_frame(buffer, clip, assets, interface, BUILDING_COLUMN_X, y);
            }
        } else if (side->building_build.type >= 0) {
            /* another building is in production: the greyscale copy (0x40ea62) */
            draw_icon_with_progress(buffer, clip, data, assets, icon, BUILDING_COLUMN_X, y, 0);
        } else {
            draw_icon(buffer, clip, data, assets, icon, BUILDING_COLUMN_X, y, false);
        }
    }
}

static void draw_unit_column(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                             const HudAssets *assets)
{
    const Side *side = &world->sides[interface->local_side];
    int list[TYPE_COUNT];
    int count = interface_buildable_units(world, interface->local_side, list, TYPE_COUNT);
    IconColumn column = icon_column(UNIT_COLUMN_X, interface->unit_scroll, interface->unit_scroll_drawn);
    const ClipRect *clip = &column.clip;
    for (int row = 0; row < column.rows; row++) {
        int slot = column.first + row;
        int y = column.top + row * ICON_PITCH;
        if (slot < 0 || slot >= count) {
            draw_icon(buffer, clip, data, assets, data->sprite_index.blank_icon, UNIT_COLUMN_X, y, false);
            continue;
        }
        int template_index = list[slot];
        int icon = data->sprite_index.unit_icon[template_index];
        const ProductionRecord *record = NULL;
        for (int q = 0; q < UNIT_QUEUE_SLOTS; q++) {
            if (side->unit_queue[q].type == template_index) record = &side->unit_queue[q];
        }
        if (record != NULL) {
            draw_icon_with_progress(buffer, clip, data, assets, icon, UNIT_COLUMN_X, y, record->progress);
            /* as in the building column (0x40ed00 .. 0x40ed79) */
            if (column.top == ICON_COLUMN_Y && record->on_hold) {
                draw_icon_label(buffer, clip, assets, data, interface, UNIT_COLUMN_X, y, "Hold");
            }
            if (column.top == ICON_COLUMN_Y && record->progress >= PROGRESS_COMPLETE) {
                draw_icon_label(buffer, clip, assets, data, interface, UNIT_COLUMN_X, y, "Ready");
                draw_ready_frame(buffer, clip, assets, interface, UNIT_COLUMN_X, y);
            }
        } else {
            /* 0x40ec7f: while its factory trains another unit the icon is the
               greyscale copy (0x41a810), and so is a palace item that is not
               charging; the others stay in colour */
            int kind = data->templates.units[template_index].special_kind;
            bool palace_item = kind == KIND_ORNITHOPTER || kind == KIND_DEATH_HAND || kind == KIND_SABOTEUR || kind == KIND_FREMEN;
            bool greyed = palace_item || !production_can_build_unit(world, side, template_index);
            draw_icon(buffer, clip, data, assets, icon, UNIT_COLUMN_X, y, greyed);
        }
    }
}

static void draw_build_page(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                            const HudAssets *assets)
{
    draw_building_column(buffer, interface, world, data, assets);
    draw_unit_column(buffer, interface, world, data, assets);
}

static void draw_starport_page(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                               const HudAssets *assets)
{
    /* 0x40ee80: the eight offers, the units ordered counted over them; an
       offer is in colour while in stock, no order is on its way and fewer
       than six units are ordered, else the greyscale copy (0x41a810); its
       ordered count is drawn as a digit at (4, 4) in every case, 0 too
       (BlitClipTImage, no hot spot). Slots without an offer (0xff, which
       the original would index with) show the blank icon. */
    const Side *side = &world->sides[interface->local_side];
    int ordered = 0;
    for (int slot = 0; slot < STARPORT_OFFERS; slot++) {
        if (side->starport_offers[slot] != 0xff) ordered += side->starport_ordered[side->starport_offers[slot]];
    }
    const Resource *sprites = game_data_sprites(data, buffer->true_colour);
    for (int slot = 0; slot < STARPORT_OFFERS; slot++) {
        int x = (slot & 1) ? UNIT_COLUMN_X : BUILDING_COLUMN_X;
        int y = ICON_COLUMN_Y + (slot / 2) * ICON_PITCH;
        int template_index = side->starport_offers[slot];
        if (template_index == 0xff) {
            draw_icon(buffer, &SCREEN_CLIP, data, assets, data->sprite_index.blank_icon, x, y, false);
            continue;
        }
        bool available = side->starport_stock[template_index] != 0 && !side->starport_order_pending && ordered < 6;
        draw_icon(buffer, &SCREEN_CLIP, data, assets, data->sprite_index.unit_icon[template_index], x, y, !available);
        int count = side->starport_ordered[template_index];
        int digit = count >= 0 && count < 10 ? data->sprite_index.digit[count] : SPRITE_NONE;
        if (digit != SPRITE_NONE && (size_t)digit < sprites->count) {
            framebuffer_blit_image(buffer, &SCREEN_CLIP, &sprites->images[digit], x + 4, y + 4, NULL);
        }
    }
}

/* The held upgrade's label (0x40f263 .. 0x40f2bd): GetTextString("Hold")
   in the monochrome font 0, centred in the 60-pixel icon width with
   (60 - width) >> 1, 16 pixels below the icon top (0x416170 -> 0x415d20),
   in one colour of the page's own blink counter 0x50b7cc (0..40):
   (R, G, B) = (c + 20, c + 210, c + 20), in 8-bit mode the nearest of
   entries 2..255 (0x419d90 with 0, 0, 1), in 16-bit mode the exact colour. */
static void draw_upgrade_hold(Framebuffer *buffer, const HudAssets *assets, const GameData *data, int blink, int x, int y)
{
    const char *text = text_or_first(data, "Hold");
    if (text == NULL) return;
    const Font *font = assets->font;
    uint8_t index = palette_nearest_in_range(assets->palette, (blink + 20) >> 2, (blink + 210) >> 2, (blink + 20) >> 2, 2, 256);
    uint16_t rgb = rgb15(blink + 20, blink + 210, blink + 20);
    int left = x + ((unsigned)(ICON_WIDTH - font_string_width(font, assets->font_map, text)) >> 1);
    int top = y + ICON_LABEL_Y;
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        if (*p == ' ') {
            left += font->space_advance;
            continue;
        }
        const Glyph *glyph = font_glyph(font, assets->font_map, *p);
        if (glyph == NULL) continue;
        for (int row = 0; row < glyph->height; row++) {
            for (int column = 0; column < glyph->width; column++) {
                if (glyph->pixels[row * glyph->width + column] != 0) put_ready(buffer, &SCREEN_CLIP, left + column, top + row, index, rgb);
            }
        }
        left += glyph->width + font->spacing;
    }
}

/* The upgrade page (0x40f090), its eight slots two to a row from (501, 184)
   and (563, 184), 47 pixels apart:
   - no type in the slot, or the side owns no building of it: the blank icon;
   - while an upgrade runs: its own slot shows the icon with the production
     clock (the greyscale copy turned back to colour by 0x40dba0) and, held,
     the label; every other slot the greyscale copy (0x41a810);
   - otherwise the icon in colour while the next level is within the side's
     tech level (level below 3 and tech byte +0x11 + level at most the tech
     level, as CanUpgrade 0x42b0b0 tests it), else the greyscale copy.
   There is no "Ready": a finished upgrade leaves the record at once. */
static void draw_upgrade_page(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                              const HudAssets *assets)
{
    const Side *side = &world->sides[interface->local_side];
    const ProductionRecord *record = &side->upgrade_build;
    for (int slot = 0; slot < STARPORT_OFFERS; slot++) {
        int x = (slot & 1) ? UNIT_COLUMN_X : BUILDING_COLUMN_X;
        int y = ICON_COLUMN_Y + (slot / 2) * ICON_PITCH;
        int type = side->starport_upgrades[slot];
        int template_index = type != 0xff ? building_house_version(world, side, type) : -1;
        if (template_index < 0 || side->buildings_of_type[type] == 0) {    /* 0x40f1c6, 0x40f1d5 */
            draw_icon(buffer, &SCREEN_CLIP, data, assets, data->sprite_index.blank_icon, x, y, false);
            continue;
        }
        int icon = data->sprite_index.building_icon[template_index];
        if (record->type >= 0) {
            if (record->type == type) {
                draw_icon_with_progress(buffer, &SCREEN_CLIP, data, assets, icon, x, y, record->progress);
                if (record->on_hold) draw_upgrade_hold(buffer, assets, data, interface->upgrade_blink, x, y);
            } else {
                draw_icon(buffer, &SCREEN_CLIP, data, assets, icon, x, y, true);    /* 0x40f2e6 */
            }
        } else {
            draw_icon(buffer, &SCREEN_CLIP, data, assets, icon, x, y, !production_can_upgrade(world, side, type));
        }
    }
}

static void blit_image_opaque(Framebuffer *buffer, const ResourceImage *image, int x, int y);

/* The score panel of the map toggle (DrawScorePanel 0x40d460), drawn only
   on ticks with bit 4 clear: the plain radar frame (0x77b2a8) at the
   panel's corner, the headings 'UI_Name' there and 'UI_Score' ending at
   the corner plus the width of house 0's emblem (0x6d18d8[0], 0x40d4f5),
   in 0x4d7fe0 = 0x00c8c8dc (DrawString with -1); then one line per side
   12 pixels apart from 20 below: a side is looked at when it is the local
   side or its opponent record's byte +1 is 1 (the network slot flag
   0x6b1dc0 is 0 outside network games); outside network games the local
   side shows the player's name, a computer side still in the game
   (elimination order 0x790640 = 0xff) 'UI_Computer', any other no line
   (no space taken); the score, units plus buildings destroyed (+0x24c90 +
   +0x24c94) as "%d", ends at the same edge. Lines are in the side colour
   passed as the pixel (DrawString's second form: the 8-bit index 0x77fb30
   / the 16-bit word 0x78e058). The debug lines of 0x51042c are dead
   (nothing writes it). */
static void draw_score_panel(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                             const HudAssets *assets)
{
    blit_image_opaque(buffer, &assets->ui->singles[UI_SINGLE_RADAR_PLAIN], RADAR_X, RADAR_Y);
    const Font *font = assets->font;
    HudPen heading = hud_pen(assets, 0xc8, 0xc8, 0xdc);
    int right = RADAR_X + assets->ui->singles[UI_SINGLE_RADAR_FRAME_FIRST].width;
    const char *name_heading = text_or_first(data, "UI_Name");
    const char *score_heading = text_or_first(data, "UI_Score");
    const char *computer = text_or_first(data, "UI_Computer");
    if (name_heading != NULL) hud_draw_text_pen(buffer, assets, RADAR_X, RADAR_Y, name_heading, heading);
    if (score_heading != NULL) {
        hud_draw_text_pen(buffer, assets, right - font_string_width(font, assets->font_map, score_heading), RADAR_Y, score_heading,
                          heading);
    }
    int y = RADAR_Y + 0x14;
    for (int s = 0; s < SIDE_COUNT; s++) {
        bool computer_side = world->opponents[s].active;
        if (s != interface->local_side && !computer_side) continue;    /* 0x40d583 */
        const Side *side = &world->sides[s];
        HudPen colour = {world->radar.colours.side[s].index, world->radar.colours.side[s].pixel};
        const char *name;
        if (s == interface->local_side) {
            name = assets->player_name != NULL ? assets->player_name : "";
        } else if (computer_side && world->campaign.elimination_order[s] == 0xff) {
            name = computer;
        } else {
            continue;                                                  /* 0x40d6f5 */
        }
        if (name != NULL) hud_draw_text_pen(buffer, assets, RADAR_X, y, name, colour);
        char score[16];
        snprintf(score, sizeof score, "%d", side->enemy_units_destroyed + side->enemy_buildings_destroyed);
        hud_draw_text_pen(buffer, assets, right - font_string_width(font, assets->font_map, score), y, score, colour);
        y += 0xc;
    }
}

/* A pixel of a radar colour in the frame's depth: the 16-bit image gets
   the 16-bit pixel, the 8-bit one the index (DrawRadar 0x40d800 writes the
   surface directly, no clipping: the dots lie inside the map image). */
static void put_radar(Framebuffer *buffer, int x, int y, RadarColour colour)
{
    if (x < 0 || x >= SCREEN_WIDTH || y < 0 || y >= SCREEN_HEIGHT) return;
    if (buffer->true_colour) buffer->rgb[y * SCREEN_WIDTH + x] = colour.pixel;
    else buffer->pixels[y * SCREEN_WIDTH + x] = colour.index;
}

/* An interface colour of BuildInterfaceColours (0x432aa0) from 8-bit
   levels: the nearest of entries 2..255 of the shown (patched) palette to
   the 6-bit levels, and ColourToPixel16 of the 8-bit ones. */
static RadarColour interface_colour(const HudAssets *assets, int red, int green, int blue)
{
    RadarColour colour = {palette_nearest_index(assets->palette, red >> 2, green >> 2, blue >> 2), rgb15(red, green, blue)};
    return colour;
}

/* The radar map (0x40d800): the shown radar image centred in the panel
   (0x40d851: (panel size - map size) / 2, signed), then per side and per
   unit of its list a dot at the unit's next cell (+0x4c / +0x4d) when the
   cell is on the map with shroud byte 0, unless another side's unit has
   flag 4: sandworms (class 5) in g_50ee28 / g_50f12c (198, 181, 165),
   others in the side colour (0x78e058 / 0x77fb30) unless airborne (flag
   0x40) and not an ornithopter (class 9); then the view box
   (DrawRectClipTImage 0x418e40) from the view's cell, 480 / 32 - 1 wide
   and 380 / 32 high, in g_50f200 / g_50ee24 (0, 200, 0), clipped to the
   screen only. */
static void draw_radar_map(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                           const HudAssets *assets)
{
    const Radar *radar = &world->radar;
    int panel_width = RADAR_SIZE, panel_height = RADAR_SIZE;
    const ResourceImage *panel = &assets->ui->singles[UI_SINGLE_RADAR_FRAME_FIRST];
    if (panel->pixels != NULL) {
        panel_width = panel->width;
        panel_height = panel->height;
    }
    int offset_x = RADAR_X + (panel_width - radar->width) / 2;
    int offset_y = RADAR_Y + (panel_height - radar->height) / 2;
    for (int y = 0; y < radar->height; y++) {
        for (int x = 0; x < radar->width; x++) {
            RadarColour colour = {radar->visible[y * radar->width + x], radar->visible16[y * radar->width + x]};
            put_radar(buffer, offset_x + x, offset_y + y, colour);
        }
    }
    RadarColour worm = interface_colour(assets, 198, 181, 165);
    for (int s = 0; s < SIDE_COUNT; s++) {
        const Side *owner = &world->sides[s];
        for (uint16_t i = side_first(owner, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(owner, i)->next) {
            const Unit *unit = &side_object_const(owner, i)->as.unit;
            int x = unit->next_tile_x & 0xff, y = unit->next_tile_y & 0xff;
            if (x >= world->map.width || y >= world->map.height) continue;
            if (world->map.cells[y * world->map.width + x].shroud != 0) continue;    /* g_4d9ce4 is 1 */
            if (s != interface->local_side && (unit->flags & UNIT_HIDDEN)) continue;
            int kind = data->templates.units[unit->template_index].special_kind;
            if (kind == KIND_SANDWORM) {
                put_radar(buffer, offset_x + x, offset_y + y, worm);
            } else if (!(unit->flags & UNIT_AIR) || kind == KIND_ORNITHOPTER) {
                put_radar(buffer, offset_x + x, offset_y + y, radar->colours.side[s]);
            }
        }
    }
    /* signed divisions by 32 (cdq; and 0x1f; add; sar 5) */
    int left = interface->view.scroll_x / TILE_PIXELS + offset_x, top = interface->view.scroll_y / TILE_PIXELS + offset_y;
    int right = VIEW_WIDTH / TILE_PIXELS + left - 1, bottom = VIEW_HEIGHT / TILE_PIXELS + top;
    RadarColour green = interface_colour(assets, 0, 200, 0);
    for (int x = left; x <= right; x++) {
        put_radar(buffer, x, top, green);
        put_radar(buffer, x, bottom, green);
    }
    for (int y = top; y <= bottom; y++) {
        put_radar(buffer, left, y, green);
        put_radar(buffer, right, y, green);
    }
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

/* An interface picture copied whole, index 0 included, as BlitTImage
   (0x417be0) does with its transparency arguments 0: in 16-bit mode
   through the picture's own palette (else the shown one), in 8-bit mode
   byte for byte. The radar area uses it for the plain frame (0x40d82b,
   0x40d492) and the emblem (0x40d200), whose index 0 rows would otherwise
   let the previous picture show through. */
static void blit_image_opaque(Framebuffer *buffer, const ResourceImage *image, int x, int y)
{
    if (image == NULL || image->pixels == NULL || image->depth != 8) {
        blit_image(buffer, &SCREEN_CLIP, image, x, y);
        return;
    }
    if (!buffer->true_colour) {
        framebuffer_blit_opaque(buffer, &SCREEN_CLIP, x, y, image->pixels, image->width, image->height);
        return;
    }
    for (int row = 0; row < image->height; row++) {
        for (int column = 0; column < image->width; column++) {
            int screen_x = x + column, screen_y = y + row;
            if (screen_x < 0 || screen_x >= SCREEN_WIDTH || screen_y < 0 || screen_y >= SCREEN_HEIGHT) continue;
            uint8_t index = image->pixels[row * image->width + column];
            buffer->rgb[screen_y * SCREEN_WIDTH + screen_x] =
                image->palette != NULL ? (uint16_t)(image->palette[index] & 0x7fff) : buffer->lut[index];
        }
    }
}

/* ColourFadeIn (0x40d200), 16-bit path: every emblem pixel blended into the
   screen under it with weight step / 64 (the 8-bit path, 0x40d421, blits
   the emblem plainly). */
static void fade_in_emblem(Framebuffer *buffer, const ResourceImage *emblem, int step)
{
    if (!buffer->true_colour || emblem->palette == NULL) {
        blit_image_opaque(buffer, emblem, RADAR_X, RADAR_Y);
        return;
    }
    for (int row = 0; row < emblem->height && RADAR_Y + row < SCREEN_HEIGHT; row++) {
        for (int column = 0; column < emblem->width && RADAR_X + column < SCREEN_WIDTH; column++) {
            uint16_t *pixel = &buffer->rgb[(RADAR_Y + row) * SCREEN_WIDTH + RADAR_X + column];
            uint16_t colour = (uint16_t)(emblem->palette[emblem->pixels[row * emblem->width + column]] & 0x7fff);
            *pixel = blend15(*pixel, colour, step);
        }
    }
}

void hud_forget_radar_picture(HudRadarPicture *picture)
{
    picture->kept = false;
}

/* The radar area as the back buffer held it after the last frame: the
   original never redraws it unless one of the three routines below draws,
   so what they leave out stays. Before the first frame (or after a change
   of colour depth) the area is black. */
static void restore_radar_picture(Framebuffer *buffer, const HudRadarPicture *picture)
{
    for (int row = 0; row < RADAR_SIZE; row++) {
        int offset = (RADAR_Y + row) * SCREEN_WIDTH + RADAR_X;
        if (picture->kept && picture->true_colour == buffer->true_colour) {
            if (buffer->true_colour) memcpy(&buffer->rgb[offset], &picture->rgb[row * RADAR_SIZE], RADAR_SIZE * sizeof(uint16_t));
            else memcpy(&buffer->pixels[offset], &picture->pixels[row * RADAR_SIZE], RADAR_SIZE);
        } else if (buffer->true_colour) {
            memset(&buffer->rgb[offset], 0, RADAR_SIZE * sizeof(uint16_t));
        } else {
            memset(&buffer->pixels[offset], COLOUR_BLACK, RADAR_SIZE);
        }
    }
}

static void keep_radar_picture(const Framebuffer *buffer, HudRadarPicture *picture)
{
    for (int row = 0; row < RADAR_SIZE; row++) {
        int offset = (RADAR_Y + row) * SCREEN_WIDTH + RADAR_X;
        if (buffer->true_colour) memcpy(&picture->rgb[row * RADAR_SIZE], &buffer->rgb[offset], RADAR_SIZE * sizeof(uint16_t));
        else memcpy(&picture->pixels[row * RADAR_SIZE], &buffer->pixels[offset], RADAR_SIZE);
    }
    picture->kept = true;
    picture->true_colour = buffer->true_colour;
}

/* The radar area of the frame hub (0x430e8d .. 0x430ed9) over the kept
   picture: with the map toggle on, the score panel (0x40d460), which draws
   only on ticks with bit 4 clear, so for up to 16 ticks after a press the
   old picture stays; else with an outpost and full power the plain frame
   and the radar map (0x40d800; the frame is blitted when the fade counter
   was set, and the map covers the same pixels every frame, so blitting it
   always gives the same picture); else the house emblem (0x40d7a0) of
   houses 0..2, house 0's for any other (0x40d7bc), faded in over whatever
   the area held (the map, the score panel or black) while the counter is
   at most 64, after which it stays as drawn. */
void hud_draw_radar(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                    const HudAssets *assets, HudRadarPicture *picture)
{
    const Side *side = &world->sides[interface->local_side];
    bool outpost = false;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(side, i)->next) {
        if (data->templates.buildings[side_object_const(side, i)->as.building.template_index].kind == BUILDING_KIND_OUTPOST) outpost = true;
    }
    const ResourceImage *emblem = &assets->ui->singles[UI_SINGLE_RADAR_FRAME_FIRST + (side->house < 3 ? side->house : 0)];
    bool kept = picture->kept && picture->true_colour == buffer->true_colour;
    restore_radar_picture(buffer, picture);
    if (kept && picture->frame == interface->frame) return;
    picture->frame = interface->frame;
    if (interface->map_toggle) {
        if (!(world->ticks & 0x10)) draw_score_panel(buffer, interface, world, data, assets);
    } else if (outpost && side->power_ratio >= 100) {
        blit_image_opaque(buffer, &assets->ui->singles[UI_SINGLE_RADAR_PLAIN], RADAR_X, RADAR_Y);
        draw_radar_map(buffer, interface, world, data, assets);
    } else if (interface->radar_fade_step >= 0) {
        fade_in_emblem(buffer, emblem, interface->radar_fade_step);
    } else if (!kept) {
        /* port only: an area never kept in this depth (a change of colour depth, a single dumped
           frame) gets the finished emblem */
        blit_image_opaque(buffer, emblem, RADAR_X, RADAR_Y);
    }
    keep_radar_picture(buffer, picture);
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

/* The mission timer and the message lines (0x40ce00): the timer as
   "%02d:%02d" (minutes = ticks / 1500, seconds = ticks / 25 % 60) at
   (420, 24), the lines from the newest down from (8, 24), 20 pixels
   apart, all in font slot 1 (the colour font of "Ready") with the
   FontCol colours. The lines start 20 pixels lower while the chat page
   PAGE_INGAME or GAMEMESSAGE is open, which only network play opens. */
static void draw_timer_and_messages(Framebuffer *buffer, const Interface *interface, const World *world, const HudAssets *assets)
{
    if (world->mission_timer != -1) {    /* 0x40ce10 */
        char text[32];
        int seconds = world->mission_timer / 25;
        snprintf(text, sizeof text, "%02d:%02d", seconds / 60, seconds % 60);
        hud_draw_text_colour(buffer, assets, 420, VIEW_TOP + 4, text);
    }
    const MessageLines *lines = &interface->message_lines;
    int slot = lines->head;
    for (int line = 0; line < lines->count; line++) {
        slot = slot == 0 ? MESSAGE_LINES - 1 : slot - 1;
        hud_draw_text_colour(buffer, assets, 8, VIEW_TOP + 4 + line * 20, lines->text[slot]);
    }
}

void hud_draw_sidebar(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                      const HudAssets *assets, HudRadarPicture *radar_picture)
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
    hud_draw_radar(buffer, interface, world, data, assets, radar_picture);
    draw_power_bar(buffer, world, interface, assets);
    /* 0x40f4b0: first every hidden button's state-0 picture, then the shown
       ones over them, each the picture of its state (1 up, 2 held down;
       the tabs share their places: UPGRADE / MAIN, STARPORT / CANCEL, and
       ORDER lies over the four scroll buttons). Only the state counts:
       Repair and Sell look up while their cursor mode is on. */
    for (int b = 0; b < UI_BUTTON_COUNT; b++) {
        if (interface_button_visible(interface, b)) continue;
        const UiButtonImages *button = &assets->ui->buttons[b];
        blit_image(buffer, &SCREEN_CLIP, &button->hidden, button->x, button->y);
    }
    for (int b = 0; b < UI_BUTTON_COUNT; b++) {
        if (!interface_button_visible(interface, b)) continue;
        const UiButtonImages *button = &assets->ui->buttons[b];
        bool held = interface->button_state[b] == 2;
        blit_image(buffer, &SCREEN_CLIP, held ? &button->down : &button->up, button->x, button->y);
    }
    switch (interface->sidebar_page) {
    case PAGE_STARPORT: draw_starport_page(buffer, interface, world, data, assets); break;
    case PAGE_UPGRADE: draw_upgrade_page(buffer, interface, world, data, assets); break;
    default: draw_build_page(buffer, interface, world, data, assets); break;
    }
    draw_credits(buffer, data, side->spice + side->cash);
    draw_timer_and_messages(buffer, interface, world, assets);
}

void hud_draw_pointer(Framebuffer *buffer, PointerAnimation *animation, int mode, int x, int y, const GameData *data,
                      const HudAssets *assets, bool show)
{
    if (show) {
        size_t sprite = (size_t)mode * 8 + (size_t)animation->frame;
        const Resource *cursors = game_data_cursors(data, buffer->true_colour);
        if (cursors != NULL && sprite < cursors->count && cursors->images[sprite].pixels != NULL) {
            const ResourceImage *image = &cursors->images[sprite];
            /* 0x40b2c8: the image's offsets are negative crop offsets of a
               48 x 48 cell centred on the pointer; BlitClipToImages(..., 1, 1)
               after gRemap_79416c = the identity (0x40b330) */
            int left = x + (-CURSOR_CELL_HALF - image->hot_spot_x);
            int top = y + (-CURSOR_CELL_HALF - image->hot_spot_y);
            image_blit_keyed(buffer, &SCREEN_CLIP, left, top, image, NULL, assets->shade);
        }
    }
    /* 0x40b388: one frame step every third draw, shown or not */
    animation->draws++;
    if (animation->draws % 3 == 0) animation->frame = (animation->frame + 1) % 8;
}
