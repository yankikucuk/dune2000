/* Page transitions (0x45a8a0, 0x45a9e0 and the effects 0x45acc0,
   0x45af20, 0x45b090). Opening a page arms its entering transition
   (menus.uib's first number), closing one its leaving transition (the
   second); the last page opened or closed by a navigation sets the
   effect. The full redraw after the navigation (0x45a8a0) captures the
   screen as it was and the pages as they are now, and the update then
   moves from one to the other one step per call, the menus taking no
   input meanwhile. Only the 16-bit display outside the game animates. */
#ifndef DUNE2000_INTERFACE_MENU_TRANSITION_H
#define DUNE2000_INTERFACE_MENU_TRANSITION_H

#include "render/framebuffer.h"

#include <stdbool.h>
#include <stdint.h>

/* The effect numbers of menus.uib (the text loader's FADE / TWEEN / SKIP). */
typedef enum MenuTransitionMode {
    TRANSITION_FADE = 0,             /* checkerboard fade: an entering page darkens the old screen, then brings the new one in */
    TRANSITION_FADE_ALTERNATE = 1,   /* the same two halves, the other one first */
    TRANSITION_BLEND = 2,            /* cross-fade in 8 steps */
    TRANSITION_NONE = 3
} MenuTransitionMode;

#define TRANSITION_STEP_MS 12        /* dword +0x138 = 12 (0x459a3d) */
#define TRANSITION_BLEND_END 32      /* the blend level reaches 0x20 */
#define TRANSITION_FADE_STEPS 10

typedef struct MenuTransition {
    bool active;                     /* +0x11d */
    bool start_pending;              /* a page opened or closed: the next full redraw captures the frames */
    bool captured;                   /* old_frame / new_frame / shown hold this transition */
    int mode;                        /* +0x120 */
    int counter;                     /* +0x11c */
    bool old_faded;                  /* +0x135: the old screen has been darkened */
    bool new_shown;                  /* +0x134: the new screen has been brought in */
    bool entering;                   /* +0x136: armed by an opening page */
    unsigned last_step_ms;           /* +0x13c */
    ClipRect rect;                   /* +0x124: the whole screen for the fades, the page for the others */
    uint16_t *old_frame;             /* +0x114: the screen when the transition started */
    uint16_t *new_frame;             /* +0x118: the pages redrawn */
    uint16_t *shown;                 /* the screen during the transition */
} MenuTransition;

/* The cross-fade of 0x45acc0: inside `rect`, each 5:5:5 channel becomes
   (new * level + old * (32 - level)) >> 5. */
void transition_blend(uint16_t *out, const uint16_t *old_frame, const uint16_t *new_frame, const ClipRect *rect, int level);
/* 0x45af20: every other pixel of `out` (a checkerboard whose phase follows
   `counter`) has its channels halved. */
void transition_darken(uint16_t *out, const ClipRect *rect, int counter);
/* 0x45b090: every other pixel of `out` becomes the new frame's pixel with
   its channels shifted right by (10 - counter) / 2. */
void transition_reveal(uint16_t *out, const uint16_t *new_frame, const ClipRect *rect, int counter);

/* Arm a transition for a page opened (`entering`) or closed with the
   menus.uib effect `mode` and the page rectangle (0x41e562, 0x41f530). */
void transition_arm(MenuTransition *transition, int mode, bool entering, const ClipRect *page_rect);
/* The full redraw after a navigation (0x45a8a0): keep the screen as it
   was and the pages as they are now. `allowed` is false outside the
   16-bit menus or in the game (the transition ends, the input comes
   back). Returns whether an effect now runs (not for SKIP pages). */
bool transition_capture(MenuTransition *transition, const uint16_t *screen_before, const uint16_t *pages_now, bool allowed);
/* One update call (0x45a9e0): advance the effect into `shown`. Returns
   whether the transition still runs; `allowed` is false outside the
   16-bit menus (then it ends at once). */
bool transition_step(MenuTransition *transition, unsigned now_ms, bool allowed);
void transition_free(MenuTransition *transition);

#endif
