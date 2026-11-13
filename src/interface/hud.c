#include "interface/hud.h"
#include "core/building.h"
#include "core/credits.h"
#include "core/production.h"
#include "core/shroud.h"
#include "core/unit.h"
#include "render/image_blit.h"
#include "render/map_view.h"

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

/* The pulsing colour of the build page (0x40e700 .. 0x40e7cd) and of the
   upgrade page (0x40f0dd): the bytes {c + 0x14, c - 0x2e, c + 0x14, 0} of
   the page's 0..40 counter read as 0x00RRGGBB, (R, G, B) = (c + 20,
   c + 210, c + 20); in 8-bit mode the nearest of palette entries 2..255
   (0x419d90 with 0, 0, 1), in 16-bit mode ColourToPixel16 (0x4174f0). */
static HudPen pulse_pen(const HudAssets *assets, int counter)
{
    return hud_pen(assets, counter + 0x14, (counter - 0x2e) & 0xff, counter + 0x14);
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

/* DrawRectFrame (0x415260) in a pen: left, bottom (at bottom - 1), right
   (at right - 1) and top lines of the rectangle, right and bottom
   exclusive; the shapes do not clip (the frames lie inside the screen). */
static void draw_rect_frame(Framebuffer *buffer, int left, int top, int right, int bottom, HudPen pen)
{
    for (int y = top; y < bottom; y++) {
        put_pen(buffer, left, y, pen);
        put_pen(buffer, right - 1, y, pen);
    }
    for (int x = left; x < right; x++) {
        put_pen(buffer, x, bottom - 1, pen);
        put_pen(buffer, x, top, pen);
    }
}

/* DrawStringCenteredRamp (0x4161d0) -> DrawStringRamp (0x415eb0) ->
   BlitFontCharRamp (0x41a0a0) with the colour font (slot 0x50ee20) and a
   16-entry ramp: centred in the 60-pixel icon width with an unsigned
   (60 - width) >> 1; glyph pixel v takes ramp entry v, 0 keeps the frame
   (the ramp's entry 0 is scratch); a glyph ending at or past the right
   edge or past the bottom is skipped whole. */
static void draw_text_ramp_centred(Framebuffer *buffer, const HudAssets *assets, int x, int y, const char *text,
                                   const HudPen ramp[16])
{
    const Font *font = assets->font_colour;
    int left = x + (int)((unsigned)(ICON_WIDTH - font_string_width(font, assets->font_map, text)) >> 1);
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        if (assets->font_map[*p] == ' ') {
            left += font->space_advance;
            continue;
        }
        const Glyph *glyph = font_glyph(font, assets->font_map, *p);
        if (glyph == NULL) {
            left += font->spacing;
            continue;
        }
        if (glyph_fits(left, y, glyph)) {
            for (int row = 0; row < glyph->height; row++) {
                for (int column = 0; column < glyph->width; column++) {
                    uint8_t value = glyph->pixels[row * glyph->width + column] & 15;
                    if (value != 0) put_pen(buffer, left + column, y + row, ramp[value]);
                }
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
   0..89, computed in extended precision as the x87 does. Entry 90 is
   never read (the angle 90 takes entry 89). */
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

/* One row span of UpdateIconImage: pixels [centre + left, centre + right)
   of the source copied into the clock, the 8-bit icon's bytes into the
   8-bit image and the 16-bit icon's palette words into the 16-bit one.
   The original copies `right - left` as an unsigned count; a span with
   right < left (from > to, which the callers never pass) would copy a
   huge block and is left out here. */
static void copy_clock_span(HudClock *clock, const ResourceImage *icon8, const ResourceImage *icon16, int centre, int left,
                            int right)
{
    int size = clock->width * clock->height;
    for (int x = left; x < right; x++) {
        int at = centre + x;
        if (at < 0 || at >= size) continue;
        if (icon8 != NULL && at < icon8->width * icon8->height) clock->pixels[at] = icon8->pixels[at];
        if (icon16 != NULL && at < icon16->width * icon16->height) clock->rgb[at] = icon16->palette[icon16->pixels[at]];
    }
}

void hud_update_icon_image(HudClock *clock, const ResourceImage *icon8, const ResourceImage *icon16, unsigned from, unsigned to)
{
    /* the two formats of 0x40dba0 (8 -> 8) and 0x40e0c5 (8 -> 16); any
       other source is the fatal 'Invalid format' (the port copies nothing
       from it) */
    if (icon8 != NULL && (icon8->depth != 8 || icon8->pixels == NULL)) icon8 = NULL;
    if (icon16 != NULL && (icon16->depth != 8 || icon16->pixels == NULL || icon16->palette == NULL)) icon16 = NULL;
    const uint16_t *tangent = sweep_tangents();
    int width = clock->width, half_width = clock->width / 2, half_height = clock->height / 2;
    int centre = half_height * width + half_width;
    /* quadrant 0, upper right: rows from the centre row upward, k = 0 first */
    if (from < 90) {
        int slope_from = tangent[from];
        int slope_to = to < 90 ? tangent[to] : tangent[89];
        int acc_from = 0, acc_to = 0, at = centre;
        for (int row = 0; row < half_height; row++) {
            int x0 = acc_from >> 8, x1 = acc_to >> 8;
            if (x0 > half_width) x0 = half_width;
            if (x1 > half_width) x1 = half_width;
            copy_clock_span(clock, icon8, icon16, at, x0, x1);
            at -= width;
            acc_from += slope_from;
            acc_to += slope_to;
        }
    }
    /* 0x40dcea quadrant 1, lower right: rows from the centre row downward, k = 1 first */
    if (from < 180 && to > 90) {
        int slope_from = from > 90 ? tangent[180 - from] : tangent[89];
        int slope_to = to < 180 ? tangent[180 - to] : tangent[0];
        int acc_from = slope_from, acc_to = slope_to, at = centre;
        for (int row = 1; row < half_height; row++) {
            int x1 = acc_from >> 8, x0 = acc_to >> 8;
            if (x1 > half_width) x1 = half_width;
            if (x0 > half_width) x0 = half_width;
            copy_clock_span(clock, icon8, icon16, at, x0, x1);
            at += width;
            acc_from += slope_from;
            acc_to += slope_to;
        }
    }
    /* 0x40de2f quadrant 2, lower left */
    if (from < 270 && to > 180) {
        int slope_from = from > 180 ? tangent[from - 180] : tangent[0];
        int slope_to = to < 270 ? tangent[to - 180] : tangent[89];
        int acc_from = slope_from, acc_to = slope_to, at = centre;
        for (int row = 1; row < half_height; row++) {
            int x0 = acc_from >> 8, x1 = acc_to >> 8;
            if (x0 > half_width) x0 = half_width;
            if (x1 > half_width) x1 = half_width;
            copy_clock_span(clock, icon8, icon16, at, -x1, -x0);
            at += width;
            acc_from += slope_from;
            acc_to += slope_to;
        }
    }
    /* 0x40df7d quadrant 3, upper left: rows upward, k = 0 first */
    if (to > 270) {
        int slope_from = from > 270 ? tangent[360 - from] : tangent[89];
        int slope_to = to < 360 ? tangent[360 - to] : tangent[0];
        int acc_from = 0, acc_to = 0, at = centre;
        for (int row = 0; row < half_height; row++) {
            int x1 = acc_from >> 8, x0 = acc_to >> 8;
            if (x1 > half_width) x1 = half_width;
            if (x0 > half_width) x0 = half_width;
            copy_clock_span(clock, icon8, icon16, at, -x1, -x0);
            at -= width;
            acc_from += slope_from;
            acc_to += slope_to;
        }
    }
}

/* BlitTImageGrey (0x41a810) without its flag into a clock image, the
   screen rectangle as the clip: every pixel of the icon, 8-bit through
   the grey map gGreyMap_510300, 16-bit (b + g + r) / 6 + 3 of the palette
   word in every channel. (Index 0 would read the map's scratch entry 0;
   no shipped icon has an index-0 pixel.) */
static void grey_into_clock(HudClock *clock, const ResourceImage *icon8, const ResourceImage *icon16, const HudAssets *assets)
{
    for (int y = 0; y < clock->height; y++) {
        for (int x = 0; x < clock->width; x++) {
            int at = y * clock->width + x;
            if (icon8 != NULL && icon8->pixels != NULL && x < icon8->width && y < icon8->height) {
                clock->pixels[at] = assets->grey_remap[icon8->pixels[y * icon8->width + x]];
            }
            if (icon16 != NULL && icon16->pixels != NULL && icon16->palette != NULL && x < icon16->width && y < icon16->height) {
                uint16_t value = icon16->palette[icon16->pixels[y * icon16->width + x]];
                int grey = (((value >> 10) & 31) + ((value >> 5) & 31) + (value & 31)) / 6 + 3;
                clock->rgb[at] = (uint16_t)((grey << 10) | (grey << 5) | grey);
            }
        }
    }
}

/* An icon sprite of the 8-bit and the 16-bit sprite files, NULL when
   missing. */
static const ResourceImage *icon_image(const GameData *data, bool true_colour, int sprite)
{
    const Resource *sprites = true_colour ? &data->sprites16 : &data->sprites;
    if (sprite == SPRITE_NONE || sprite < 0 || (size_t)sprite >= sprites->count || sprites->images[sprite].pixels == NULL) return NULL;
    return &sprites->images[sprite];
}

/* The refresh of a clock before its page is drawn (BlitUIIcons 0x40e801,
   0x40eab9; DrawUpgradePage 0x40f0f8): with `rebuild` the greyed icon is
   painted and the sector 0 .. progress >> 6 copied back in colour;
   otherwise the grey paint happens only when the previous progress is 0
   and only the sector previous >> 6 .. progress >> 6 is copied (16-bit
   unsigned shifts). */
static void refresh_clock(HudClock *clock, const GameData *data, const HudAssets *assets, int sprite, const ProductionRecord *record,
                          bool rebuild)
{
    const ResourceImage *icon8 = icon_image(data, false, sprite), *icon16 = icon_image(data, true, sprite);
    unsigned progress = (uint16_t)record->progress >> 6, previous = (uint16_t)record->previous_progress >> 6;
    if (rebuild) {
        grey_into_clock(clock, icon8, icon16, assets);
        hud_update_icon_image(clock, icon8, icon16, 0, progress);
    } else {
        if (record->previous_progress == 0) grey_into_clock(clock, icon8, icon16, assets);
        hud_update_icon_image(clock, icon8, icon16, previous, progress);
    }
}

/* A clock image copied to the frame, clipped (BlitClipTImage 0x4188a0
   with no flags: a plain copy of the image's pixels). */
static void draw_clock(Framebuffer *buffer, const ClipRect *clip, const HudClock *clock, int x, int y)
{
    for (int row = 0; row < clock->height; row++) {
        for (int column = 0; column < clock->width; column++) {
            int sx = x + column, sy = y + row;
            if (sx < clip->left || sx >= clip->right || sy < clip->top || sy >= clip->bottom) continue;
            if (buffer->true_colour) buffer->rgb[sy * SCREEN_WIDTH + sx] = clock->rgb[row * clock->width + column];
            else buffer->pixels[sy * SCREEN_WIDTH + sx] = clock->pixels[row * clock->width + column];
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
   leading zeros drawn with the blank cell, the value taken unsigned and
   capped at 9,999,999. The cells are BlitClipTImage with transparency and
   shadow, so in 8-bit their indexes go through the current remap: the
   side 7 colour's table the world draw left (each digit has one pixel in
   240..255). */
static void draw_credits(Framebuffer *buffer, const World *world, const GameData *data, const HudAssets *assets, uint32_t amount)
{
    const Resource *sprites = game_data_sprites(data, buffer->true_colour);
    const uint8_t *remap = assets->shade != NULL ? map_view_last_side_remap(world, assets->shade) : NULL;
    if (amount >= 9999999) amount = 9999999;    /* unsigned clamp of DrawNumber 0x40ccc0 */
    int value = (int)amount;
    int x = CREDITS_X;
    bool started = false;
    for (int divisor = 10000000; divisor >= 1; divisor /= 10) {
        int digit = value / divisor;
        value -= digit * divisor;
        if (digit != 0) started = true;
        int sprite = (started || divisor == 1) ? data->sprite_index.small_digit[digit] : data->sprite_index.small_digit[10];
        if (sprite != SPRITE_NONE && (size_t)sprite < sprites->count && sprites->images[sprite].pixels != NULL) {
            image_blit_keyed(buffer, &SCREEN_CLIP, x, CREDITS_Y, &sprites->images[sprite], remap, assets->shade);
        }
        x += CREDITS_DIGIT_PITCH;
    }
}

/* The rows a column of the build page shows (BlitUIIcons 0x40e6cc ..
   0x40e6fc): normally four icons from the scroll position; in the frame
   the scroll moved (the position drawn last frame, 0x50efb8 / 0x50efbc,
   differs) the column is drawn half a clock higher (signed halving of the
   clock's height) with one icon more, from the icon before the new
   position when it moved down, so the icons pass through the half-way
   point. The clip is the four rows of the unshifted column, as wide as
   the clock. */
typedef struct IconColumn {
    int first;          /* list slot of the first row */
    int top;            /* y of the first row */
    int rows;
    ClipRect clip;
} IconColumn;

static IconColumn icon_column(int x, int scroll, int scroll_drawn, const HudClock *clock)
{
    IconColumn column = {scroll, ICON_COLUMN_Y, ICON_COLUMN_SIZE,
                         {x, ICON_COLUMN_Y, x + clock->width, ICON_COLUMN_Y + ICON_COLUMN_SIZE * ICON_PITCH}};
    if (scroll == scroll_drawn) return column;
    column.top += -(clock->height / 2);
    column.rows++;
    if (scroll_drawn < scroll) column.first--;
    return column;
}

/* The ramp of the 'FontCol' handle 0x510134 as BlitUIIcons leaves it each
   frame (0x40e717 .. 0x40e7cd): entries 2..15 the pulse colour, entry 1
   the outline FONTCOL.FPL gave it at LoadFontPalette (0x4162e0). */
static void label_ramp(const HudAssets *assets, int counter, HudPen ramp[16])
{
    HudPen pulse = pulse_pen(assets, counter);
    for (int i = 0; i < 16; i++) ramp[i] = pulse;
    ramp[1].index = assets->font_colour_remap[1];
    ramp[1].pixel = assets->font_colour_ramp16[1];
}

/* The texts and frame over the icon of a record in production, only when
   the column is not drawn half-way (0x40e94e, 0x40ece4): 'Hold' while on
   hold, then 'Ready' and the frame {x, y, x + clock width - 1, y + clock
   height - 1} (DrawRectFrame, the building clock's size in both columns)
   once the progress reaches 0x5a00; a held finished record shows both. */
static void draw_record_labels(Framebuffer *buffer, const HudAssets *assets, const GameData *data, const Interface *interface,
                               const HudClock *building_clock, const ProductionRecord *record, int x, int y)
{
    HudPen ramp[16];
    label_ramp(assets, interface->build_blink, ramp);
    if (record->on_hold) {
        const char *hold = text_or_first(data, "Hold");
        if (hold != NULL) draw_text_ramp_centred(buffer, assets, x, y + ICON_LABEL_Y, hold, ramp);
    }
    if ((uint16_t)record->progress >= PROGRESS_COMPLETE) {
        const char *ready = text_or_first(data, "Ready");
        if (ready != NULL) draw_text_ramp_centred(buffer, assets, x, y + ICON_LABEL_Y, ready, ramp);
        draw_rect_frame(buffer, x, y, x + building_clock->width - 1, building_clock->height + y - 1,
                        pulse_pen(assets, interface->build_blink));
    }
}

/* The building column (0x40e8b1 .. 0x40ea92): the entries of the icon list
   +0x260bc from the scroll row; an empty entry (0xff) the blank icon; with
   no building in production every icon plain; the one in production the
   clock; the others the greyed copy (BlitTImageGrey 0x41a810, flag 0). */
static void draw_building_column(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                                 const HudAssets *assets, const HudClocks *clocks)
{
    const Side *side = &world->sides[interface->local_side];
    IconColumn column = icon_column(BUILDING_COLUMN_X, interface->building_scroll, interface->building_scroll_drawn, &clocks->building);
    const ClipRect *clip = &column.clip;
    for (int row = 0; row < column.rows; row++) {
        int slot = column.first + row;
        int y = row * ICON_PITCH + column.top;
        int entry = slot >= 0 && slot < ICON_LIST_SIZE ? side->building_icons[slot] : 0xff;
        if (entry == 0xff) {
            draw_icon(buffer, clip, data, assets, data->sprite_index.blank_icon, BUILDING_COLUMN_X, y, false);
            continue;
        }
        int icon = data->sprite_index.building_icon[entry];
        if (side->building_build.type < 0) {
            draw_icon(buffer, clip, data, assets, icon, BUILDING_COLUMN_X, y, false);
        } else if (data->templates.buildings[entry].type_id == side->building_build.type) {
            draw_clock(buffer, clip, &clocks->building, BUILDING_COLUMN_X, y);
            if (column.top == ICON_COLUMN_Y) {
                draw_record_labels(buffer, assets, data, interface, &clocks->building, &side->building_build, BUILDING_COLUMN_X, y);
            }
        } else {
            draw_icon(buffer, clip, data, assets, icon, BUILDING_COLUMN_X, y, true);
        }
    }
}

/* The unit column (0x40eb4b .. 0x40ee55): per entry of the icon list
   +0x261b4, the last queue entry of its template (`found`) and whether a
   queue entry of the same factory type (+0x28) and not of class 9, 0xa,
   4 or 0xc is busy; an icon of one of those four classes, or with its
   factory busy, is dimmed: its clock g_6de398[found] when queued, else
   the greyed copy; any other icon is plain. */
static void draw_unit_column(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                             const HudAssets *assets, const HudClocks *clocks)
{
    const Side *side = &world->sides[interface->local_side];
    IconColumn column = icon_column(UNIT_COLUMN_X, interface->unit_scroll, interface->unit_scroll_drawn, &clocks->units[0]);
    const ClipRect *clip = &column.clip;
    for (int row = 0; row < column.rows; row++) {
        int slot = column.first + row;
        int y = row * ICON_PITCH + column.top;
        int entry = slot >= 0 && slot < ICON_LIST_SIZE ? side->unit_icons[slot] : 0xff;
        if (entry == 0xff) {
            draw_icon(buffer, clip, data, assets, data->sprite_index.blank_icon, UNIT_COLUMN_X, y, false);
            continue;
        }
        int found = -1;
        for (int q = 0; q < UNIT_QUEUE_SLOTS; q++) {
            if (side->unit_queue[q].type == entry) found = q;
        }
        /* production_can_build_unit is the busy test of 0x40ec14 .. 0x40ec9d */
        int kind = data->templates.units[entry].special_kind;
        bool special = kind == KIND_ORNITHOPTER || kind == KIND_DEATH_HAND || kind == KIND_SABOTEUR || kind == KIND_FREMEN;
        bool dimmed = special || !production_can_build_unit(world, side, entry);
        int icon = data->sprite_index.unit_icon[entry];
        if (!dimmed) {
            draw_icon(buffer, clip, data, assets, icon, UNIT_COLUMN_X, y, false);
        } else if (found >= 0) {
            draw_clock(buffer, clip, &clocks->units[found], UNIT_COLUMN_X, y);
            if (column.top == ICON_COLUMN_Y) {
                draw_record_labels(buffer, assets, data, interface, &clocks->building, &side->unit_queue[found], UNIT_COLUMN_X, y);
            }
        } else {
            draw_icon(buffer, clip, data, assets, icon, UNIT_COLUMN_X, y, true);
        }
    }
}

/* BlitUIIcons (0x40e670): the clocks of the building record and of the
   ten unit queue entries are refreshed first (0x40e801, 0x40eab9), then
   the two columns are drawn. */
static void draw_build_page(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                            const HudAssets *assets, HudClocks *clocks, bool refresh, bool rebuild)
{
    const Side *side = &world->sides[interface->local_side];
    if (refresh && side->building_build.type >= 0) {
        int template_index = side->buildable_building[side->building_build.type];
        if (template_index >= 0) {
            refresh_clock(&clocks->building, data, assets, data->sprite_index.building_icon[template_index], &side->building_build,
                          rebuild);
        }
    }
    for (int q = 0; q < UNIT_QUEUE_SLOTS; q++) {
        const ProductionRecord *record = &side->unit_queue[q];
        if (!refresh || record->type < 0) continue;
        refresh_clock(&clocks->units[q], data, assets, data->sprite_index.unit_icon[record->type], record, rebuild);
    }
    draw_building_column(buffer, interface, world, data, assets, clocks);
    draw_unit_column(buffer, interface, world, data, assets, clocks);
}

/* DrawStarportPage (0x40ee80): the eight offers two to a row, the units
   ordered counted over them; an offer is plain (BlitClipToImages, no
   flags) while in stock, the side's picks are not done (+0x262a5) and
   fewer than six units are ordered, else the greyed copy (0x41a810, flag
   0); its ordered count is drawn at (x + 4, y + 4) as the digit image
   (BlitClipTImage with transparency and shadow, no image offset), 0 too.
   An empty offer slot (0xff) would index the tables with -1 in the
   original; the port shows the blank icon there. */
static void draw_starport_page(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                               const HudAssets *assets)
{
    const Side *side = &world->sides[interface->local_side];
    unsigned ordered = 0;
    for (int slot = 0; slot < STARPORT_OFFERS; slot++) {
        if (side->starport_offers[slot] != 0xff) ordered += (unsigned)side->starport_ordered[side->starport_offers[slot]];
    }
    const Resource *sprites = game_data_sprites(data, buffer->true_colour);
    for (int slot = 0; slot < STARPORT_OFFERS; slot++) {
        int x = (slot & 1) ? UNIT_COLUMN_X : BUILDING_COLUMN_X;
        int y = ICON_COLUMN_Y + (slot >> 1) * ICON_PITCH;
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
            /* in 8-bit through the remap the world draw left (side 7's) */
            const uint8_t *remap = assets->shade != NULL ? map_view_last_side_remap(world, assets->shade) : NULL;
            image_blit_keyed(buffer, &SCREEN_CLIP, x + 4, y + 4, &sprites->images[digit], remap, assets->shade);
        }
    }
}

/* DrawUpgradePage (0x40f090): its own pulse counter 0x50b7cc; the clock
   of the upgrade record (the building clock g_781cd4, refreshed as on the
   build page with the page's own rebuild flag); then the eight slots of
   the upgrade list two to a row:
   - no type, or the side owns no building of it: the blank icon;
   - nothing upgrading: the icon plain while the level is below 3 and the
     side's tech level reaches the template's next upgrade tech (the test
     of CanUpgrade 0x42b0b0), else the greyed copy;
   - the type upgrading: the clock, and while on hold 'Hold' in font 0,
     centred, 16 pixels down, in the pulse colour (DrawStringCentered
     0x416170 with -1);
   - any other type while an upgrade runs: the greyed copy.
   There is no "Ready": a finished upgrade leaves the record at once. */
static void draw_upgrade_page(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                              const HudAssets *assets, HudClocks *clocks, bool refresh, bool rebuild)
{
    const Side *side = &world->sides[interface->local_side];
    const ProductionRecord *record = &side->upgrade_build;
    if (refresh && record->type >= 0) {
        int template_index = building_house_version(world, side, record->type);
        if (template_index >= 0) refresh_clock(&clocks->building, data, assets, data->sprite_index.building_icon[template_index], record, rebuild);
    }
    for (int slot = 0; slot < STARPORT_OFFERS; slot++) {
        int x = (slot & 1) ? UNIT_COLUMN_X : BUILDING_COLUMN_X;
        int y = ICON_COLUMN_Y + (slot >> 1) * ICON_PITCH;
        int type = side->starport_upgrades[slot];
        int template_index = type != 0xff ? building_house_version(world, side, type) : -1;
        if (template_index < 0 || side->buildings_of_type[type] == 0) {    /* 0x40f1c6, 0x40f1d5 */
            draw_icon(buffer, &SCREEN_CLIP, data, assets, data->sprite_index.blank_icon, x, y, false);
            continue;
        }
        int icon = data->sprite_index.building_icon[template_index];
        if (record->type < 0) {
            draw_icon(buffer, &SCREEN_CLIP, data, assets, icon, x, y, !production_can_upgrade(world, side, type));
        } else if (record->type != type) {
            draw_icon(buffer, &SCREEN_CLIP, data, assets, icon, x, y, true);    /* 0x40f2e6 */
        } else {
            draw_clock(buffer, &SCREEN_CLIP, &clocks->building, x, y);
            if (record->on_hold) {
                const char *hold = text_or_first(data, "Hold");
                if (hold != NULL) {
                    int left = x + (int)((unsigned)(ICON_WIDTH - font_string_width(assets->font, assets->font_map, hold)) >> 1);
                    hud_draw_text_pen(buffer, assets, left, y + ICON_LABEL_Y, hold, pulse_pen(assets, interface->upgrade_blink));
                }
            }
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
static void blit_image_opaque_clipped(Framebuffer *buffer, const ClipRect *clip, const ResourceImage *image, int x, int y)
{
    if (image == NULL || image->pixels == NULL || image->depth != 8) {
        blit_image(buffer, clip, image, x, y);
        return;
    }
    if (!buffer->true_colour) {
        framebuffer_blit_opaque(buffer, clip, x, y, image->pixels, image->width, image->height);
        return;
    }
    for (int row = 0; row < image->height; row++) {
        for (int column = 0; column < image->width; column++) {
            int screen_x = x + column, screen_y = y + row;
            if (screen_x < clip->left || screen_x >= clip->right || screen_y < clip->top || screen_y >= clip->bottom) continue;
            uint8_t index = image->pixels[row * image->width + column];
            buffer->rgb[screen_y * SCREEN_WIDTH + screen_x] =
                image->palette != NULL ? (uint16_t)(image->palette[index] & 0x7fff) : buffer->lut[index];
        }
    }
}

static void blit_image_opaque(Framebuffer *buffer, const ResourceImage *image, int x, int y)
{
    blit_image_opaque_clipped(buffer, &SCREEN_CLIP, image, x, y);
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
    /* BlitTImage with no flags: opaque, index 0 included */
    blit_image_opaque(buffer, &assets->ui->singles[UI_SINGLE_POWER_BACK], POWER_BAR_X, POWER_BAR_Y);
    int ratio = side->power_ratio;
    if (ratio <= 0) return;
    const ResourceImage *bar = &assets->ui->singles[ratio >= 100 ? UI_SINGLE_POWER_GREEN : ratio > 50 ? UI_SINGLE_POWER_YELLOW
                                                                                                         : UI_SINGLE_POWER_RED];
    if (bar->pixels == NULL) return;
    int height = ratio < bar->height ? ratio : bar->height;
    ClipRect clip = {POWER_BAR_X, POWER_BAR_Y + bar->height - height, POWER_BAR_X + bar->width, POWER_BAR_Y + bar->height};
    blit_image_opaque_clipped(buffer, &clip, bar, POWER_BAR_X, POWER_BAR_Y);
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

void hud_forget_kept(HudKept *kept)
{
    hud_forget_radar_picture(&kept->radar);
    kept->clocks.ready = false;
    kept->clocks.page_drawn = 0;          /* 0x430807 */
    kept->clocks.redraw_frames = 0;
    kept->clocks.menus_were_open = false;
    kept->buttons.kept = false;
}

/* The clock images of a game (0x449ba5, 0x449bfc): read from the
   resource stream with the interface pictures, the size of an icon. The
   port starts all eleven from the construction picture of the sprite
   files (DATA.R8 / .R16); every clock is painted in full before it is
   first shown (the first frame of a page rebuilds). */
static void set_up_clocks(HudClocks *clocks, const GameData *data)
{
    const ResourceImage *picture8 = icon_image(data, false, data->sprite_index.construction_icon);
    const ResourceImage *picture16 = icon_image(data, true, data->sprite_index.construction_icon);
    HudClock first;
    memset(&first, 0, sizeof first);
    first.width = ICON_WIDTH;
    first.height = ICON_HEIGHT;
    for (int y = 0; y < ICON_HEIGHT; y++) {
        for (int x = 0; x < ICON_WIDTH; x++) {
            if (picture8 != NULL && x < picture8->width && y < picture8->height) {
                first.pixels[y * ICON_WIDTH + x] = picture8->pixels[y * picture8->width + x];
            }
            if (picture16 != NULL && picture16->depth == 16 && x < picture16->width && y < picture16->height) {
                int at = y * picture16->width + x;
                first.rgb[y * ICON_WIDTH + x] = (uint16_t)(picture16->pixels[at * 2] | picture16->pixels[at * 2 + 1] << 8);
            }
        }
    }
    clocks->building = first;
    for (int q = 0; q < UNIT_QUEUE_SLOTS; q++) clocks->units[q] = first;
    clocks->ready = true;
}

/* The rectangle of a button, the size of its state-1 picture. */
static ClipRect button_rect(const UiButtonImages *button)
{
    ClipRect rect = {button->x, button->y, button->x + button->up.width, button->y + button->up.height};
    if (button->hidden.width > button->up.width) rect.right = button->x + button->hidden.width;
    if (button->hidden.height > button->up.height) rect.bottom = button->y + button->hidden.height;
    if (rect.left < 0) rect.left = 0;
    if (rect.top < 0) rect.top = 0;
    if (rect.right > SCREEN_WIDTH) rect.right = SCREEN_WIDTH;
    if (rect.bottom > SCREEN_HEIGHT) rect.bottom = SCREEN_HEIGHT;
    return rect;
}

/* Copy the button rectangles between the frame and the kept picture. */
static void copy_button_rects(Framebuffer *buffer, const HudAssets *assets, HudButtonPicture *picture, bool to_frame)
{
    for (int b = 0; b < UI_BUTTON_COUNT; b++) {
        ClipRect rect = button_rect(&assets->ui->buttons[b]);
        for (int y = rect.top; y < rect.bottom; y++) {
            int offset = y * SCREEN_WIDTH + rect.left;
            int count = rect.right - rect.left;
            if (count <= 0) continue;
            if (buffer->true_colour) {
                if (to_frame) memcpy(&buffer->rgb[offset], &picture->rgb[offset], (size_t)count * sizeof(uint16_t));
                else memcpy(&picture->rgb[offset], &buffer->rgb[offset], (size_t)count * sizeof(uint16_t));
            } else {
                if (to_frame) memcpy(&buffer->pixels[offset], &picture->pixels[offset], (size_t)count);
                else memcpy(&picture->pixels[offset], &buffer->pixels[offset], (size_t)count);
            }
        }
    }
}

/* One button picture, BlitClipToImages(..., 0, 1, 0): transparent, no
   shadow. 16-bit: the 8-bit pictures through their palette with index 0
   kept, the 16-bit ones as they are (no key word occurs in them). 8-bit:
   index 0 kept, index 1 the scratch entry 1 of the current remap table,
   the others through that table. */
static void blit_button(Framebuffer *buffer, const ResourceImage *image, int x, int y, const uint8_t *remap)
{
    if (image->pixels == NULL) return;
    if (buffer->true_colour || image->depth != 8) framebuffer_blit_image(buffer, &SCREEN_CLIP, image, x, y, NULL);
    else image_blit_transparent_remap(buffer, x, y, image, remap);
}

/* DrawSidebarButtons (0x40f4b0) over the kept picture: first every button
   with state 0 whose last drawn state is not 0 gets its state-0 picture,
   then every button whose state is not 0 and differs from the last drawn
   one gets the picture of its state (1 up, 2 held down); the others are
   not drawn, so the frame keeps what it showed. The 8-bit remap is the
   identity BlitUIIcons set (0x40e6f6) on the build page, and on the other
   pages the side colour remap the world draw left (side 7's). */
static void draw_sidebar_buttons(Framebuffer *buffer, const Interface *interface, const World *world, const HudAssets *assets,
                                 HudButtonPicture *picture)
{
    if (picture->kept && picture->true_colour == buffer->true_colour) {
        copy_button_rects(buffer, assets, picture, true);
    } else {
        for (int b = 0; b < UI_BUTTON_COUNT; b++) picture->drawn_state[b] = 3;    /* 0x430814 */
    }
    const uint8_t *remap = interface->sidebar_page == PAGE_BUILD || assets->shade == NULL ? NULL
                         : map_view_last_side_remap(world, assets->shade);
    for (int b = 0; b < UI_BUTTON_COUNT; b++) {
        if (interface->button_state[b] != 0 || picture->drawn_state[b] == 0) continue;
        picture->drawn_state[b] = 0;
        const UiButtonImages *button = &assets->ui->buttons[b];
        blit_button(buffer, &button->hidden, button->x, button->y, remap);
    }
    for (int b = 0; b < UI_BUTTON_COUNT; b++) {
        uint8_t state = interface->button_state[b];
        if (state == 0 || state == picture->drawn_state[b]) continue;
        picture->drawn_state[b] = state;
        const UiButtonImages *button = &assets->ui->buttons[b];
        blit_button(buffer, state == 2 ? &button->down : &button->up, button->x, button->y, remap);
    }
    copy_button_rects(buffer, assets, picture, false);
    picture->kept = true;
    picture->true_colour = buffer->true_colour;
}

/* The sidebar part of GameLoop's frame (0x430e8d .. 0x431038): radar
   area, power bar, credits, clock and messages, the page of the sidebar
   (with its rebuild flag: 0 only when the same page was drawn in the last
   frame and the menus did not just close), the page drawn remembered
   (0x431026), then the buttons. Under open menus the original draws none
   of it; the port draws the kept pictures without advancing them. */
void hud_draw_sidebar(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                      const HudAssets *assets, HudKept *kept, bool menus_open)
{
    const Side *side = &world->sides[interface->local_side];
    HudClocks *clocks = &kept->clocks;
    if (!clocks->ready) set_up_clocks(clocks, data);
    if (menus_open) {
        clocks->menus_were_open = true;
    } else if (clocks->menus_were_open) {
        clocks->menus_were_open = false;
        clocks->redraw_frames = 2;    /* 0x510414 = 0x510418 = 1 when the pages close */
    }
    /* the interface frame: sidebar and top bar from the background image */
    if (buffer->true_colour && assets->background16 != NULL) {
        /* UIBB.R16: the 16-bit frame */
        framebuffer_copy_rect15(buffer, assets->background16, VIEW_WIDTH, 0, SCREEN_WIDTH - VIEW_WIDTH, SCREEN_HEIGHT);
        framebuffer_copy_rect15(buffer, assets->background16, 0, 0, VIEW_WIDTH, VIEW_TOP);
    } else {
        framebuffer_copy_rect(buffer, assets->background, VIEW_WIDTH, 0, SCREEN_WIDTH - VIEW_WIDTH, SCREEN_HEIGHT);
        framebuffer_copy_rect(buffer, assets->background, 0, 0, VIEW_WIDTH, VIEW_TOP);
    }
    hud_draw_radar(buffer, interface, world, data, assets, &kept->radar);
    draw_power_bar(buffer, world, interface, assets);
    draw_credits(buffer, world, data, assets, (uint32_t)side->spice + (uint32_t)side->cash);
    draw_timer_and_messages(buffer, interface, world, assets);
    /* under the menus the clocks are shown as kept, not refreshed */
    bool advance = !menus_open;
    bool rebuild = clocks->page_drawn != interface->sidebar_page || clocks->redraw_frames > 0;
    switch (interface->sidebar_page) {
    case PAGE_STARPORT: draw_starport_page(buffer, interface, world, data, assets); break;
    case PAGE_UPGRADE: draw_upgrade_page(buffer, interface, world, data, assets, clocks, advance, rebuild); break;
    default: draw_build_page(buffer, interface, world, data, assets, clocks, advance, rebuild); break;
    }
    if (advance) {
        clocks->page_drawn = interface->sidebar_page;
        if (clocks->redraw_frames > 0) clocks->redraw_frames--;
    }
    draw_sidebar_buttons(buffer, interface, world, assets, &kept->buttons);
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
