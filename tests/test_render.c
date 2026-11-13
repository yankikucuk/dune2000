/* Software renderer pieces that need no game data (engine-spec-v2
   10-render: blit-copy.md, blit-variants-*.md, image-convert.md,
   palettes.md, world-frame.md). */
#include "core/particles.h"
#include "render/framebuffer.h"
#include "render/image_blit.h"
#include "render/shade.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

static const ClipRect SCREEN = {0, 0, SCREEN_WIDTH, SCREEN_HEIGHT};

static uint16_t rgb555(int red, int green, int blue)
{
    return (uint16_t)((red << 10) | (green << 5) | blue);
}

static ResourceImage image8(uint8_t *pixels, int width, int height, uint16_t *palette)
{
    ResourceImage image = {0};
    image.width = width;
    image.height = height;
    image.depth = 8;
    image.pixels = pixels;
    image.palette = palette;
    return image;
}

/* The tables of an identity-like block: darken row k maps i to i + k,
   brighten row k to i + 100 + k, so the tests can see which row was read. */
static ShadeTables *marked_tables(void)
{
    ShadeTables *shade = calloc(1, sizeof *shade);
    for (int level = 0; level < SHADE_LEVELS; level++) {
        for (int i = 0; i < 256; i++) {
            shade->darken[level][i] = (uint8_t)(i + level);
            shade->lighten[level][i] = (uint8_t)(i + 100 + level);
        }
    }
    for (int i = 0; i < 256; i++) {
        shade->half[i] = (uint8_t)(i / 2);
        shade->grey[i] = (uint8_t)(200 + (i & 15));
        for (int j = 0; j < 256; j++) {
            shade->blend[j][i] = (uint8_t)(j ^ i);
            shade->additive[j][i] = (uint8_t)(j + i);
        }
    }
    return shade;
}

/* The sonic wave's lens magnifies 1.5 times inside its circle (0x4124b0):
   three pixels right of the centre shows what lies two pixels right of
   it, a corner outside the circle keeps its own pixel; the lens is the
   image itself and keeps its contents when it lies off the frame. */
static void test_lens(void)
{
    Framebuffer *buffer = calloc(1, sizeof *buffer);
    for (int y = 0; y < SCREEN_HEIGHT; y++) {
        for (int x = 0; x < SCREEN_WIDTH; x++) buffer->pixels[y * SCREEN_WIDTH + x] = (uint8_t)(2 + (x & 0x7f));
    }
    uint8_t pixels[16 * 16] = {0};
    ResourceImage lens = image8(pixels, 16, 16, NULL);
    image_blit_fill_lens(100, 100, &lens, buffer);
    EXPECT(pixels[8 * 16 + 8] == 2 + 108);              /* the centre */
    EXPECT(pixels[8 * 16 + 11] == 2 + 110);             /* +3 reads +2 */
    EXPECT(pixels[8 * 16 + 5] == 2 + 106);              /* -3 reads -2 */
    EXPECT(pixels[0] == 2 + 100);                       /* corner: itself */
    image_blit_fill_lens(630, 100, &lens, buffer);      /* off the right edge: unchanged */
    EXPECT(pixels[8 * 16 + 8] == 2 + 108);
    free(buffer);
}

/* The clip prologue of every clipped blitter (0x4188c9): an image cut on
   both sides loses the left cut a second time. */
static void test_clip_quirk(void)
{
    const ClipRect clip = {10, 0, 20, 10};
    BlitSpan span;
    EXPECT(image_blit_clip(&clip, 5, 0, 8, 4, &span));            /* left cut only */
    EXPECT(span.to_x == 10 && span.left == 5 && span.width == 3);
    EXPECT(image_blit_clip(&clip, 15, 0, 8, 4, &span));           /* right cut only */
    EXPECT(span.to_x == 15 && span.width == 5);
    EXPECT(image_blit_clip(&clip, 6, 0, 30, 4, &span));           /* both: 10 - 4, not 10 */
    EXPECT(span.to_x == 10 && span.left == 4 && span.width == 6);
    EXPECT(!image_blit_clip(&clip, 20, 0, 4, 4, &span));          /* starts at the right edge */
}

/* BlitTImageGrey (0x41a810): half the channel mean plus 3; with the flag
   index 0 keeps the frame and index 1 is the grey of the halved frame; in
   8-bit index 0 keeps the frame (the map's entry 0 is overwritten first). */
