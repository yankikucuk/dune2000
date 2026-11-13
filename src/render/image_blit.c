#include "render/image_blit.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

/* gHalfMask_793afc of a 5-5-5 display (0xfbde) shifted right once: the
   shadow `(d >> 1) & 0x7def` halves every channel. */
#define HALF_MASK_SHIFTED 0x7def
#define KEY_TRANSPARENT16 0xf81f    /* 16-bit transparent key of BlitTImage */
#define KEY_SHADOW16 0x001f         /* 16-bit shadow key of BlitTImage */
#define CHANNEL_MAX 31
#define SHADOW_DARKEN_ROW 8         /* BlitTImageShadow's 8-bit row (0x41c7a0) */
#define LENS_SIZE 16                /* BuildLensTable_4124b0(16) from the data loader (0x452643) */

bool image_blit_clip(const ClipRect *clip, int x, int y, int width, int height, BlitSpan *span)
{
    if (x >= clip->right || y >= clip->bottom) return false;
    if (x + width < clip->left || y + height < clip->top) return false;
    int left = 0, top = 0, right = width, bottom = height;
    int to_x = x, to_y = y;
    if (x < clip->left) {
        left = clip->left - x;
        to_x = clip->left;
    }
    if (y < clip->top) {
        top = clip->top - y;
        to_y = clip->top;
    }
    /* faithful quirk: the clipped position with the uncut right / bottom */
    if (right + to_x > clip->right) right = clip->right - to_x;
    if (bottom + to_y > clip->bottom) bottom = clip->bottom - to_y;
    span->to_x = to_x;
    span->to_y = to_y;
    span->left = left;
    span->top = top;
    span->width = right - left;
    span->height = bottom - top;
    return span->width > 0 && span->height > 0;
}

/* The images live in the owned, writable copy of their resource file
   (resource_parse); the original's blitters and draws write into them. */
static uint16_t *writable_palette(const ResourceImage *image)
{
    return (uint16_t *)(uintptr_t)image->palette;
}

void image_blit_set_house_ramp(const ResourceImage *image, const uint16_t ramp[16])
{
    if (image == NULL || image->palette == NULL || image->depth != 8 || ramp == NULL) return;
    memcpy(writable_palette(image) + 240, ramp, 16 * sizeof *ramp);
}

static bool drawable(const ResourceImage *image)
{
    return image != NULL && image->pixels != NULL && image->width > 0 && image->height > 0;
}

/* The colour word of an 8-bit source index on the 16-bit frame: the
   image's palette; images without one (port fallback for .R8 pictures)
   take the shown palette. */
static uint16_t colour_of(const Framebuffer *buffer, const ResourceImage *image, uint8_t index)
{
    return image->palette != NULL ? image->palette[index] : buffer->lut[index];
}

static uint16_t source_word(const ResourceImage *image, int offset)
{
    uint16_t word;
    memcpy(&word, image->pixels + (size_t)offset * 2, sizeof word);
    return word;
}

static uint16_t half16(uint16_t value)
{
    return (uint16_t)((value >> 1) & HALF_MASK_SHIFTED);
}

static int red_of(uint16_t c) { return (c >> 10) & 0x1f; }
static int green_of(uint16_t c) { return (c >> 5) & 0x1f; }
static int blue_of(uint16_t c) { return c & 0x1f; }

static uint16_t pack(int red, int green, int blue)
{
    return (uint16_t)((((red << 5) | green) << 5) | blue);
}

static int at_least_zero(int value) { return value <= 0 ? 0 : value; }
static int at_most_31(int value) { return value >= CHANNEL_MAX ? CHANNEL_MAX : value; }

static uint8_t remapped(const uint8_t *remap, uint8_t index)
{
    return remap != NULL ? remap[index] : index;
}

