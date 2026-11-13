/* CValueBar (value-bar.md): a horizontal slider over an unsigned range
   with a step. The thumb is a fifth of the bar wide; a press on it starts
   a drag, a press beside it steps the value once and then every 200 ms
   while the button is held; the bar's commands run when the button is
   released (CInterface::OnLButtonUp 0x41f88d). */
#include "interface/menu_widgets.h"

#include "interface/menu_commands.h"

#include <stdio.h>
#include <stdlib.h>

#define AUTO_REPEAT_MS 0xc8u      /* 0x47482f: 200 ms between steps */
#define NUMBER_BOX_WIDTH 0x28     /* 0x47517a: the box right of the bar */

/* The thumb's width, a signed fifth of the bar (imul 0x66666667, sar 1). */
static int thumb_width(const MenuWidget *bar)
{
    return bar->width / 5;
}

/* The thumb placed on the value: x + (w - w / 5) * (value - min) /
   (max - min), multiplied and divided unsigned. An empty range would be a
   division by zero in the original (an exception that ends the program);
   the port leaves the thumb at the bar's left end instead
   (docs/KNOWN-DIFFERENCES.md). */
static void place_thumb(MenuWidget *bar)
{
    uint32_t range = (uint32_t)bar->maximum - (uint32_t)bar->minimum;
    uint32_t span = (uint32_t)(bar->width - thumb_width(bar));
    uint32_t offset = range != 0 ? span * ((uint32_t)bar->value - (uint32_t)bar->minimum) / range : 0;
    bar->thumb_left = (int)(offset + (uint32_t)bar->x);
    bar->thumb_right = bar->thumb_left + thumb_width(bar);
}

/* The four unsigned clamps every value change makes: the range, then the
   page's limits. */
static uint32_t clamp_value(const MenuWidget *bar, uint32_t value)
{
    if (value < (uint32_t)bar->minimum) value = (uint32_t)bar->minimum;
    if (value > (uint32_t)bar->maximum) value = (uint32_t)bar->maximum;
    if (value < (uint32_t)bar->low_limit) value = (uint32_t)bar->low_limit;
    if (value > (uint32_t)bar->high_limit) value = (uint32_t)bar->high_limit;
    return value;
}

void menu_value_bar_set(MenuWidget *bar, uint32_t value)
{
    uint32_t clamped = clamp_value(bar, value);
    if ((uint32_t)bar->value == clamped) return;
    bar->value = (int)clamped;
    place_thumb(bar);
}

void menu_value_bar_construct(MenuWidget *bar, uint32_t minimum, uint32_t maximum, uint32_t step, uint32_t value)
{
    bar->minimum = (int)minimum;
    bar->maximum = (int)maximum;
    bar->low_limit = (int)minimum;
    bar->high_limit = (int)maximum;
    bar->step = (int)step;
    /* 0x474605: value + 1 first, so the inlined setter always takes the
       clamped value; the limits equal the range here */
    bar->value = (int)(value + 1);
    menu_value_bar_set(bar, value);
    /* 0x47469f: the drag state, and the thumb placed once more */
    bar->drag_offset = 0;
    bar->dragging = false;
    bar->repeating = false;
    place_thumb(bar);
}

/* One step toward the pointer (0x474bfd..0x474d2e, the same in
   AutoRepeat 0x47485f..0x4749c7): left of the thumb the value goes down
   by the step (unsigned, so below the step it wraps and is clamped to the
   maximum, a faithful quirk), right of it up. False when the pointer is
   on the thumb or the value did not change. */
static bool step_toward(MenuWidget *bar, int x)
{
    uint32_t value;
    if (x < bar->thumb_left) {
        value = (uint32_t)bar->value - (uint32_t)bar->step;
    } else if (x > bar->thumb_right) {
        value = (uint32_t)bar->value + (uint32_t)bar->step;
    } else {
        return false;
    }
    value = clamp_value(bar, value);
    if ((uint32_t)bar->value == value) return false;
    bar->value = (int)value;
    place_thumb(bar);
    return true;
}

static bool inside_bar(const MenuWidget *bar, int x, int y)
{
    return x >= bar->x && x < bar->x + bar->width && y >= bar->y && y < bar->y + bar->height;
}

void menu_value_bar_mouse_down(MenuSystem *menu, MenuWidget *bar, int x, int y)
{
    /* the network option lock (0x474a0d..0x474b55) needs a session */
    if (!inside_bar(bar, x, y)) return;
    if (x >= bar->thumb_left && x < bar->thumb_right) {
        /* 0x474bc8: grab the thumb where the pointer is */
        bar->drag_offset = menu->mouse_x - bar->thumb_left;
        bar->dragging = true;
        return;
    }
    if (x >= bar->thumb_left && x <= bar->thumb_right) return;     /* 0x474ca9: on the thumb's right edge */
    step_toward(bar, x);
    /* 0x474d5c: the auto-repeat starts whether the value moved or not */
    bar->repeat_ms = menu->now_ms;
    bar->repeating = true;
}

