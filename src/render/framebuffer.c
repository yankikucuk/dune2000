#include "render/framebuffer.h"

#include "data/palette.h"
#include "data/resource.h"

#include <stdbool.h>
#include <string.h>

/* Every 8-bit write goes through here: the index in 8-bit mode, its colour in 16-bit mode. */
static inline void put_index(Framebuffer *buffer, int offset, uint8_t index)
{
    if (buffer->true_colour) buffer->rgb[offset] = buffer->lut[index];
    else buffer->pixels[offset] = index;
}

void framebuffer_set_palette(Framebuffer *buffer, const Palette *palette)
{
    for (int i = 0; i < 256; i++) buffer->lut[i] = rgb15(palette->red[i], palette->green[i], palette->blue[i]);
}

void framebuffer_put(Framebuffer *buffer, int x, int y, uint8_t colour)
{
    if (x < 0 || y < 0 || x >= SCREEN_WIDTH || y >= SCREEN_HEIGHT) return;
    put_index(buffer, y * SCREEN_WIDTH + x, colour);
}

void framebuffer_clear(Framebuffer *buffer, uint8_t colour)
{
    if (buffer->true_colour) {
        uint16_t value = buffer->lut[colour];
        for (int i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT; i++) buffer->rgb[i] = value;
    } else {
        memset(buffer->pixels, colour, sizeof buffer->pixels);
    }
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
    if (right > clip->right) right = clip->right;
    if (bottom > clip->bottom) bottom = clip->bottom;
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
    if (!clip_blit(clip, &x, &y, width, height, &source_left, &source_top, &visible_width, &visible_height)) return;
    for (int row = 0; row < visible_height; row++) {
        const uint8_t *source = &pixels[(source_top + row) * width + source_left];
        int offset = (y + row) * SCREEN_WIDTH + x;
        if (!buffer->true_colour) {
            memcpy(&buffer->pixels[offset], source, (size_t)visible_width);
        } else {
            for (int column = 0; column < visible_width; column++) buffer->rgb[offset + column] = buffer->lut[source[column]];
        }
    }
}

void framebuffer_blit_transparent(Framebuffer *buffer, const ClipRect *clip, int x, int y,
                                  const uint8_t *pixels, int width, int height)
{
    int source_left, source_top, visible_width, visible_height;
    if (!clip_blit(clip, &x, &y, width, height, &source_left, &source_top, &visible_width, &visible_height)) return;
    for (int row = 0; row < visible_height; row++) {
        const uint8_t *source = &pixels[(source_top + row) * width + source_left];
        int offset = (y + row) * SCREEN_WIDTH + x;
        for (int column = 0; column < visible_width; column++) {
            if (source[column] != 0) put_index(buffer, offset + column, source[column]);
        }
    }
}

/* Darken by a level 0..31: the 8-bit DARKEN table, or SUB per 5-bit channel in 16-bit mode (0x419220). */
static inline uint16_t darken15(uint16_t value, int level)
{
    int red = ((value >> 10) & 31) - level, green = ((value >> 5) & 31) - level, blue = (value & 31) - level;
    if (red < 0) red = 0;
    if (green < 0) green = 0;
    if (blue < 0) blue = 0;
    return (uint16_t)((red << 10) | (green << 5) | blue);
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
        int offset = row * SCREEN_WIDTH + left;
        for (int column = left; column < right; column++, offset++) {
            int level = *source++ & 31;
            if (buffer->true_colour) buffer->rgb[offset] = darken15(buffer->rgb[offset], level);
            else buffer->pixels[offset] = darken[level][buffer->pixels[offset]];
        }
    }
}

void framebuffer_fill(Framebuffer *buffer, const ClipRect *clip, int x, int y, int width, int height, uint8_t colour)
{
    int left = x < clip->left ? clip->left : x;
    int top = y < clip->top ? clip->top : y;
    int right = x + width > clip->right ? clip->right : x + width;
    int bottom = y + height > clip->bottom ? clip->bottom : y + height;
    for (int row = top; row < bottom; row++) {
        for (int column = left; column < right; column++) put_index(buffer, row * SCREEN_WIDTH + column, colour);
    }
}

