#include "interface/globe.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 27 x 72 bytes at 0x4bb3bc: point count, then up to seven (x, y) screen points. */
static const GlobeRegion REGIONS[GLOBE_REGIONS] = {
    {5, {0, 64, 85, 54, 0}, {74, 73, 121, 165, 175}},
    {5, {0, 37, 70, 49, 0}, {175, 169, 234, 270, 271}},
    {6, {0, 49, 63, 122, 111, 0}, {271, 270, 247, 281, 327, 328}},
    {7, {38, 55, 73, 121, 102, 63, 70}, {169, 165, 139, 147, 269, 247, 235}},
    {6, {64, 180, 194, 120, 73, 86}, {73, 73, 131, 147, 139, 121}},
    {5, {120, 194, 221, 217, 113}, {147, 131, 149, 208, 201}},
    {5, {113, 217, 209, 122, 101}, {202, 209, 261, 281, 268}},
    {4, {123, 209, 219, 111}, {281, 261, 327, 327}},
    {4, {181, 313, 221, 194}, {73, 73, 149, 131}},
    {6, {221, 267, 304, 271, 214, 217}, {149, 113, 175, 217, 232, 208}},
    {6, {214, 269, 286, 280, 220, 209}, {232, 216, 269, 327, 327, 261}},
    {5, {313, 396, 394, 369, 283}, {73, 73, 114, 119, 99}},
    {6, {282, 369, 371, 324, 305, 267}, {100, 119, 156, 189, 175, 113}},
    {5, {305, 364, 351, 286, 271}, {175, 218, 276, 268, 217}},
    {4, {286, 384, 470, 280}, {269, 280, 327, 327}},
    {6, {369, 395, 440, 364, 325, 371}, {119, 114, 186, 218, 189, 156}},
    {6, {364, 440, 449, 413, 384, 352}, {217, 188, 239, 295, 280, 276}},
    {5, {396, 471, 482, 411, 395}, {73, 73, 132, 138, 114}},
    {5, {410, 518, 519, 444, 441}, {138, 130, 181, 206, 188}},
    {6, {445, 519, 572, 566, 507, 449}, {207, 181, 196, 227, 245, 239}},
    {5, {449, 507, 505, 468, 412}, {239, 245, 327, 327, 295}},
    {4, {471, 572, 555, 483}, {73, 73, 127, 132}},
    {6, {517, 555, 639, 639, 573, 520}, {130, 127, 142, 172, 195, 181}},
    {5, {573, 639, 639, 611, 566}, {196, 172, 244, 259, 288}},
    {6, {508, 567, 611, 573, 571, 506}, {246, 228, 260, 290, 327, 327}},
    {4, {572, 639, 639, 555}, {73, 73, 141, 127}},
    {5, {573, 611, 638, 639, 570}, {290, 260, 244, 327, 327}},
};

#define MARKER_FRAME_WIDTH 60
#define MARKER_FPS 10

const GlobeRegion *globe_region(int index)
{
    if (index < 1 || index > GLOBE_REGIONS) return NULL;
    return &REGIONS[index - 1];
}

bool globe_point_in_region(int region, int x, int y)
{
    const GlobeRegion *r = globe_region(region);
    if (r == NULL) return false;
    bool inside = false;
    for (int i = 0, j = r->point_count - 1; i < r->point_count; j = i++) {
        bool crosses = (r->y[i] > y) != (r->y[j] > y);
        if (crosses) {
            long cross_x = r->x[j] - r->x[i];
            long cross_y = r->y[j] - r->y[i];
            long edge_x = r->x[i] + cross_x * (y - r->y[i]) / (cross_y != 0 ? cross_y : 1);
            if (x < edge_x) inside = !inside;
        }
    }
    return inside;
}

