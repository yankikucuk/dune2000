#include "interface/credits_page.h"

#include <stdlib.h>
#include <string.h>

static const ClipRect SCREEN_CLIP = {0, 0, SCREEN_WIDTH, SCREEN_HEIGHT};

void credits_open(MenuSystem *menu)
{
    credits_close(menu);
    CreditsScroller *credits = calloc(1, sizeof *credits);
    if (credits == NULL) return;
    menu_set_input_enabled(menu, false);        /* 0x425389 */
    int first = menu_text_id(menu, "CreditsStart");
    int last = menu_text_id(menu, "CreditsEnd");
    /* a screen of empty lines first, so the text comes in from the bottom */
    int blanks = (CREDITS_BOTTOM - CREDITS_TOP) / CREDITS_LINE + 1;
    int texts = first >= 0 && last >= first ? last - first + 1 : 0;
    credits->line_count = blanks + texts;
    credits->lines = calloc((size_t)credits->line_count, sizeof *credits->lines);
    if (credits->lines == NULL) {
        free(credits);
        return;
    }
    for (int i = 0; i < texts; i++) {
        const char *text = menu_text(menu, first + i);
        credits->lines[blanks + i] = text[0] != 0 ? text : NULL;
    }
    credits->total = (unsigned)(CREDITS_LINE * credits->line_count);
    credits->step_ms = menu->now_ms;
    menu->credits = credits;
}

void credits_close(MenuSystem *menu)
{
    if (menu->credits == NULL) return;
    free(menu->credits->lines);
    free(menu->credits);
    menu->credits = NULL;
    menu_set_input_enabled(menu, true);         /* 0x425621 */
}

int credits_line_level(int y)
{
    if (y <= CREDITS_TOP || y >= CREDITS_BOTTOM) return -1;
    int fade = 0;
    if (y > CREDITS_BOTTOM - CREDITS_FADE) {
        fade = abs(CREDITS_BOTTOM - y);
    } else if (y < CREDITS_TOP + CREDITS_FADE) {
        fade = abs(y - CREDITS_TOP);
    } else {
        return 32;
    }
    if (fade > CREDITS_FADE) fade = CREDITS_FADE;
    return fade * 32 / CREDITS_FADE;
}

void credits_draw_text(MenuSystem *menu, Framebuffer *buffer, const char *text, int left, int right, int y,
                       MenuColour colour, int level)
{
    const Font *font = menu->hud->font;
    const uint8_t *map = menu->hud->font_map;
    int x = left + (right - left - font_string_width(font, map, text)) / 2;
    /* DrawStringCentered (0x416170) outside the fade bands, and in 8-bit
       colour DrawStringCenteredBlend draws the plain index as well
       (0x41a3ba); both in the exact colour of the row (DrawString 0x415d20) */
    HudPen pen = menu_pen(menu, buffer, colour);
    if (!buffer->true_colour || level >= 32) {
        hud_draw_text_pen(buffer, menu->hud, x, y, text, pen);
        return;
    }
    uint16_t ink = pen.pixel;
    int keep = 32 - level;
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        if (*p == ' ') {
            x += font->space_advance;
            continue;
        }
        const Glyph *glyph = font_glyph(font, map, *p);
        if (glyph == NULL) continue;
        for (int row = 0; row < glyph->height; row++) {
            for (int column = 0; column < glyph->width; column++) {
                int px = x + column, py = y + row;
                if (glyph->pixels[row * glyph->width + column] == 0) continue;
                if (px < SCREEN_CLIP.left || px >= SCREEN_CLIP.right || py < SCREEN_CLIP.top || py >= SCREEN_CLIP.bottom) continue;
                uint16_t *pixel = &buffer->rgb[py * SCREEN_WIDTH + px];
                int red = (((*pixel & 0x7c00) * keep + (ink & 0x7c00) * level) >> 5) & 0x7c00;
                int green = (((*pixel & 0x03e0) * keep + (ink & 0x03e0) * level) >> 5) & 0x03e0;
                int blue = (((*pixel & 0x001f) * keep + (ink & 0x001f) * level) >> 5) & 0x001f;
                *pixel = (uint16_t)(red | green | blue);
            }
        }
        x += glyph->width + font->spacing;
    }
}

void credits_draw(MenuSystem *menu, Framebuffer *buffer)
{
    CreditsScroller *credits = menu->credits;
    if (credits == NULL) return;
    if (credits->offset >= credits->total) {
        /* the end: two seconds, then from the start again */
        if (menu->now_ms - credits->end_ms > CREDITS_RESTART_MS) credits->offset = 0;
        return;
    }
    int first = (int)(credits->offset / CREDITS_LINE);
    int last = first + (CREDITS_BOTTOM - CREDITS_TOP) / CREDITS_LINE;
    if (last > credits->line_count - 1) last = credits->line_count - 1;
    int y = CREDITS_TOP - (int)(credits->offset % CREDITS_LINE);
    MenuColour white = menu_colour(menu, "White");
    for (int line = first; line <= last; line++, y += CREDITS_LINE) {
        int level = credits_line_level(y);
        if (credits->lines[line] == NULL || level < 0) continue;
        credits_draw_text(menu, buffer, credits->lines[line], CREDITS_LEFT, CREDITS_RIGHT, y, white, level);
    }
    if (menu->now_ms - credits->step_ms > CREDITS_STEP_MS) {
        credits->step_ms = menu->now_ms;
        credits->offset += CREDITS_STEP;
    }
    if (credits->offset >= credits->total) credits->end_ms = menu->now_ms;
}
