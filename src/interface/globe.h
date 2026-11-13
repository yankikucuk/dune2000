/* The map-selection screen (spec 3.8, CreateGlobe 0x413d80, the per-frame
   step 0x414520): the planet map with its 27 regions painted by owner.
   The regions the last campaign record conquered are revealed one by one
   with a cross-fade and the house speech of the next record; only then do
   the two offered regions get their animated house markers, the attack
   cursor and the click that picks mission variant 1 or 2. */
#ifndef DUNE2000_INTERFACE_GLOBE_H
#define DUNE2000_INTERFACE_GLOBE_H

#include "interface/menu.h"

#define GLOBE_REGIONS 27
#define GLOBE_MAX_POINTS 7
#define GLOBE_NO_OWNER (-1)

/* The markers: CInterface::AddAnimations 0x420d40 with width 0x48, height
   0x46 and 14 fps (0x414686); the frame width is the widget width (0x475361). */
#define GLOBE_MARKER_WIDTH 72
#define GLOBE_MARKER_HEIGHT 70
#define GLOBE_MARKER_FPS 14

/* The reveal counter runs to 32 (0x4d86b4) in steps of 4 for the map fade and
   4 >> 1 = 2 for each region (0x4d86b8, 0x414de8 / 0x414e37). */
#define GLOBE_FADE_LIMIT 32
#define GLOBE_MAP_FADE_STEP 4
#define GLOBE_REGION_FADE_STEP 2

/* The cursor over an offered region (0x7941d0 = 2, 0x41454b). */
#define GLOBE_ATTACK_CURSOR 2

/* One entry of the region table at 0x4bb3b4 (27 x 72 bytes): the position the
   region picture is drawn at, then the outline polygon. */
typedef struct GlobeRegion {
    int blit_x, blit_y;
    int point_count;
    int x[GLOBE_MAX_POINTS], y[GLOBE_MAX_POINTS];
} GlobeRegion;

/* The owners CreateGlobe builds (0x413dcf..0x414351), indexed by region 1..27. */
typedef struct GlobeMap {
    int static_owner[GLOBE_REGIONS + 1];  /* after records 0 .. M-2: drawn into the map at once (0x414490) */
    int owner[GLOBE_REGIONS + 1];         /* after record M-1 too (0x50c448), the pictures of the reveal */
    bool pending[GLOBE_REGIONS + 1];      /* touched by record M-1: revealed one by one (0x50c528) */
} GlobeMap;

typedef enum GlobeStage {
    GLOBE_STAGE_MAP_FADE,     /* 0x50c558: DuneMap2 fades to dunemap */
    GLOBE_STAGE_REGION_FADE,  /* 0x50c55c: one pending region fades in */
    GLOBE_STAGE_DONE          /* 0x50c560 */
} GlobeStage;

/* The reveal state machine of 0x414ad0 / 0x4147d0. Platform free: it reads
   whether speech is playing and reports the speech to start and whether the
   menus take input, so the tests can drive it frame by frame. */
typedef struct GlobeReveal {
    GlobeStage stage;
    int counter;                          /* 0x50c568 */
    int shown_counter;                    /* the blend level drawn this frame */
    int current_region;                   /* 0x50c56c: the region fading in, 0 none */
    int order[GLOBE_REGIONS];             /* revealed regions in reveal order, the current one last */
    int revealed_count;
    int voice_house[3];                   /* the speech houses of record M (0x50c444 / 0x50c524 / 0x50c544) */
    bool voice_started[3];                /* 0x50c574 / 0x50c578 / 0x50c57c */
    bool has_picture[GLOBE_REGIONS + 1];  /* the region picture of its final owner loaded (0x50c4b8) */
} GlobeReveal;

