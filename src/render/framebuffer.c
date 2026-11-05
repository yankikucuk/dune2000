#include "render/framebuffer.h"

#include <stdbool.h>
#include <string.h>

void framebuffer_clear(Framebuffer *buffer, uint8_t colour)
{
    memset(buffer->pixels, colour, sizeof buffer->pixels);
}

/* Shared clipping of the original prologue (spec 4.7): compute the source
   rectangle and the clamped destination. Returns false when nothing is visible. */
static bool clip_blit(const ClipRect *clip, int *x, int *y, int width, int height,
                      int *source_left, int *source_top, int *visible_width, int *visible_height)
{
    int left = *x, top = *y, right = *x + width, bottom = *y + height;
    if (left >= clip->right || top >= clip->bottom || right <= clip->left || bottom <= clip->top) {
        return false;
    }
    *source_left = 0;
    *source_top = 0;
    if (left < clip->left) {
        *source_left = clip->left - left;
        left = clip->left;
    }
    if (top < clip->top) {
        *source_top = clip->top - top;
        top = clip->top;
    }
    if (right > clip->right) {
        right = clip->right;
    }
    if (bottom > clip->bottom) {
        bottom = clip->bottom;
    }
    *x = left;
    *y = top;
    *visible_width = right - left;
    *visible_height = bottom - top;
    return *visible_width > 0 && *visible_height > 0;
}

void framebuffer_blit_opaque(Framebuffer *buffer, const ClipRect *clip, int x, int y,
                             const uint8_t *pixels, int width, int height)
{
    int source_left, source_top, visible_width, visible_height;
    if (!clip_blit(clip, &x, &y, width, height, &source_left, &source_top, &visible_width, &visible_height)) {
        return;
    }
    for (int row = 0; row < visible_height; row++) {
        memcpy(&buffer->pixels[(y + row) * SCREEN_WIDTH + x],
               &pixels[(source_top + row) * width + source_left], (size_t)visible_width);
    }
}

void framebuffer_blit_transparent(Framebuffer *buffer, const ClipRect *clip, int x, int y,
                                  const uint8_t *pixels, int width, int height)
{
    int source_left, source_top, visible_width, visible_height;
    if (!clip_blit(clip, &x, &y, width, height, &source_left, &source_top, &visible_width, &visible_height)) {
        return;
    }
    for (int row = 0; row < visible_height; row++) {
        uint8_t *destination = &buffer->pixels[(y + row) * SCREEN_WIDTH + x];
        const uint8_t *source = &pixels[(source_top + row) * width + source_left];
        for (int column = 0; column < visible_width; column++) {
            if (source[column] != 0) {
                destination[column] = source[column];
            }
        }
    }
}

void framebuffer_blit_shade(Framebuffer *buffer, const ClipRect *clip, int x, int y,
                            const uint8_t *levels, int width, int height, const uint8_t darken[32][256])
{
    int left = x < clip->left ? clip->left : x;
    int top = y < clip->top ? clip->top : y;
    int right = x + width > clip->right ? clip->right : x + width;
    int bottom = y + height > clip->bottom ? clip->bottom : y + height;
    for (int row = top; row < bottom; row++) {
        const uint8_t *source = levels + (row - y) * width + (left - x);
        uint8_t *destination = buffer->pixels + row * SCREEN_WIDTH + left;
        for (int column = left; column < right; column++) {
            uint8_t level = *source++;
            *destination = darken[level & 31][*destination];
            destination++;
        }
    }
}
