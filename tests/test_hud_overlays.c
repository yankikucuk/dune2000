/* The interface overlays of area 9 (engine-spec-v2
   09-interface-ingame/pointer-and-overlays.md): the pointer's animation
   and keys, the tool tip box's exact colours, and the sidebar buttons of
   sidebar-panels.md (DrawSidebarButtons 0x40f4b0). */
#include "interface/hud.h"
#include "interface/tooltip.h"
#include "render/image_blit.h"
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

/* DrawSidebarButtons (0x40f4b0): a button is drawn only when its state
   changed, transparently over what the frame kept (not over the
   background); in 8-bit index 1 is the scratch entry 1 of the current
   remap table and the other indexes go through it: the side 7 colour's
   table on the starport and upgrade pages, the identity on the build page
   (BlitUIIcons sets it). */
static void test_sidebar_buttons(void)
{
    GameData *data = calloc(1, sizeof *data);
    World *world = calloc(1, sizeof *world);
    world_init(world, data, 1);
    world->map.width = world->map.height = 16;
    world_start(world, NULL, 0, GAME_SKIRMISH, 1);
    Interface *interface = calloc(1, sizeof *interface);
    interface_init(interface, world, 0);
    static UiResource ui;
    static const uint8_t up[4] = {5, 5, 5, 5}, hidden[4] = {0, 1, 250, 9};
    UiButtonImages *repair = &ui.buttons[UI_BUTTON_REPAIR];
    repair->x = 500;
    repair->y = 150;
    repair->up = repair->down = (ResourceImage){2, 2, 0, 0, 8, up, NULL, 0, 0};
    repair->hidden = (ResourceImage){2, 2, 0, 0, 8, hidden, NULL, 0, 0};
    static ShadeTables shade;
    for (int i = 0; i < 256; i++) shade.half[i] = (uint8_t)(i / 2);
    for (int c = 0; c < 8; c++) {
        for (int i = 0; i < 256; i++) shade.house[c][i] = (uint8_t)i;
    }
    int colour = world->sides[7].colour & 7;
    shade.house[colour][250] = 77;
    static uint8_t background[SCREEN_WIDTH * SCREEN_HEIGHT];
    static Font font;
    static Palette palette;
    HudAssets assets;
    memset(&assets, 0, sizeof assets);
    assets.ui = &ui;
    assets.background = background;
    assets.font = &font;
    assets.font_colour = &font;
    assets.palette = &palette;
    assets.shade = &shade;
    /* the credits digits (DrawNumber 0x40ccc0, transparent and shadow)
       go through the same side 7 table */
    static uint8_t digit_pixels[10 * 14];
    memset(digit_pixels, 250, sizeof digit_pixels);
    static ResourceImage digit_image;
    digit_image = (ResourceImage){10, 14, 0, 0, 8, digit_pixels, NULL, 0, 0};
    data->sprites = (Resource){NULL, 0, &digit_image, 1};
    for (int k = 0; k < 11; k++) data->sprite_index.small_digit[k] = 0;
    HudKept *kept = calloc(1, sizeof *kept);
    hud_forget_kept(kept);
    Framebuffer *buffer = calloc(1, sizeof *buffer);
#define BUTTON_PIXEL(dx, dy) buffer->pixels[(150 + (dy)) * SCREEN_WIDTH + 500 + (dx)]
    interface->sidebar_page = PAGE_UPGRADE;
    interface->button_state[UI_BUTTON_REPAIR] = 1;
    hud_draw_sidebar(buffer, interface, world, data, &assets, kept, false);
    EXPECT(BUTTON_PIXEL(0, 0) == 5);
    EXPECT(buffer->pixels[(CREDITS_Y + 3) * SCREEN_WIDTH + CREDITS_X + 73] == 77);
    /* a shadow pixel through the side 7 table leaves half of 40 in its entry 1 */
    static const uint8_t shadow = 1;
    ResourceImage dot = {1, 1, 0, 0, 8, &shadow, NULL, 0, 0};
    buffer->pixels[10 * SCREEN_WIDTH + 10] = 40;
    const ClipRect screen = {0, 0, SCREEN_WIDTH, SCREEN_HEIGHT};
    image_blit_keyed(buffer, &screen, 10, 10, &dot, shade.house[colour], &shade);
    EXPECT(image_blit_remap_entry1(shade.house[colour]) == 20);
    interface->button_state[UI_BUTTON_REPAIR] = 0;
    hud_draw_sidebar(buffer, interface, world, data, &assets, kept, false);
    EXPECT(BUTTON_PIXEL(0, 0) == 5 && BUTTON_PIXEL(1, 0) == 20 && BUTTON_PIXEL(0, 1) == 77 && BUTTON_PIXEL(1, 1) == 9);
    hud_draw_sidebar(buffer, interface, world, data, &assets, kept, false);    /* no change: not drawn, kept */
    EXPECT(BUTTON_PIXEL(0, 0) == 5 && BUTTON_PIXEL(1, 0) == 20 && BUTTON_PIXEL(0, 1) == 77);
    /* on the build page the identity table */
    interface->sidebar_page = PAGE_BUILD;
    interface->button_state[UI_BUTTON_REPAIR] = 1;
    hud_draw_sidebar(buffer, interface, world, data, &assets, kept, false);
    interface->button_state[UI_BUTTON_REPAIR] = 0;
    hud_draw_sidebar(buffer, interface, world, data, &assets, kept, false);
    EXPECT(BUTTON_PIXEL(0, 1) == 250);
    /* under open menus GameLoop skips DrawSidebarButtons (0x430e0f): a
       changed state is neither drawn nor taken as drawn */
    interface->button_state[UI_BUTTON_REPAIR] = 1;
    hud_draw_sidebar(buffer, interface, world, data, &assets, kept, true);
    EXPECT(BUTTON_PIXEL(0, 1) == 250 && kept->buttons.drawn_state[UI_BUTTON_REPAIR] == 0);
    /* a save loaded from the in-game menu (0x45da51): no set-up marks the
       buttons (0x430814), so the loaded state 0 equals the drawn state and
       the button keeps the picture drawn with the identity table, also on
       the upgrade page, where a fresh draw would take the side 7 table */
    HudKept *loaded = calloc(1, sizeof *loaded);
    hud_forget_kept(loaded);
    hud_keep_after_menu_load(loaded, kept);
    EXPECT(loaded->clocks.page_drawn == 0 && loaded->buttons.kept && loaded->buttons.drawn_state[UI_BUTTON_REPAIR] == 0);
    interface->sidebar_page = PAGE_UPGRADE;
    interface->button_state[UI_BUTTON_REPAIR] = 0;
    hud_draw_sidebar(buffer, interface, world, data, &assets, loaded, false);
    EXPECT(BUTTON_PIXEL(0, 1) == 250);
    /* a new game or a load through GameLoop's set-up draws every button */
    hud_forget_kept(loaded);
    hud_draw_sidebar(buffer, interface, world, data, &assets, loaded, false);
    EXPECT(BUTTON_PIXEL(0, 1) == 77);
    free(loaded);
#undef BUTTON_PIXEL
    free(buffer);
    free(kept);
    free(interface);
    free(world);
    free(data);
}

int main(void)
{
    test_pointer();
    test_tip_box_colours();
    test_sidebar_buttons();
    return 0;
}