static void test_grey(void)
{
    Framebuffer *buffer = calloc(1, sizeof *buffer);
    ShadeTables *shade = marked_tables();
    uint16_t palette[256] = {0};
    palette[5] = rgb555(30, 12, 6);
    uint8_t pixels[3] = {0, 1, 5};
    ResourceImage image = image8(pixels, 3, 1, palette);
    buffer->true_colour = true;
    for (int x = 0; x < 3; x++) buffer->rgb[x] = rgb555(20, 20, 20);
    image_blit_grey(buffer, &SCREEN, 0, 0, &image, true, shade);
    EXPECT(buffer->rgb[0] == rgb555(20, 20, 20));
    EXPECT(buffer->rgb[1] == rgb555(10 * 3 / 6 + 3, 10 * 3 / 6 + 3, 10 * 3 / 6 + 3));
    EXPECT(buffer->rgb[2] == rgb555(48 / 6 + 3, 48 / 6 + 3, 48 / 6 + 3));
    image_blit_grey(buffer, &SCREEN, 0, 0, &image, false, shade);
    EXPECT(buffer->rgb[0] == rgb555(3, 3, 3));          /* the flag-0 loops write index 0 too */
    buffer->true_colour = false;
    buffer->pixels[0] = 77;
    image_blit_grey(buffer, &SCREEN, 0, 0, &image, true, shade);
    EXPECT(buffer->pixels[0] == 77 && buffer->pixels[1] == 201 && buffer->pixels[2] == 205);
    free(shade);
    free(buffer);
}

/* The 8-bit effect paths read the palette block: the shadow is darken row
   8 (0x41c7a0), not HALF; a level above 31 reads on into the brighten
   tables (0x41b3dc); the masked blit draws remap[s] where the mask byte is
   not 0 (0x41d36d); the blend uses remap[0] = d. */
static void test_eight_bit_tables(void)
{
    Framebuffer *buffer = calloc(1, sizeof *buffer);
    ShadeTables *shade = marked_tables();
    uint8_t pixels[2] = {9, 9};
    ResourceImage image = image8(pixels, 2, 1, NULL);
    buffer->pixels[0] = 40;
    image_blit_shadow(buffer, &SCREEN, 0, 0, &image, shade);
    EXPECT(buffer->pixels[0] == 48);

    uint8_t amount_pixels[2] = {33, 2};
    ResourceImage amount = image8(amount_pixels, 2, 1, NULL);
    uint8_t mask_pixels[2] = {7, 1};
    ResourceImage mask = image8(mask_pixels, 2, 1, NULL);
    buffer->pixels[0] = 10;
    buffer->pixels[1] = 10;
    image_blit_subtract(buffer, &SCREEN, 0, 0, &mask, &amount, shade);
    EXPECT(buffer->pixels[0] == 10 + 100 + 1);          /* level 33: brighten row 1 */
    EXPECT(buffer->pixels[1] == 10 + 1);                /* mask byte 1: level 1 */

    uint8_t remap[256];
    for (int i = 0; i < 256; i++) remap[i] = (uint8_t)(255 - i);
    uint8_t sprite_pixels[3] = {6, 6, 0};
    ResourceImage sprite = image8(sprite_pixels, 3, 1, NULL);
    uint8_t gate_pixels[3] = {2, 0, 2};
    ResourceImage gate = image8(gate_pixels, 3, 1, NULL);
    memset(buffer->pixels, 50, 3);
    image_blit_masked(buffer, &SCREEN, 0, 0, &sprite, &gate, remap, shade);
    EXPECT(buffer->pixels[0] == 249 && buffer->pixels[1] == 50 && buffer->pixels[2] == 50);

    buffer->pixels[2] = 12;
    image_blit_blend(buffer, &SCREEN, 0, 0, &sprite, remap, shade);
    EXPECT(buffer->pixels[2] == (12 ^ 12));             /* index 0: BLEND[d][d] */
    free(shade);
    free(buffer);
}

/* The 16-bit effect paths of a 5-5-5 frame: the cloak shimmer has no
   level-1 rule (0x41d797), the subtract takes the whole amount byte, the
   16 -> 16 shadow key keeps only the low byte (0x417fc8). */
