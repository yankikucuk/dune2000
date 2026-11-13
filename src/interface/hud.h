/* The in-game screen (spec 4.8, 11.5): sidebar, icons, power bar, credits,
   radar, message lines and the mouse cursor; the map view itself is
   interface/game_view.c. */
#ifndef DUNE2000_INTERFACE_HUD_H
#define DUNE2000_INTERFACE_HUD_H

#include "data/font.h"
#include "data/game_data.h"
#include "data/ui_resource.h"
#include "interface/interface.h"
#include "render/framebuffer.h"
#include "render/shade.h"

#include <stdint.h>

typedef struct HudAssets {
    const UiResource *ui;
    const uint8_t *background;       /* UIBB.R8: a 640 x 400 frame */
    const uint16_t *background16;    /* UIBB.R16: the same in 5:5:5 (16-bit mode), or NULL */
    const Font *font;                /* FONT.FNT, monochrome */
    const Font *font_colour;         /* FONTCOL.FNT with its palette */
    uint8_t font_map[256];           /* FONT.BIN */
    uint8_t font_colour_remap[16];   /* the 'FontCol' ramp (LoadFontPalette 0x4162e0): FONTCOL.FPL entries 0..15 as palette indexes */
    uint16_t font_colour_ramp16[16]; /* the same ramp as 5:5:5 words (ColourToPixel16 0x4174f0) for the 16-bit frame */
    const ShadeTables *shade;
    const Palette *palette;          /* the palette the frame is shown with */
    const char *player_name;         /* gNetPlayerName, shown on the score panel */
    uint8_t grey_remap[256];         /* 0x510300, the table of BlitClipTImageColoured (0x41a810): palette index -> its grey */
} HudAssets;

/* Fill grey_remap as the 8-bit palette set-up does (0x4a074f): per entry
   g = (R + G + B) / 6 of the 8-bit channels, then the nearest of entries
   2..255 to the 6-bit grey (g >> 2) + 3. */
void hud_build_grey_remap(HudAssets *assets, const Palette *palette);

/* A colour of the shapes and of DrawString's `colour == -1` form
   (0x415d45, 0x415570 ..): an `0x00RRGGBB` colour as the 8-bit frame gets
   it (NearestColour 0x419d90 of the 6-bit levels over entries 2..255 of
   the shown palette) and as the 16-bit frame gets it (ColourToPixel16
   0x4174f0). DrawString's other form passes the two values directly. */
typedef struct HudPen {
    uint8_t index;
    uint16_t pixel;
} HudPen;

HudPen hud_pen(const HudAssets *assets, int red, int green, int blue);

/* DrawString (0x415d20) with the monochrome font in a pen: every glyph
   pixel that is not 0 takes the pen of the frame's depth; a glyph that
   would end at or past the right edge, or past the bottom, is skipped
   whole (BlitFontChar 0x419f90). */
void hud_draw_text_pen(Framebuffer *buffer, const HudAssets *assets, int x, int y, const char *text, HudPen pen);

/* Draw a string with the colour font through the 'FontCol' ramp
   (DrawStringRamp 0x415eb0, BlitFontCharRamp 0x41a0a0): glyph pixel 0
   keeps the frame, pixel v takes ramp entry v. */
void hud_draw_text_colour(Framebuffer *buffer, const HudAssets *assets, int x, int y, const char *text);


/* The radar area as the last frame left it. The original never redraws
   that part of its back buffer as a whole: the score panel of the map
   toggle draws only on some ticks and the radar-off emblem fades in over
   what is there, so the area carries over from frame to frame. */
typedef struct HudRadarPicture {
    bool kept;                                   /* the planes below hold the last frame's area */
    bool true_colour;                            /* the depth they were kept in */
    int frame;                                   /* the interface frame drawn into them; a frame redrawn
                                                    without an interface pass (the in-game menu) only shows them */
    uint8_t pixels[RADAR_SIZE * RADAR_SIZE];     /* 8-bit mode */
    uint16_t rgb[RADAR_SIZE * RADAR_SIZE];       /* 16-bit mode */
} HudRadarPicture;

/* Start a new game's radar area from black (the back buffer at game start). */
void hud_forget_radar_picture(HudRadarPicture *picture);

/* The radar area of one frame (0x430e8d): the score panel of the map
   toggle, the radar map or the radar-off emblem, drawn over `picture` and
   kept in it again (hud_draw_sidebar calls it; public for the tests). */
void hud_draw_radar(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                    const HudAssets *assets, HudRadarPicture *picture);

