/* UI_<language>.R8 (spec 11.5, LoadUIGraphics 0x449fa0): fifteen button
   groups of (x, y, up, down, hidden) followed by ten single images
   (power bars, banners, radar frames). */
#ifndef DUNE2000_DATA_UI_RESOURCE_H
#define DUNE2000_DATA_UI_RESOURCE_H

#include "data/resource.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define UI_BUTTON_COUNT 15
#define UI_SINGLE_COUNT 10

/* Sidebar buttons in group order (spec 7.2.3). */
enum UiButton {
    UI_BUTTON_SCROLL_BUILDINGS_UP = 0, UI_BUTTON_SCROLL_BUILDINGS_DOWN = 1,
    UI_BUTTON_SCROLL_UNITS_UP = 2, UI_BUTTON_SCROLL_UNITS_DOWN = 3,
    UI_BUTTON_REPAIR = 4, UI_BUTTON_SELL = 5, UI_BUTTON_MAP = 6, UI_BUTTON_GUARD = 7, UI_BUTTON_RETREAT = 8,
    UI_BUTTON_PAGE_BUILD = 9, UI_BUTTON_PAGE_STARPORT = 10, UI_BUTTON_OPTIONS = 11, UI_BUTTON_PAGE_UPGRADE = 12,
    UI_BUTTON_STARPORT_CANCEL = 13, UI_BUTTON_STARPORT_ORDER = 14
};

/* Single images after the groups. */
enum UiSingle {
    UI_SINGLE_POWER_BACK = 0, UI_SINGLE_POWER_RED = 1, UI_SINGLE_POWER_YELLOW = 2, UI_SINGLE_POWER_GREEN = 3,   /* 0x6cec70[0..3] */
    UI_SINGLE_BANNER_ACCOMPLISHED = 4, UI_SINGLE_BANNER_FAILED = 5,
    UI_SINGLE_RADAR_FRAME_FIRST = 6,    /* 6..8: the house emblems 0x6d18d8[0..2] */
    UI_SINGLE_RADAR_PLAIN = 9           /* the plain radar frame 0x77b2a8 (0x44a1af) */
};

typedef struct UiButtonImages {
    int x, y;
    ResourceImage up, down, hidden;     /* the state 1, 2 and 0 pictures (0x44a0db .. 0x44a0f4); hidden is drawn while the button is off (0x40f4dd) */
} UiButtonImages;

typedef struct UiResource {
    uint8_t *bytes;        /* owned copy of the file the images point into */
    UiButtonImages buttons[UI_BUTTON_COUNT];
    ResourceImage singles[UI_SINGLE_COUNT];
} UiResource;

bool ui_resource_parse(const uint8_t *bytes, size_t size, UiResource *out);
bool ui_resource_load(const char *path, UiResource *out);
void ui_resource_free(UiResource *resource);

#endif