void framebuffer_hline(Framebuffer *buffer, const ClipRect *clip, int x, int y, int width, uint8_t colour)
{
    framebuffer_fill(buffer, clip, x, y, width, 1, colour);
}

void framebuffer_vline(Framebuffer *buffer, const ClipRect *clip, int x, int y, int height, uint8_t colour)
{
    framebuffer_fill(buffer, clip, x, y, 1, height, colour);
}

void framebuffer_copy_rect(Framebuffer *buffer, const uint8_t *source, int x, int y, int width, int height)
{
    for (int row = y; row < y + height && row < SCREEN_HEIGHT; row++) {
        for (int column = x; column < x + width && column < SCREEN_WIDTH; column++) {
            put_index(buffer, row * SCREEN_WIDTH + column, source[row * SCREEN_WIDTH + column]);
        }
    }
}

void framebuffer_copy_rect15(Framebuffer *buffer, const uint16_t *source, int x, int y, int width, int height)
{
    for (int row = y; row < y + height && row < SCREEN_HEIGHT; row++) {
        for (int column = x; column < x + width && column < SCREEN_WIDTH; column++) {
            buffer->rgb[row * SCREEN_WIDTH + column] = source[row * SCREEN_WIDTH + column] & 0x7fff;
        }
    }
}

void framebuffer_blit_mono(Framebuffer *buffer, const ClipRect *clip, int x, int y,
                           const uint8_t *pixels, int width, int height, uint8_t colour)
{
    int left = x < clip->left ? clip->left : x;
    int top = y < clip->top ? clip->top : y;
    int right = x + width > clip->right ? clip->right : x + width;
    int bottom = y + height > clip->bottom ? clip->bottom : y + height;
    for (int row = top; row < bottom; row++) {
        const uint8_t *source = pixels + (row - y) * width + (left - x);
        for (int column = left; column < right; column++, source++) {
            if (*source) put_index(buffer, row * SCREEN_WIDTH + column, colour);
        }
    }
}

void framebuffer_blit_remap(Framebuffer *buffer, const ClipRect *clip, int x, int y,
                            const uint8_t *pixels, int width, int height, const uint8_t remap[256])
{
    int left = x < clip->left ? clip->left : x;
    int top = y < clip->top ? clip->top : y;
    int right = x + width > clip->right ? clip->right : x + width;
    int bottom = y + height > clip->bottom ? clip->bottom : y + height;
    for (int row = top; row < bottom; row++) {
        const uint8_t *source = pixels + (row - y) * width + (left - x);
        for (int column = left; column < right; column++, source++) {
            if (*source) put_index(buffer, row * SCREEN_WIDTH + column, remap[*source]);
        }
    }
}

void framebuffer_blit_remap_shadow(Framebuffer *buffer, const ClipRect *clip, int x, int y,
                                   const uint8_t *pixels, int width, int height, const uint8_t remap[256],
                                   const uint8_t half[256])
{
    int left = x < clip->left ? clip->left : x;
    int top = y < clip->top ? clip->top : y;
    int right = x + width > clip->right ? clip->right : x + width;
    int bottom = y + height > clip->bottom ? clip->bottom : y + height;
    for (int row = top; row < bottom; row++) {
        const uint8_t *source = pixels + (row - y) * width + (left - x);
        for (int column = left; column < right; column++, source++) {
            int offset = row * SCREEN_WIDTH + column;
            if (*source == 0) continue;
            if (*source == 1) {
                if (buffer->true_colour) buffer->rgb[offset] = (uint16_t)((buffer->rgb[offset] >> 1) & 0x3def);
                else buffer->pixels[offset] = half[buffer->pixels[offset]];
            } else {
                put_index(buffer, offset, remap[*source]);
            }
        }
    }
}