/* The scratch entry 1 of the 8-bit remap tables (gRemap_79416c): the
   8 -> 8 shadow writes the halved frame pixel into entry 1 of the current
   table before it draws it (BlitTImage 0x418241, the masked blit
   0x41d36d), and the table keeps it. Up to REMAP_SCRATCH_TABLES tables
   are followed (the identity, NULL here, and the eight side colours). */
#define REMAP_SCRATCH_TABLES 16
static struct {
    const uint8_t *table;
    uint8_t entry1;
    bool used;
} remap_scratch[REMAP_SCRATCH_TABLES];

static void note_remap_entry1(const uint8_t *remap, uint8_t value)
{
    int free_slot = -1;
    for (int i = 0; i < REMAP_SCRATCH_TABLES; i++) {
        if (remap_scratch[i].used && remap_scratch[i].table == remap) {
            remap_scratch[i].entry1 = value;
            return;
        }
        if (!remap_scratch[i].used && free_slot < 0) free_slot = i;
    }
    if (free_slot < 0) return;
    remap_scratch[free_slot].table = remap;
    remap_scratch[free_slot].entry1 = value;
    remap_scratch[free_slot].used = true;
}

uint8_t image_blit_remap_entry1(const uint8_t *remap)
{
    for (int i = 0; i < REMAP_SCRATCH_TABLES; i++) {
        if (remap_scratch[i].used && remap_scratch[i].table == remap) return remap_scratch[i].entry1;
    }
    return remapped(remap, 1);
}

void image_blit_transparent_remap(Framebuffer *buffer, int x, int y, const ResourceImage *image, const uint8_t *remap)
{
    if (!drawable(image) || image->depth != 8) return;
    for (int row = 0; row < image->height; row++) {
        for (int column = 0; column < image->width; column++) {
            int sx = x + column, sy = y + row;
            if (sx < 0 || sx >= SCREEN_WIDTH || sy < 0 || sy >= SCREEN_HEIGHT) continue;
            uint8_t s = image->pixels[row * image->width + column];
            if (s == 0) continue;
            buffer->pixels[sy * SCREEN_WIDTH + sx] = s == 1 ? image_blit_remap_entry1(remap) : remapped(remap, s);
        }
    }
}

void image_blit_keyed(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *image,
                      const uint8_t *remap, const ShadeTables *shade)
{
    BlitSpan span;
    if (!drawable(image) || !image_blit_clip(clip, x, y, image->width, image->height, &span)) return;
    for (int row = 0; row < span.height; row++) {
        int source = (span.top + row) * image->width + span.left;
        int target = (span.to_y + row) * SCREEN_WIDTH + span.to_x;
        for (int column = 0; column < span.width; column++, source++, target++) {
            if (buffer->true_colour) {
                uint16_t *d = &buffer->rgb[target];
                if (image->depth == 16) {
                    uint16_t c = source_word(image, source);
                    if (c == KEY_SHADOW16) *d = (uint8_t)((uint8_t)(*d >> 1) & (uint8_t)HALF_MASK_SHIFTED);
                    else if (c != KEY_TRANSPARENT16) *d = c;
                } else {
                    uint8_t s = image->pixels[source];
                    if (s == 1) *d = half16(*d);
                    else if (s != 0) *d = colour_of(buffer, image, s);
                }
            } else if (image->depth == 8) {
                uint8_t *d = &buffer->pixels[target];
                uint8_t s = image->pixels[source];
                if (s == 1) {
                    *d = shade->half[*d];
                    note_remap_entry1(remap, *d);
                } else if (s != 0) {
                    *d = remapped(remap, s);
                }
            }
        }
    }
}