static void test_sixteen_bit(void)
{
    Framebuffer *buffer = calloc(1, sizeof *buffer);
    ShadeTables *shade = marked_tables();
    buffer->true_colour = true;
    uint8_t pixels[2] = {1, 2};
    ResourceImage image = image8(pixels, 2, 1, NULL);
    uint8_t mask_pixels[2] = {9, 9};
    ResourceImage mask = image8(mask_pixels, 2, 1, NULL);
    buffer->rgb[0] = rgb555(20, 20, 20);
    buffer->rgb[1] = rgb555(20, 20, 20);
    image_blit_cloak(buffer, &SCREEN, 0, 0, &image, &mask, 4, shade);
    EXPECT(buffer->rgb[0] == rgb555(15, 15, 15) && buffer->rgb[1] == rgb555(15, 15, 15));

    uint8_t words[4] = {0x1f, 0x00, 0x1f, 0xf8};      /* 0x001f, 0xf81f */
    ResourceImage keyed = {0};
    keyed.width = 2;
    keyed.height = 1;
    keyed.depth = 16;
    keyed.pixels = words;
    buffer->rgb[0] = 0x7fff;
    buffer->rgb[1] = 0x1234;
    image_blit_keyed(buffer, &SCREEN, 0, 0, &keyed, NULL, shade);
    EXPECT(buffer->rgb[0] == 0x00ef && buffer->rgb[1] == 0x1234);

    /* BlitTImageShade: gSatSub[c][s] = max(c - s, 0); a negative byte reads
       the row before at column 32 + s */
    uint8_t levels[2] = {3, 0xff};
    ResourceImage shade_mask = image8(levels, 2, 1, NULL);
    buffer->rgb[0] = rgb555(20, 2, 31);
    buffer->rgb[1] = rgb555(20, 2, 31);
    image_blit_shade(buffer, &SCREEN, 0, 0, &shade_mask, shade);
    EXPECT(buffer->rgb[0] == rgb555(17, 0, 28) && buffer->rgb[1] == rgb555(0, 0, 0));
    free(shade);
    free(buffer);
}

/* The house colour ramp goes into the image's shared palette and stays
   there for the next image that shares it (0x410cdb). */
static void test_house_ramp(void)
{
    uint16_t palette[256] = {0};
    uint8_t pixels[1] = {240};
    ResourceImage first = image8(pixels, 1, 1, palette);
    ResourceImage second = image8(pixels, 1, 1, palette);
    uint16_t ramp[16];
    for (int i = 0; i < 16; i++) ramp[i] = (uint16_t)(0x100 + i);
    image_blit_set_house_ramp(&first, ramp);
    Framebuffer *buffer = calloc(1, sizeof *buffer);
    ShadeTables *shade = marked_tables();
    buffer->true_colour = true;
    image_blit_keyed(buffer, &SCREEN, 0, 0, &second, NULL, shade);
    EXPECT(buffer->rgb[0] == 0x100);
    free(shade);
    free(buffer);
}

/* The grey map of SetPalette (0x4a074f): (R8 + G8 + B8) / 6 >> 2, plus 3,
   matched over the entries 2..255. */
static void test_grey_map(void)
{
    Palette palette = {{0}, {0}, {0}};
    for (int i = 0; i < 64; i++) {
        palette.red[i + 2] = palette.green[i + 2] = palette.blue[i + 2] = (uint8_t)(i << 2);
    }
    palette.red[200] = 252;
    palette.green[200] = 252;
    palette.blue[200] = 252;
    ShadeTables *shade = calloc(1, sizeof *shade);
    shade_tables_build(shade, &palette);
    /* white: 756 / 6 = 126, >> 2 = 31, + 3 = 34: the grey 34 is entry 36 */
    EXPECT(shade->grey[200] == 36);
    EXPECT(shade->grey[0] == 5);                         /* black: 3, entry 5 */
    EXPECT(shade->house[3][0xf5] == 0x80 + 3 * 16 + 5 && shade->house[3][0x10] == 0x10);
    EXPECT(shade->darken[0][77] == 77 && shade->lighten[0][77] == 77);
    free(shade);
}

/* EmitSandDust (0x4459b0): each accepted try adds a moving speck that
   lives 10..39 ticks and a still one that lives 50..79. */
static void test_sand_dust(void)
{
    ParticleList *list = calloc(1, sizeof *list);
    Map *map = calloc(1, sizeof *map);
    map->width = 8;
    map->height = 8;
    Rng rng;
    rng_seed(&rng, 12345);
    particles_spawn_sand(list, &rng, map, 100, 100);
    EXPECT(list->count > 0 && list->count % 2 == 0);
    for (int i = 0; i < list->count; i += 2) {
        const Particle *moving = &list->items[i], *still = &list->items[i + 1];
        EXPECT(moving->life >= 10 && moving->life <= 39);
        EXPECT(still->life >= 50 && still->life <= 79);
        EXPECT(still->velocity_x == 0.0f && still->velocity_y == 0.0f);
        EXPECT(still->x == moving->x && still->y == moving->y);
    }
    free(map);
    free(list);
}

int main(void)
{
    test_sand_dust();
    test_lens();
    test_clip_quirk();
    test_grey();
    test_eight_bit_tables();
    test_sixteen_bit();
    test_house_ramp();
    test_grey_map();
    return 0;
}