void menu_value_bar_drag(MenuWidget *bar, int x)
{
    int thumb = bar->thumb_right - bar->thumb_left;
    int width = bar->width;
    int left = x - bar->drag_offset;
    uint32_t value, top;
    if (left <= bar->x) {
        value = (uint32_t)bar->minimum;
        top = (uint32_t)bar->maximum;
    } else if (left >= bar->x + width - thumb) {
        top = (uint32_t)bar->maximum;
        value = top;
        if (value < (uint32_t)bar->minimum) value = (uint32_t)bar->minimum;
    } else {
        /* 0x474e83: the thumb follows the pointer; the value is computed
           on the x87 as min - fraction * 100.0f * (range / step) * step *
           -0.01f and truncated (ftol). The float -0.01f keeps the exact
           product off every integer, so double precision gives the same
           truncation as the 64-bit mantissa of the x87. */
        bar->thumb_left = left;
        bar->thumb_right = left + width / 5;
        uint32_t minimum = (uint32_t)bar->minimum, maximum = (uint32_t)bar->maximum, step = (uint32_t)bar->step;
        if (step == 0) return;      /* the original divides by zero (docs/KNOWN-DIFFERENCES.md) */
        double fraction = ((double)left - bar->x) / ((double)(bar->x + width) - bar->x - thumb);
        double scaled = fraction * 100.0f * (double)(int32_t)((maximum - minimum) / step) * (double)(int32_t)step *
                        (double)-0.01f;
        value = (uint32_t)(int64_t)((double)minimum - scaled);
        if (value % step != 0) value = value / step * step;
        value = clamp_value(bar, value);
        bar->value = (int)value;
        return;
    }
    if (value > top) value = top;
    if (value < (uint32_t)bar->low_limit) value = (uint32_t)bar->low_limit;
    if (value > (uint32_t)bar->high_limit) value = (uint32_t)bar->high_limit;
    if ((uint32_t)bar->value == value) return;
    bar->value = (int)value;
    place_thumb(bar);
}

void menu_value_bar_auto_repeat(MenuSystem *menu, MenuWidget *bar, int x, int y)
{
    int elapsed = (int)(bar->repeat_ms - menu->now_ms);
    if ((unsigned)abs(elapsed) < AUTO_REPEAT_MS) return;
    bar->repeat_ms = menu->now_ms;
    if (!inside_bar(bar, x, y)) return;
    step_toward(bar, x);
}

void menu_value_bar_mouse_up(MenuSystem *menu, MenuPage *page, MenuWidget *bar)
{
    if (bar->dragging) {
        /* 0x41f8c7: the thumb back on the value */
        place_thumb(bar);
        menu_command_value_changed(menu, page, bar);
        menu_run_commands(menu, page, bar, false);
        bar->dragging = false;
    } else if (bar->repeating) {
        menu_command_value_changed(menu, page, bar);
        menu_run_commands(menu, page, bar, false);
        bar->repeating = false;
    }
}

void menu_value_bar_draw(MenuSystem *menu, Framebuffer *buffer, const MenuWidget *bar)
{
    /* colours: 0 bar, 1 thumb, 2 highlight, 3 lowlight, 4 number, 5 number back */
    if (bar->image[0] != NULL) {
        menu_blit_clipped(buffer, bar->image[0], bar->x, bar->y, bar->x, bar->y, bar->x + bar->width, bar->y + bar->height);
    } else {
        menu_bevel_box(menu, buffer, bar->x, bar->y, bar->width, bar->height, bar->colour[0], bar->colour[2], bar->colour[3]);
    }
    if (bar->maximum == 0) return;     /* 0x4750a8: no thumb and no number */
    int thumb = bar->thumb_right - bar->thumb_left;
    if (bar->image[1] != NULL) {
        menu_blit_clipped(buffer, bar->image[1], bar->thumb_left, bar->y, bar->thumb_left, bar->y, bar->thumb_right,
                          bar->y + bar->height);
    } else if (bar->dragging) {
        /* 0x4750e8: the dragged thumb looks pressed */
        menu_bevel_box(menu, buffer, bar->thumb_left, bar->y, thumb, bar->height, bar->colour[1], bar->colour[3], bar->colour[2]);
    } else {
        menu_bevel_box(menu, buffer, bar->thumb_left, bar->y, thumb, bar->height, bar->colour[1], bar->colour[2], bar->colour[3]);
    }
    if (!bar->shows_number) return;
    /* 0x47516e: a 0x28-pixel box one pixel right of the bar; with the back
       colour 0 (Transparent) the original restores the screen it saved
       there, which a full redraw leaves as it is (above a game the
       original saved nothing, docs/KNOWN-DIFFERENCES.md) */
    int box_x = bar->x + bar->width + 1;
    if (bar->colour[5] != MENU_COLOUR_TRANSPARENT) {
        menu_bevel_box(menu, buffer, box_x, bar->y, NUMBER_BOX_WIDTH, bar->height, bar->colour[5], bar->colour[5],
                       bar->colour[5]);
    }
    char number[16];
    snprintf(number, sizeof number, "%d", bar->value);   /* _itoa (0x4b8ef0), base 10, of the value as an int */
    menu_draw_string(menu, buffer, box_x + 3, bar->y, number, bar->colour[4]);
}
