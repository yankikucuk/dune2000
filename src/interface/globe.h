/* The map-selection screen (spec 3.8, CreateGlobe 0x413d80): the planet
   map with its 27 regions painted by owner, the two offered regions of
   the current campaign record marked and selectable, a click choosing
   mission variant 1 or 2. */
#ifndef DUNE2000_INTERFACE_GLOBE_H
#define DUNE2000_INTERFACE_GLOBE_H

#include "interface/menu.h"

#define GLOBE_REGIONS 27
#define GLOBE_MAX_POINTS 7

typedef struct GlobeRegion {
    int point_count;
    int x[GLOBE_MAX_POINTS], y[GLOBE_MAX_POINTS];
} GlobeRegion;

typedef struct GlobeScreen {
    int owner[GLOBE_REGIONS + 1];        /* 1-based region -> 0 Atreides, 1 Harkonnen, 2 Ordos, -1 none */
    bool selectable[GLOBE_REGIONS + 1];
    const UiImage *region_image[GLOBE_REGIONS + 1];
    const UiImage *marker;               /* ATpoint / HKpoint / ORpoint strip */
    int marker_frame;
    unsigned marker_time_ms;
    int offered[2];                      /* regions of variant 1 and 2 */
    int marker_x[2], marker_y[2];
    int hovered_region;
    int house, mission;
} GlobeScreen;

/* The outline table at 0x4bb3bc. */
const GlobeRegion *globe_region(int index_1_based);
/* PtInRegion: point in the polygon of a region. */
bool globe_point_in_region(int region, int x, int y);
/* Region owners after the missions before `mission` of `house` (steps 1 and 2 of 3.8). */
void globe_paint(const GameData *data, int house, int mission, int owner[GLOBE_REGIONS + 1], bool selectable[GLOBE_REGIONS + 1]);

void globe_open(MenuSystem *menu, MenuPage *page);
void globe_close(MenuSystem *menu);
void globe_update(MenuSystem *menu, MenuPage *page, const InputState *input);
void globe_draw(MenuSystem *menu, MenuPage *page, Framebuffer *buffer);

#endif