static bool is_key15(uint16_t value)
{
    return (value & 0x8000) || (value & 0x7fff) == 0x7c1f || value == 0xf81f;
}

void framebuffer_blit_rgb15(Framebuffer *buffer, const ClipRect *clip, int x, int y,
                            const uint16_t *pixels, int width, int height, bool transparent)
{
    int source_left, source_top, visible_width, visible_height;
    if (!clip_blit(clip, &x, &y, width, height, &source_left, &source_top, &visible_width, &visible_height)) return;
    for (int row = 0; row < visible_height; row++) {
        const uint16_t *source = &pixels[(source_top + row) * width + source_left];
        uint16_t *destination = &buffer->rgb[(y + row) * SCREEN_WIDTH + x];
        for (int column = 0; column < visible_width; column++) {
            if (transparent && is_key15(source[column])) continue;
            destination[column] = source[column] & 0x7fff;
        }
    }
}

static inline uint16_t half15(uint16_t value)
{
    return (uint16_t)((value >> 1) & 0x3def);
}

void framebuffer_blit_paletted(Framebuffer *buffer, const ClipRect *clip, int x, int y,
                               const uint8_t *pixels, int width, int height, const uint16_t palette[256], bool shadow)
{
    int source_left, source_top, visible_width, visible_height;
    if (!clip_blit(clip, &x, &y, width, height, &source_left, &source_top, &visible_width, &visible_height)) return;
    for (int row = 0; row < visible_height; row++) {
        const uint8_t *source = &pixels[(source_top + row) * width + source_left];
        uint16_t *destination = &buffer->rgb[(y + row) * SCREEN_WIDTH + x];
        for (int column = 0; column < visible_width; column++) {
            uint8_t index = source[column];
            if (index == 0) continue;
            if (index == 1 && shadow) destination[column] = half15(destination[column]);
            else destination[column] = palette[index] & 0x7fff;
        }
    }
}

void framebuffer_blit_paletted_grey(Framebuffer *buffer, const ClipRect *clip, int x, int y,
                                    const uint8_t *pixels, int width, int height, const uint16_t palette[256])
{
    int source_left, source_top, visible_width, visible_height;
    if (!clip_blit(clip, &x, &y, width, height, &source_left, &source_top, &visible_width, &visible_height)) return;
    for (int row = 0; row < visible_height; row++) {
        const uint8_t *source = &pixels[(source_top + row) * width + source_left];
        uint16_t *destination = &buffer->rgb[(y + row) * SCREEN_WIDTH + x];
        for (int column = 0; column < visible_width; column++) {
            uint16_t value = palette[source[column]];
            int grey = (((value >> 10) & 31) + ((value >> 5) & 31) + (value & 31)) / 3 + 3;
            if (grey > 31) grey = 31;
            destination[column] = (uint16_t)((grey << 10) | (grey << 5) | grey);
        }
    }
}

void framebuffer_blit_image(Framebuffer *buffer, const ClipRect *clip, const ResourceImage *image, int x, int y,
                            const uint16_t *house)
{
    if (image == NULL || image->pixels == NULL) return;
    if (image->depth == 16) {
        if (buffer->true_colour) {
            framebuffer_blit_rgb15(buffer, clip, x, y, (const uint16_t *)(const void *)image->pixels, image->width, image->height, true);
        }
        return;
    }
    if (buffer->true_colour && image->palette != NULL) {
        uint16_t palette[256];
        memcpy(palette, image->palette, sizeof palette);
        if (house != NULL) memcpy(palette + 240, house, 16 * sizeof *house);    /* draw flag 0x08 */
        framebuffer_blit_paletted(buffer, clip, x, y, image->pixels, image->width, image->height, palette, true);
        return;
    }
    framebuffer_blit_transparent(buffer, clip, x, y, image->pixels, image->width, image->height);
}