/* What one reveal step asks of the menus. */
typedef struct GlobeRevealOutput {
    int speech_group;                     /* 0..2: start that group's sample (0x4760c0 / 0x458760), -1 none */
    bool input_enabled;                   /* the argument of 0x459610 this frame */
    bool input_changed;                   /* 0x459610 was called */
    bool waiting_for_speech;              /* a busy-wait loop of 0x4147d0 spins: the step stopped before it */
} GlobeRevealOutput;

typedef struct GlobeScreen {
    GlobeMap map;
    GlobeReveal reveal;
    const UiImage *static_picture[GLOBE_REGIONS + 1];  /* by static owner */
    const UiImage *final_picture[GLOBE_REGIONS + 1];   /* by final owner */
    const UiImage *dunemap;               /* UI_gfx\dunemap: the map with the region outlines (0x50c570) */
    Framebuffer *from_layer, *to_layer;   /* scratch planes of the cross-fade */
    int offered[2];                       /* regions of variant 1 and 2 (record M +0x00 / +0x01) */
    int marker_x[2], marker_y[2];
    bool markers_pending;                 /* 0x4d86b0: the markers are made once the reveal is over */
    int house, mission;
} GlobeScreen;

/* The region table at 0x4bb3b4, by 1-based region; NULL outside 1..27. */
const GlobeRegion *globe_region(int index_1_based);

/* PtInRegion on the region's polygon as CreatePolygonRgn(ALTERNATE) builds
   it: GDI's scan conversion, spans [left, right) per scanline, so the
   right and bottom boundary pixels are outside. */
bool globe_point_in_region(int region, int x, int y);

/* The owners and pending regions of CreateGlobe for `house` before
   campaign mission `mission` (1..9): records 0 .. M-2 are painted for good,
   record M-1 is painted and its regions are pending; record M only supplies
   the offered regions, markers and speech (0x413e25..0x414351). */
void globe_paint(const GameData *data, int house, int mission, GlobeMap *map);

/* Start the reveal: the speech houses of record M, all counters cleared
   (0x413dcf, 0x41412c..0x414149). `has_picture` stays to be filled. */
void globe_reveal_start(GlobeReveal *reveal, const CampaignRecord *record);

/* One menu frame of 0x414ad0. `speech_playing` is 0x78e16c (a voice is
   playing). While it is set, a new speech group and the end of the reveal
   wait in the original's busy loops (0x414879 / 0x41495f / 0x414a3f,
   0x414a00): the step stops there with `waiting_for_speech` set and
   changes nothing; called again once the speech has ended, it goes on
   from that point. */
void globe_reveal_step(GlobeReveal *reveal, const GlobeMap *map, bool speech_playing, GlobeRevealOutput *output);

/* The marker position of offered region `region`: the record's (x, y) unless
   both are 0, else the polygon centre minus (16, 32) (0x41464f, 0x414045). */
void globe_marker_position(int region, int record_x, int record_y, int *x, int *y);

void globe_open(MenuSystem *menu, MenuPage *page);
void globe_close(MenuSystem *menu);
/* The per-frame step 0x414520: cursor, reveal, markers. A speech wait of
   the reveal sets menu->hold to MENU_HOLD_GLOBE_SPEECH and ends the step. */
void globe_update(MenuSystem *menu, MenuPage *page);
/* MENU_HOLD_GLOBE_SPEECH once the speech has ended (menu->speech_playing
   clear): the step goes on after the wait (reveal, markers) and the hold
   ends. Returns true while the speech still holds the program. */
bool globe_continue_reveal(MenuSystem *menu, MenuPage *page);
/* The click test 0x415030, from the mouse-down handler (0x41fbf6). */
void globe_mouse_down(MenuSystem *menu, int x, int y);
/* True while the reveal owns the screen: the page draws only the map (see globe_draw_map). */
bool globe_revealing(const MenuSystem *menu);
/* The map as the page background: the reveal's cross-fade while it runs,
   afterwards dunemap with every region picture. */
void globe_draw_map(MenuSystem *menu, MenuPage *page, Framebuffer *buffer);

#endif