static void paint_record(const CampaignRecord *record, int owner[], bool selectable[], bool mark_selectable, int player_house)
{
    const uint8_t *groups[3] = {record->regions_atreides, record->regions_harkonnen, record->regions_ordos};
    for (int house = 0; house < 3; house++) {
        for (int i = 0; i < 3; i++) {
            int region = groups[house][i];
            if (region < 1 || region > GLOBE_REGIONS) continue;
            owner[region] = house;
            if (mark_selectable) selectable[region] = true;
        }
    }
    int offered[2] = {record->region1, record->region2};
    for (int i = 0; i < 2; i++) {
        if (offered[i] < 1 || offered[i] > GLOBE_REGIONS) continue;
        owner[offered[i]] = player_house;
        if (mark_selectable) selectable[offered[i]] = true;
    }
}

void globe_paint(const GameData *data, int house, int mission, int owner[GLOBE_REGIONS + 1], bool selectable[GLOBE_REGIONS + 1])
{
    for (int i = 0; i <= GLOBE_REGIONS; i++) {
        owner[i] = -1;
        selectable[i] = false;
    }
    for (int m = 1; m < mission && m <= 9; m++) paint_record(&data->campaign[house * 10 + m], owner, selectable, false, house);
    if (mission >= 1 && mission <= 9) {
        const CampaignRecord *current = &data->campaign[house * 10 + mission];
        /* the current record's groups are painted but only its offered regions stay the player's to pick */
        const uint8_t *groups[3] = {current->regions_atreides, current->regions_harkonnen, current->regions_ordos};
        for (int h = 0; h < 3; h++) {
            for (int i = 0; i < 3; i++) {
                int region = groups[h][i];
                if (region >= 1 && region <= GLOBE_REGIONS) {
                    owner[region] = h;
                    selectable[region] = true;
                }
            }
        }
        int offered[2] = {current->region1, current->region2};
        for (int i = 0; i < 2; i++) {
            if (offered[i] >= 1 && offered[i] <= GLOBE_REGIONS) selectable[offered[i]] = true;
        }
    }
}

void globe_open(MenuSystem *menu, MenuPage *page)
{
    globe_close(menu);
    GlobeScreen *globe = calloc(1, sizeof *globe);
    if (globe == NULL) return;
    menu->globe = globe;
    globe->house = menu_get_int(menu, "gSideId") % 3;
    globe->mission = menu_get_int(menu, "gMissionNumber");
    if (globe->mission < 1) globe->mission = 1;
    if (globe->mission > 9) globe->mission = 9;
    globe_paint(menu->data, globe->house, globe->mission, globe->owner, globe->selectable);
    const CampaignRecord *record = &menu->data->campaign[globe->house * 10 + globe->mission];
    globe->offered[0] = record->region1;
    globe->offered[1] = record->region2;
    globe->marker_x[0] = record->marker1_x;
    globe->marker_y[0] = record->marker1_y;
    globe->marker_x[1] = record->marker2_x;
    globe->marker_y[1] = record->marker2_y;
    for (int i = 0; i < 2; i++) {
        const GlobeRegion *r = globe_region(globe->offered[i]);
        if (r == NULL || (globe->marker_x[i] == 0 && globe->marker_y[i] == 0)) {
            /* the polygon centre minus (16, 32) */
            if (r != NULL) {
                long sx = 0, sy = 0;
                for (int p = 0; p < r->point_count; p++) { sx += r->x[p]; sy += r->y[p]; }
                globe->marker_x[i] = (int)(sx / r->point_count) - 16;
                globe->marker_y[i] = (int)(sy / r->point_count) - 32;
            }
        }
    }
    static const char *const MARKERS[3] = {"ATpoint", "HKpoint", "ORpoint"};
    globe->marker = menu_page_image(menu, page, MARKERS[globe->house]);
    globe->marker_time_ms = menu->now_ms;
    for (int region = 1; region <= GLOBE_REGIONS; region++) {
        if (globe->owner[region] < 0) continue;
        char name[32];
        snprintf(name, sizeof name, "Regions/%c%d", "AHO"[globe->owner[region]], region);
        globe->region_image[region] = menu_page_image(menu, page, name);
    }
    globe->hovered_region = 0;
}

void globe_close(MenuSystem *menu)
{
    free(menu->globe);
    menu->globe = NULL;
}

static int region_at(const GlobeScreen *globe, int x, int y)
{
    for (int region = 1; region <= GLOBE_REGIONS; region++) {
        if (globe_point_in_region(region, x, y)) return region;
    }
    (void)globe;
    return 0;
}