void image_blit_copy(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *image)
{
    BlitSpan span;
    if (!drawable(image) || !image_blit_clip(clip, x, y, image->width, image->height, &span)) return;
    for (int row = 0; row < span.height; row++) {
        int source = (span.top + row) * image->width + span.left;
        int target = (span.to_y + row) * SCREEN_WIDTH + span.to_x;
        if (buffer->true_colour && image->depth == 16) {
            memcpy(&buffer->rgb[target], image->pixels + (size_t)source * 2, (size_t)span.width * 2);
        } else if (!buffer->true_colour && image->depth == 8) {
            memcpy(&buffer->pixels[target], image->pixels + source, (size_t)span.width);
        } else if (buffer->true_colour && image->depth == 8) {
            /* 'Not implemented this blit' in the original; the port shows an
               8-bit tile set in a 16-bit frame through the shown palette */
            for (int column = 0; column < span.width; column++) {
                buffer->rgb[target + column] = buffer->lut[image->pixels[source + column]];
            }
        }
    }
}

/* (b + g + r) / 6 + 3 of a colour word, in every channel (0x41ac00 ..). */
static uint16_t grey_of(uint16_t c)
{
    int grey = (blue_of(c) + green_of(c) + red_of(c)) / 6 + 3;
    return pack(grey, grey, grey);
}

void image_blit_grey(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *image,
                     bool shadow_index1, const ShadeTables *shade)
{
    BlitSpan span;
    if (!drawable(image) || image->depth != 8) return;   /* a 16-bit source is 'Invalid blit' */
    if (!image_blit_clip(clip, x, y, image->width, image->height, &span)) return;
    for (int row = 0; row < span.height; row++) {
        int source = (span.top + row) * image->width + span.left;
        int target = (span.to_y + row) * SCREEN_WIDTH + span.to_x;
        for (int column = 0; column < span.width; column++, source++, target++) {
            uint8_t s = image->pixels[source];
            if (buffer->true_colour) {
                uint16_t *d = &buffer->rgb[target];
                if (!shadow_index1) {
                    *d = grey_of(colour_of(buffer, image, s));     /* faithful quirk: index 0 is drawn too */
                } else if (s == 1) {
                    *d = grey_of(half16(*d));    /* palette entry 1 is set to the halved frame pixel first */
                } else if (s != 0) {
                    *d = grey_of(colour_of(buffer, image, s));
                }
            } else {
                uint8_t *d = &buffer->pixels[target];
                if (shadow_index1 && s == 0) continue;    /* gGreyMap_510300[0] = d before the look-up */
                *d = shade->grey[s];
            }
        }
    }
}

/* The byte of `image` at a source position read with its own row stride,
   as the subtract, masked and cloak blits read their second image. The
   original reads past a smaller image; the port gives 0 there. */
static uint8_t second_image_byte(const ResourceImage *image, int row, int column)
{
    long offset = (long)row * image->width + column;
    if (image->pixels == NULL || offset < 0 || offset >= (long)image->width * image->height) return 0;
    return image->pixels[offset];
}

void image_blit_subtract(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *mask,
                         const ResourceImage *amount, const ShadeTables *shade)
{
    BlitSpan span;
    if (!drawable(mask) || mask->depth != 8 || amount == NULL) return;   /* the world passes 8-bit sprites */
    if (!image_blit_clip(clip, x, y, mask->width, mask->height, &span)) return;
    for (int row = 0; row < span.height; row++) {
        int source = (span.top + row) * mask->width + span.left;
        int target = (span.to_y + row) * SCREEN_WIDTH + span.to_x;
        for (int column = 0; column < span.width; column++, source++, target++) {
            uint8_t m = mask->pixels[source];
            uint8_t a = second_image_byte(amount, span.top + row, span.left + column);
            if (m == 0) continue;
            if (buffer->true_colour) {
                uint16_t c = buffer->rgb[target];
                buffer->rgb[target] = pack(at_least_zero(red_of(c) - a), at_least_zero(green_of(c) - a), at_least_zero(blue_of(c) - a));
            } else {
                int level = m == 1 ? 1 : a;
                buffer->pixels[target] = shade->block[SHADE_BLOCK_DARKEN + level * 256 + buffer->pixels[target]];
            }
        }
    }
}

/* The three "add an amount" blitters share their shape; `rule` picks the
   5-5-5 channel formula. */
