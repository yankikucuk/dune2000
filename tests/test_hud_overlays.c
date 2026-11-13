/* The interface overlays of area 9 (engine-spec-v2
   09-interface-ingame/pointer-and-overlays.md): the pointer's animation
   and keys, and the tool tip box's exact colours. */
#include "interface/hud.h"
#include "interface/tooltip.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

/* ColourToPixel16 on the 5:5:5 frame. */
static uint16_t rgb15_of(int red, int green, int blue)
{
    return (uint16_t)(((red >> 3) << 10) | ((green >> 3) << 5) | (blue >> 3));
}

/* DrawPointer (0x40b2b0): the image of the current frame is drawn, then
   the draw is counted (shown or not) and every third draw steps the frame
   modulo 8; index 0 keeps the frame, index 1 is the shadow (HALF in 8-bit,
   the halved pixel in 16-bit), at the pointer minus 24 minus the offset. */
static void test_pointer(void)
{
    GameData *data = calloc(1, sizeof *data);
    static ResourceImage images[8 * 2];
    static const uint8_t pixels[4] = {0, 1, 7, 7};    /* 2 x 2: key, shadow, two plain pixels */
    static uint16_t palette[256];
    palette[7] = 0x1234;
    for (int i = 0; i < 16; i++) images[i] = (ResourceImage){2, 2, -24, -24, 8, pixels, palette, 0, 0};
    data->cursors = (Resource){NULL, 0, images, 16};
    data->cursors16 = data->cursors;
    static ShadeTables shade;
    for (int i = 0; i < 256; i++) shade.half[i] = (uint8_t)(i / 2);
    HudAssets assets;
    memset(&assets, 0, sizeof assets);
    assets.shade = &shade;
    Framebuffer *buffer = calloc(1, sizeof *buffer);
    PointerAnimation animation = {0, 0};

    memset(buffer->pixels, 40, sizeof buffer->pixels);
    hud_draw_pointer(buffer, &animation, 1, 100, 50, data, &assets, true);
    EXPECT(buffer->pixels[50 * SCREEN_WIDTH + 100] == 40);        /* index 0 */
    EXPECT(buffer->pixels[50 * SCREEN_WIDTH + 101] == 20);        /* index 1: HALF of the frame */
    EXPECT(buffer->pixels[51 * SCREEN_WIDTH + 100] == 7);         /* the identity remap */
    EXPECT(animation.draws == 1 && animation.frame == 0);
    hud_draw_pointer(NULL, &animation, 1, 0, 0, data, &assets, false);    /* not shown, still counted */
    EXPECT(animation.draws == 2 && animation.frame == 0);
    hud_draw_pointer(NULL, &animation, 1, 0, 0, data, &assets, false);
    EXPECT(animation.draws == 3 && animation.frame == 1);
    for (int i = 0; i < 21; i++) hud_draw_pointer(NULL, &animation, 1, 0, 0, data, &assets, false);
    EXPECT(animation.draws == 24 && animation.frame == 0);       /* 8 steps wrap */

    buffer->true_colour = true;
    for (int i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT; i++) buffer->rgb[i] = 0x7fff;
    hud_draw_pointer(buffer, &animation, 0, 300, 200, data, &assets, true);
    EXPECT(buffer->rgb[200 * SCREEN_WIDTH + 300] == 0x7fff);
    EXPECT(buffer->rgb[200 * SCREEN_WIDTH + 301] == ((0x7fff >> 1) & 0x3def));
    EXPECT(buffer->rgb[201 * SCREEN_WIDTH + 301] == 0x1234);
    free(buffer);
    free(data);
}

/* DrawTipBox (0x40b3d0): shapes and text take 0x00RRGGBB colours, so the
   16-bit frame gets ColourToPixel16 of (230, 230, 30) and black, the
   8-bit frame the nearest of entries 2..255. */
static void test_tip_box_colours(void)
{
    static Font font;
    static const uint8_t dot = 1;
    font.glyphs[0] = (Glyph){1, 1, &dot};
    font.spacing = 1;
    static Palette palette;
    palette.red[0] = palette.green[0] = palette.blue[0] = 0;          /* black at 0 and 1: skipped, 2 is the first match */
    palette.red[1] = 228, palette.green[1] = 228, palette.blue[1] = 28;
    palette.red[9] = 228, palette.green[9] = 228, palette.blue[9] = 28;
    HudAssets assets;
    memset(&assets, 0, sizeof assets);
    assets.font = &font;
    assets.palette = &palette;
    for (int i = 0; i < 256; i++) assets.font_map[i] = 'A';
    Tooltip tooltip;
    tooltip_init(&tooltip);
    tooltip.visible = true;
    strcpy(tooltip.text, "AB");
    tooltip.name_box = (TooltipBox){10, 10, 20, 16};
    Framebuffer *buffer = calloc(1, sizeof *buffer);
    buffer->true_colour = true;
    tooltip_draw(buffer, &tooltip, &assets);
    EXPECT(buffer->rgb[10 * SCREEN_WIDTH + 10] == rgb15_of(230, 230, 30));    /* frame */
    EXPECT(buffer->rgb[12 * SCREEN_WIDTH + 12] == 0);                         /* fill */
    EXPECT(buffer->rgb[10 * SCREEN_WIDTH + 13] == rgb15_of(230, 230, 30));    /* text at (left + 3, top) */
    buffer->true_colour = false;
    tooltip_draw(buffer, &tooltip, &assets);
    EXPECT(buffer->pixels[10 * SCREEN_WIDTH + 10] == 9 && buffer->pixels[12 * SCREEN_WIDTH + 12] == 2);
    free(buffer);
}

int main(void)
{
    test_pointer();
    test_tip_box_colours();
    return 0;
}
