/* The credits page (spec 11.6): CreateCredits (0x425380) lays out the
   text.uib rows CreditsStart..CreditsEnd behind a screen of empty lines,
   and the scroller (0x425630, run by the page's draw) moves them up one
   pixel every 10 ms between y 50 and 350, fading the lines in over the
   top 30 pixels and out over the bottom 30; at the end it waits two
   seconds and starts again. The page takes no mouse input; Escape or Tab
   closes it (0x424cd6). */
#ifndef DUNE2000_INTERFACE_CREDITS_PAGE_H
#define DUNE2000_INTERFACE_CREDITS_PAGE_H

#include "interface/menu.h"

#include <stdbool.h>
#include <stdint.h>

#define CREDITS_FONT_HEIGHT 10       /* dword 0x4d8e68 */
#define CREDITS_STEP 1               /* dword 0x4d8e6c: pixels per step */
#define CREDITS_LEFT 0               /* dword 0x4d8e70 */
#define CREDITS_TOP 50               /* dword 0x4d8e74 */
#define CREDITS_RIGHT 640            /* dword 0x4d8e78 */
#define CREDITS_BOTTOM 350           /* dword 0x4d8e7c */
#define CREDITS_GAP 5                /* dword 0x4d8e80 */
#define CREDITS_LINE (CREDITS_FONT_HEIGHT + CREDITS_GAP)
#define CREDITS_FADE ((CREDITS_BOTTOM - CREDITS_TOP) / 10)
#define CREDITS_STEP_MS 10
#define CREDITS_RESTART_MS 2000

typedef struct CreditsScroller {
    const char **lines;          /* text per line, NULL for an empty one */
    int line_count;              /* 0x50ed88 */
    unsigned offset;             /* 0x50ed8c: pixels scrolled */
    unsigned total;              /* 0x50ed90 */
    unsigned step_ms;            /* 0x50eda4 */
    unsigned end_ms;             /* 0x50eda0 */
} CreditsScroller;

/* CreateCredits: the lines from the text table; the menus' input goes off. */
void credits_open(MenuSystem *menu);
/* 0x4255d0: free the lines; the input comes back. */
void credits_close(MenuSystem *menu);
/* The scroller's step and drawing for this frame (0x425630). */
void credits_draw(MenuSystem *menu, Framebuffer *buffer);

/* The shade of a line at `y` (0..32): faded in near the top, out near the
   bottom, full in between; -1 when the line is not drawn. */
int credits_line_level(int y);
/* Draw `text` centred between `left` and `right` with `colour` blended at
   `level` / 32 over the 16-bit frame (0x416230 -> 0x415f90 -> 0x41a1b0). */
void credits_draw_text(MenuSystem *menu, Framebuffer *buffer, const char *text, int left, int right, int y,
                       MenuColour colour, int level);

#endif