typedef enum LevelRule { RULE_BRIGHTEN, RULE_LIGHTEN } LevelRule;

static void blit_levels(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *image,
                        const ShadeTables *shade, LevelRule rule)
{
    BlitSpan span;
    if (!drawable(image) || !image_blit_clip(clip, x, y, image->width, image->height, &span)) return;
    for (int row = 0; row < span.height; row++) {
        int source = (span.top + row) * image->width + span.left;
        int target = (span.to_y + row) * SCREEN_WIDTH + span.to_x;
        for (int column = 0; column < span.width; column++, source++, target++) {
            uint8_t a = image->pixels[source];
            if (buffer->true_colour && image->depth == 8) {
                uint16_t c = buffer->rgb[target];
                if (rule == RULE_BRIGHTEN) {
                    buffer->rgb[target] = pack(at_most_31(red_of(c) + a), at_most_31(green_of(c) + a), at_most_31(blue_of(c) + a));
                } else {
                    buffer->rgb[target] = pack(at_least_zero(red_of(c) - a), at_most_31(green_of(c) + a), at_least_zero(blue_of(c) - a));
                }
            } else if (!buffer->true_colour) {
                buffer->pixels[target] = shade->block[SHADE_BLOCK_LIGHTEN + a * 256 + buffer->pixels[target]];
            }
        }
    }
}

void image_blit_brighten(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *image,
                         const ShadeTables *shade)
{
    blit_levels(buffer, clip, x, y, image, shade, RULE_BRIGHTEN);
}

void image_blit_tint(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *image,
                     const ShadeTables *shade)
{
    blit_levels(buffer, clip, x, y, image, shade, RULE_BRIGHTEN);    /* the 5-5-5 branch 0x41bbe5 */
}

void image_blit_lighten(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *image,
                        const ShadeTables *shade)
{
    blit_levels(buffer, clip, x, y, image, shade, RULE_LIGHTEN);
}

void image_blit_blend(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *image,
                      const uint8_t *remap, const ShadeTables *shade)
{
    BlitSpan span;
    if (!drawable(image) || !image_blit_clip(clip, x, y, image->width, image->height, &span)) return;
    for (int row = 0; row < span.height; row++) {
        int source = (span.top + row) * image->width + span.left;
        int target = (span.to_y + row) * SCREEN_WIDTH + span.to_x;
        for (int column = 0; column < span.width; column++, source++, target++) {
            uint8_t s = image->pixels[source];
            if (buffer->true_colour && image->depth == 8) {
                if (s == 0) continue;
                uint16_t c = colour_of(buffer, image, s), d = buffer->rgb[target];
                buffer->rgb[target] = pack((red_of(d) + red_of(c)) / 2, (green_of(d) + green_of(c)) / 2, (blue_of(c) + blue_of(d)) / 2);
            } else if (!buffer->true_colour) {
                uint8_t d = buffer->pixels[target];
                uint8_t row_index = s == 0 ? d : remapped(remap, s);     /* remap[0] = d first */
                buffer->pixels[target] = shade->blend[row_index][d];
            }
        }
    }
}

void image_blit_shadow(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *image,
                       const ShadeTables *shade)
{
    BlitSpan span;
    if (!drawable(image) || !image_blit_clip(clip, x, y, image->width, image->height, &span)) return;
    for (int row = 0; row < span.height; row++) {
        int source = (span.top + row) * image->width + span.left;
        int target = (span.to_y + row) * SCREEN_WIDTH + span.to_x;
        for (int column = 0; column < span.width; column++, source++, target++) {
            if (image->pixels[source] == 0) continue;
            if (buffer->true_colour) buffer->rgb[target] = half16(buffer->rgb[target]);
            else buffer->pixels[target] = shade->darken[SHADOW_DARKEN_ROW][buffer->pixels[target]];
        }
    }
}