/* A build clock (g_781cd4 for the building record and the upgrade page,
   g_6de398[k] for unit queue entry k): an image the size of an icon that
   holds the greyed icon with the produced sector copied back in colour.
   The original keeps it between frames at the game's depth; the port
   keeps both depths. */
typedef struct HudClock {
    int width, height;
    uint8_t pixels[ICON_WIDTH * ICON_HEIGHT];    /* 8-bit mode */
    uint16_t rgb[ICON_WIDTH * ICON_HEIGHT];      /* 16-bit mode */
} HudClock;

typedef struct HudClocks {
    bool ready;                          /* the images have their size and first picture */
    HudClock building;
    HudClock units[UNIT_QUEUE_SLOTS];
    int page_drawn;                      /* 0x50efa4: the page drawn in the last frame that drew the game, 0 none */
    int redraw_frames;                   /* 0x510414 / 0x510418: frames still drawn in full after the menus closed */
    bool menus_were_open;
} HudClocks;

/* The sidebar buttons as the back buffer holds them (DrawSidebarButtons
   0x40f4b0 draws a button only when its state changed): the state last
   drawn (+0x15, 3 at game start, 0x430814) and the pixels of the button
   rectangles in the depth they were drawn in. */
typedef struct HudButtonPicture {
    bool kept;
    bool true_colour;
    uint8_t drawn_state[UI_BUTTON_COUNT];
    uint8_t pixels[SCREEN_WIDTH * SCREEN_HEIGHT];
    uint16_t rgb[SCREEN_WIDTH * SCREEN_HEIGHT];
} HudButtonPicture;

/* What the original's back buffer and interface images keep from frame to
   frame: the radar area, the build clocks and the sidebar buttons. */
typedef struct HudKept {
    HudRadarPicture radar;
    HudClocks clocks;
    HudButtonPicture buttons;
} HudKept;

/* A new game or a loaded one: the radar area black, the clocks to be
   rebuilt (0x50efa4 = 0), every button to be drawn again. */
void hud_forget_kept(HudKept *kept);

/* A save loaded from the in-game menu (UILoadGame 0x45d8b0 calls
   LoadGame 0x4299c0 at 0x45da51) runs without GameLoop's set-up: the back
   buffer is neither cleared nor reloaded and the buttons' drawn states
   (+0x15) are not set to 3 (0x430814). LoadGame restores only the button
   states (+0x14) and clears the page drawn (0x50efa4). So `kept` takes
   the radar area, the buttons with their drawn states and the clocks of
   `before` (the game the menu was opened over), with the page to be
   rebuilt: a button whose loaded state equals the state it was last drawn
   in is not drawn again and shows the picture the back buffer kept. */
void hud_keep_after_menu_load(HudKept *kept, const HudKept *before);

/* Draw the sidebar, top bar and radar (after the map). `menus_open`: the
   frame is drawn under the in-game menus, where the original skips the
   game's draws (0x430e0f): the clocks and the page drawn last stay as
   they are, and the first two frames after the menus close rebuild the
   clocks (0x510414, two frames by 0x510418). */
void hud_draw_sidebar(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                      const HudAssets *assets, HudKept *kept, bool menus_open);

/* UpdateIconImage (0x40dba0): copy the sector `from` .. `to` (degrees
   clockwise from 12 o'clock, progress >> 6) of the icon into the clock,
   quadrant by quadrant with the 8.8 tangent table (0x6d1ce8), the 8-bit
   icon's bytes into the 8-bit image and the 16-bit file's icon through its
   palette into the 16-bit image (either icon may be NULL). Faithful
   quirks: the top row and the rows below cy + cy - 2 are never reached. */
void hud_update_icon_image(HudClock *clock, const ResourceImage *icon8, const ResourceImage *icon16, unsigned from, unsigned to);

/* The pointer's animation, one pair for the game and the menus as in the
   original: the frame 0x50b7c0 (0..7) and the draw count 0x50b7c4. */
typedef struct PointerAnimation {
    unsigned draws;
    int frame;
} PointerAnimation;

/* DrawPointer (0x40b2b0): when `show`, image `mode * 8 + frame` of
   MOUSE.R8 / .R16 at the pointer minus 24 minus the image offset, with
   index 0 transparent and index 1 the shadow (the frame's half colour);
   then the draw is counted, and every third one advances the frame. The
   count runs whether the pointer is shown or not. */
void hud_draw_pointer(Framebuffer *buffer, PointerAnimation *animation, int mode, int x, int y, const GameData *data,
                      const HudAssets *assets, bool show);

#endif