void globe_update(MenuSystem *menu, MenuPage *page, const InputState *input)
{
    GlobeScreen *globe = menu->globe;
    if (globe == NULL) return;
    (void)page;
    if (globe->marker != NULL && menu->now_ms - globe->marker_time_ms >= 1000u / MARKER_FPS) {
        globe->marker_time_ms = menu->now_ms;
        int frames = globe->marker->width / MARKER_FRAME_WIDTH;
        if (frames > 0) globe->marker_frame = (globe->marker_frame + 1) % frames;
    }
    int region = region_at(globe, input->mouse_x, input->mouse_y);
    if (region != globe->hovered_region) {
        globe->hovered_region = region;
        /* 0x4147d0: the speech sample of the house owning the region under the cursor */
        if (region > 0 && globe->owner[region] >= 0) {
            const CampaignRecord *record = &menu->data->campaign[globe->house * 10 + globe->mission];
            for (int k = 0; k < 3; k++) {
                if (record->voice_house[k] == globe->owner[region] && record->voice_sample[k][0]) {
                    menu_request(menu, MENU_REQUEST_SAMPLE, record->voice_sample[k], 0);
                    break;
                }
            }
        }
    }
    if (input->left_pressed && region > 0) {
        for (int variant = 0; variant < 2; variant++) {
            if (globe->offered[variant] != region) continue;
            const CampaignRecord *record = &menu->data->campaign[globe->house * 10 + globe->mission];
            snprintf(menu->chosen_stem, sizeof menu->chosen_stem, "%s", variant == 0 ? record->stem1 : record->stem2);
            char movie_page[MENU_NAME_LENGTH];
            static const char *const HOUSES[3] = {"ATREIDES", "HARKONNEN", "ORDOS"};
            snprintf(movie_page, sizeof movie_page, "MVE_%s%d", HOUSES[globe->house], globe->mission);
            menu_navigate(menu, NAV_JUMP, movie_page, NULL, 0);
            return;
        }
    }
}

void globe_draw(MenuSystem *menu, MenuPage *page, Framebuffer *buffer)
{
    static const ClipRect clip = {0, 0, SCREEN_WIDTH, SCREEN_HEIGHT};
    GlobeScreen *globe = menu->globe;
    if (globe == NULL) return;
    (void)page;
    for (int region = 1; region <= GLOBE_REGIONS; region++) {
        const UiImage *image = globe->region_image[region];
        const GlobeRegion *r = globe_region(region);
        if (image == NULL || r == NULL) continue;
        int left = r->x[0], top = r->y[0];
        for (int p = 1; p < r->point_count; p++) {
            if (r->x[p] < left) left = r->x[p];
            if (r->y[p] < top) top = r->y[p];
        }
        framebuffer_blit_transparent(buffer, &clip, left, top, image->pixels, image->width, image->height);
    }
    if (globe->marker != NULL) {
        for (int i = 0; i < 2; i++) {
            if (globe->offered[i] < 1) continue;
            for (int row = 0; row < globe->marker->height; row++) {
                framebuffer_blit_transparent(buffer, &clip, globe->marker_x[i], globe->marker_y[i] + row,
                                             globe->marker->pixels + (size_t)row * (size_t)globe->marker->width +
                                                 (size_t)globe->marker_frame * MARKER_FRAME_WIDTH,
                                             MARKER_FRAME_WIDTH, 1);
            }
        }
    }
    /* the offered regions carry the mission names when hovered */
    if (globe->hovered_region > 0 && globe->selectable[globe->hovered_region]) {
        const CampaignRecord *record = &menu->data->campaign[globe->house * 10 + globe->mission];
        const char *stem = globe->hovered_region == globe->offered[0] ? record->stem1
                         : globe->hovered_region == globe->offered[1] ? record->stem2 : NULL;
        if (stem != NULL) {
            MenuColour colour = menu_colour(menu, "Yellow");
            menu_draw_text_in_box(menu, buffer, 220, 340, 200, 16, stem, colour, TEXT_CENTRE, false, COLOUR_NONE);
        }
    }
}