void image_blit_add(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *image,
                    const ShadeTables *shade)
{
    BlitSpan span;
    if (!drawable(image) || !image_blit_clip(clip, x, y, image->width, image->height, &span)) return;
    for (int row = 0; row < span.height; row++) {
        int source = (span.top + row) * image->width + span.left;
        int target = (span.to_y + row) * SCREEN_WIDTH + span.to_x;
        for (int column = 0; column < span.width; column++, source++, target++) {
            uint8_t s = image->pixels[source];
            if (buffer->true_colour && image->depth == 8) {
                uint16_t c = colour_of(buffer, image, s), d = buffer->rgb[target];
                buffer->rgb[target] = pack(at_most_31(red_of(d) + red_of(c)), at_most_31(green_of(d) + green_of(c)),
                                           at_most_31(blue_of(d) + blue_of(c)));
            } else if (!buffer->true_colour) {
                buffer->pixels[target] = shade->additive[s][buffer->pixels[target]];
            }
        }
    }
}

void image_blit_masked(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *image,
                       const ResourceImage *mask, const uint8_t *remap, const ShadeTables *shade)
{
    BlitSpan span;
    if (!drawable(image) || mask == NULL || !image_blit_clip(clip, x, y, image->width, image->height, &span)) return;
    for (int row = 0; row < span.height; row++) {
        int source = (span.top + row) * image->width + span.left;
        int target = (span.to_y + row) * SCREEN_WIDTH + span.to_x;
        for (int column = 0; column < span.width; column++, source++, target++) {
            uint8_t s = image->pixels[source];
            uint8_t m = second_image_byte(mask, span.top + row, span.left + column);
            if (buffer->true_colour && image->depth == 8) {
                uint8_t index = (uint8_t)(m & s);
                if (index == 1) buffer->rgb[target] = half16(buffer->rgb[target]);
                else if (index != 0) buffer->rgb[target] = colour_of(buffer, image, index);
            } else if (!buffer->true_colour) {
                if (m == 0 || s == 0) continue;
                uint8_t *d = &buffer->pixels[target];
                *d = s == 1 ? shade->half[*d] : remapped(remap, s);
                if (s == 1) note_remap_entry1(remap, *d);
            }
        }
    }
}

void image_blit_cloak(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *image,
                      const ResourceImage *mask, uint8_t threshold, const ShadeTables *shade)
{
    BlitSpan span;
    if (!drawable(image) || mask == NULL || !image_blit_clip(clip, x, y, image->width, image->height, &span)) return;
    for (int row = 0; row < span.height; row++) {
        int source = (span.top + row) * image->width + span.left;
        int target = (span.to_y + row) * SCREEN_WIDTH + span.to_x;
        for (int column = 0; column < span.width; column++, source++, target++) {
            uint8_t s = image->pixels[source];
            uint8_t m = second_image_byte(mask, span.top + row, span.left + column);
            int level = m > threshold ? m - threshold : 0;
            if (s == 0) continue;
            if (buffer->true_colour) {
                uint16_t c = buffer->rgb[target];
                buffer->rgb[target] = pack(at_least_zero(red_of(c) - level), at_least_zero(green_of(c) - level),
                                           at_least_zero(blue_of(c) - level));
            } else {
                if (s == 1) level = 1;
                buffer->pixels[target] = shade->block[SHADE_BLOCK_DARKEN + level * 256 + buffer->pixels[target]];
            }
        }
    }
}

/* gSatSub_788c50[channel * 32 + level] (filled at 0x44f37c: row - column,
   at least 0) with the sign-extended mask byte: the shipped levels 0..31
   give max(channel - level, 0); a level outside reads another row, and a
   read before or past the 32 x 32 table gives 0 here. */
static int saturating_sub(int channel, int level)
{
    int index = channel * 32 + level;
    if (index < 0 || index >= 32 * 32) return 0;
    return at_least_zero(index / 32 - index % 32);
}

