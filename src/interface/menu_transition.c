#include "interface/menu_transition.h"

#include <stdlib.h>
#include <string.h>

#define FRAME_PIXELS (SCREEN_WIDTH * SCREEN_HEIGHT)

void transition_blend(uint16_t *out, const uint16_t *old_frame, const uint16_t *new_frame, const ClipRect *rect, int level)
{
    int keep = TRANSITION_BLEND_END - level;
    for (int y = rect->top; y < rect->bottom; y++) {
        for (int x = rect->left; x < rect->right; x++) {
            int index = y * SCREEN_WIDTH + x;
            int to = new_frame[index], from = old_frame[index];
            int red = (((to & 0x7c00) * level + (from & 0x7c00) * keep) >> 5) & 0x7c00;
            int green = (((to & 0x03e0) * level + (from & 0x03e0) * keep) >> 5) & 0x03e0;
            int blue = (((to & 0x001f) * level + (from & 0x001f) * keep) >> 5) & 0x001f;
            out[index] = (uint16_t)(red | green | blue);
        }
    }
}

/* The checkerboard of 0x45af20 / 0x45b090: one flag starts set for an even
   counter, flips at every row start and before every pixel; a pixel is
   changed when the flipped flag is clear. */
static bool first_phase(int counter)
{
    return counter % 2 == 0;
}

void transition_darken(uint16_t *out, const ClipRect *rect, int counter)
{
    bool phase = first_phase(counter);
    for (int y = rect->top; y < rect->bottom; y++) {
        phase = !phase;
        for (int x = rect->left; x < rect->right; x++) {
            phase = !phase;
            if (phase) continue;
            int index = y * SCREEN_WIDTH + x;
            uint16_t half = (uint16_t)(out[index] >> 1);
            out[index] = (uint16_t)(half & (0x3c00 | 0x01e0 | 0x000f));
        }
    }
}

void transition_reveal(uint16_t *out, const uint16_t *new_frame, const ClipRect *rect, int counter)
{
    int shift = (TRANSITION_FADE_STEPS - counter) / 2;
    bool phase = first_phase(counter);
    for (int y = rect->top; y < rect->bottom; y++) {
        phase = !phase;
        for (int x = rect->left; x < rect->right; x++) {
            phase = !phase;
            if (phase) continue;
            int index = y * SCREEN_WIDTH + x;
            int source = new_frame[index];
            int red = ((source & 0x7c00) >> shift) & 0x7c00;
            int green = ((source & 0x03e0) >> shift) & 0x03e0;
            int blue = ((source & 0x001f) >> shift) & 0x001f;
            out[index] = (uint16_t)(red | green | blue);
        }
    }
}

void transition_arm(MenuTransition *transition, int mode, bool entering, const ClipRect *page_rect)
{
    transition->mode = mode;
    transition->entering = entering;
    transition->counter = 0;
    transition->active = true;
    transition->start_pending = true;
    /* 0x41e523: the fades cover the screen, the others the page */
    if (mode == TRANSITION_FADE || mode == TRANSITION_FADE_ALTERNATE) {
        transition->rect = (ClipRect){0, 0, SCREEN_WIDTH, SCREEN_HEIGHT};
    } else {
        transition->rect = *page_rect;
    }
}

/* The end of a transition: optionally the new frame shown whole (0x4188a0). */
static bool finish(MenuTransition *transition, bool show_new)
{
    if (show_new && transition->shown != NULL && transition->new_frame != NULL) {
        memcpy(transition->shown, transition->new_frame, sizeof *transition->shown * FRAME_PIXELS);
    }
    transition->counter = 0;
    transition->active = false;
    transition->captured = false;
    return false;
}

static bool blend_step(MenuTransition *transition)
{
    if (transition->counter >= TRANSITION_BLEND_END) return finish(transition, true);
    transition_blend(transition->shown, transition->old_frame, transition->new_frame, &transition->rect, transition->counter);
    int before = transition->counter;
    transition->counter += 4;
    if (before > TRANSITION_BLEND_END - 4) transition->counter = TRANSITION_BLEND_END;
    return true;
}

static bool fade_step(MenuTransition *transition, unsigned now_ms)
{
    if (now_ms - transition->last_step_ms < TRANSITION_STEP_MS) return true;
    transition->last_step_ms = now_ms;
    /* an entering fade swaps the halves' order before the first one */
    if (!transition->old_faded && !transition->new_shown && transition->entering) {
        transition->mode = transition->mode == TRANSITION_FADE ? TRANSITION_FADE_ALTERNATE : TRANSITION_FADE;
    }
    if (transition->counter > TRANSITION_FADE_STEPS) return finish(transition, true);
    if (transition->mode == TRANSITION_FADE_ALTERNATE) {
        transition->old_faded = true;
        transition_darken(transition->shown, &transition->rect, transition->counter);
        if (transition->counter >= TRANSITION_FADE_STEPS) transition->counter = 0;
    } else {
        transition->new_shown = true;
        transition_reveal(transition->shown, transition->new_frame, &transition->rect, transition->counter);
    }
    int before = transition->counter;
    transition->counter = before + 1;
    if (before > TRANSITION_FADE_STEPS - 1) transition->counter = TRANSITION_FADE_STEPS;
    if (before < TRANSITION_FADE_STEPS - 1) return true;
    /* one half done: the other half next, or the end */
    transition->counter = 0;
    if (!transition->old_faded) {
        transition->mode = TRANSITION_FADE_ALTERNATE;
        return true;
    }
    if (!transition->new_shown) {
        transition->mode = TRANSITION_FADE;
        return true;
    }
    return finish(transition, true);
}

bool transition_step(MenuTransition *transition, unsigned now_ms, bool allowed)
{
    if (!transition->active) return false;
    if (!allowed) return finish(transition, false);
    if (!transition->captured) {
        /* armed but nothing captured (a SKIP page, 0x45a8de, or no redraw
           since): it ends on this update and the input comes back */
        transition->start_pending = false;
        return finish(transition, false);
    }
    if (transition->mode == TRANSITION_BLEND) return blend_step(transition);
    if (transition->mode == TRANSITION_FADE || transition->mode == TRANSITION_FADE_ALTERNATE) {
        return fade_step(transition, now_ms);
    }
    return finish(transition, false);
}

bool transition_capture(MenuTransition *transition, const uint16_t *screen_before, const uint16_t *pages_now, bool allowed)
{
    transition->start_pending = false;
    if (!allowed) {
        finish(transition, false);
        return false;
    }
    if (transition->mode == TRANSITION_NONE) return false;
    size_t bytes = sizeof(uint16_t) * FRAME_PIXELS;
    if (transition->old_frame == NULL) transition->old_frame = malloc(bytes);
    if (transition->new_frame == NULL) transition->new_frame = malloc(bytes);
    if (transition->shown == NULL) transition->shown = malloc(bytes);
    if (transition->old_frame == NULL || transition->new_frame == NULL || transition->shown == NULL) {
        finish(transition, false);
        return false;
    }
    memcpy(transition->old_frame, screen_before, bytes);
    memcpy(transition->new_frame, pages_now, bytes);
    memcpy(transition->shown, screen_before, bytes);
    transition->counter = 0;
    transition->old_faded = transition->new_shown = false;
    transition->captured = true;
    return true;
}

void transition_free(MenuTransition *transition)
{
    free(transition->old_frame);
    free(transition->new_frame);
    free(transition->shown);
    transition->old_frame = transition->new_frame = transition->shown = NULL;
}