void image_blit_shade(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *mask,
                      const ShadeTables *shade)
{
    BlitSpan span;
    if (!drawable(mask) || !image_blit_clip(clip, x, y, mask->width, mask->height, &span)) return;
    for (int row = 0; row < span.height; row++) {
        int source = (span.top + row) * mask->width + span.left;
        int target = (span.to_y + row) * SCREEN_WIDTH + span.to_x;
        for (int column = 0; column < span.width; column++, source++, target++) {
            uint8_t s = mask->pixels[source];
            if (buffer->true_colour && mask->depth == 8) {
                uint16_t c = buffer->rgb[target];
                buffer->rgb[target] = pack(saturating_sub(red_of(c), (int8_t)s), saturating_sub(green_of(c), (int8_t)s),
                                           saturating_sub(blue_of(c), (int8_t)s));
            } else if (!buffer->true_colour) {
                buffer->pixels[target] = shade->block[SHADE_BLOCK_DARKEN + s * 256 + buffer->pixels[target]];
            }
        }
    }
}

void image_blit_clear_area(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *image)
{
    BlitSpan span;
    if (image == NULL || !image_blit_clip(clip, x, y, image->width, image->height, &span)) return;
    for (int row = 0; row < span.height; row++) {
        int target = (span.to_y + row) * SCREEN_WIDTH + span.to_x;
        if (buffer->true_colour) memset(&buffer->rgb[target], 0, (size_t)span.width * 2);
        else memset(&buffer->pixels[target], 0, (size_t)span.width);
    }
}

/* gLensTable_4fbd78 as BuildLensTable_4124b0(16) fills it: {x, y} per
   pixel, row-major; inside the circle of radius 8 the centre plus two
   thirds of the distance (half - trunc(d * -2/3), the double 0x4bb3a8). */
typedef struct LensEntry {
    int x, y;
} LensEntry;

static const LensEntry *lens_table(void)
{
    static LensEntry table[LENS_SIZE * LENS_SIZE];
    static bool built = false;
    if (built) return table;
    const int half = LENS_SIZE >> 1;
    const double factor = -0.6666666666666666;
    for (int i = 0; i < LENS_SIZE; i++) {
        int dy = i - half;
        for (int j = 0; j < LENS_SIZE; j++) {
            int dx = j - half;
            LensEntry *entry = &table[i * LENS_SIZE + j];
            if (sqrt((double)(dx * dx + dy * dy)) > (double)half) {
                entry->x = j;
                entry->y = i;
            } else {
                entry->x = half - (int)((double)dx * factor);
                entry->y = half - (int)((double)dy * factor);
            }
        }
    }
    built = true;
    return table;
}

void image_blit_fill_lens(int x, int y, const ResourceImage *lens, const Framebuffer *buffer)
{
    if (lens == NULL || lens->pixels == NULL) return;
    if (lens->width > LENS_SIZE || lens->height > LENS_SIZE) return;   /* fatal 'Invalid lensImage' */
    int size = lens->width;
    if (lens->height < size) return;    /* the square fill would run past a flatter image; the shipped lens is 16 x 16 */
    if (x < 0 || y < 0 || x + size > SCREEN_WIDTH || y + size > SCREEN_HEIGHT) return;
    bool words = lens->depth == 16 && buffer->true_colour;
    bool bytes = lens->depth == 8 && !buffer->true_colour;
    if (!words && !bytes) return;                                     /* fatal 'invalid operation' */
    const LensEntry *entry = lens_table();
    uint8_t *out = (uint8_t *)(uintptr_t)lens->pixels;
    for (int row = 0; row < size; row++) {
        for (int column = 0; column < size; column++, entry++) {
            int offset = (y + entry->y) * SCREEN_WIDTH + x + entry->x;
            if (words) {
                memcpy(out, &buffer->rgb[offset], 2);
                out += 2;
            } else {
                *out++ = buffer->pixels[offset];
            }
        }
    }
}
