/* The map-selection screen (spec 3.8). Original code: CreateGlobe 0x413d80
   builds the owners, the static map 0x414490, the per-frame step 0x414520,
   the reveal 0x414ad0 with its region picker 0x4147d0 and cross-fade
   0x414e50, the hover test 0x415140 and the click test 0x415030. */
#include "interface/globe.h"
#include "interface/menu_commands.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const ClipRect SCREEN_CLIP = {0, 0, SCREEN_WIDTH, SCREEN_HEIGHT};

/* 27 x 72 bytes at 0x4bb3b4: picture x, picture y, point count, then up to
   seven (x, y) outline points (the polygons start at 0x4bb3bc). */
static const GlobeRegion REGIONS[GLOBE_REGIONS] = {
    {1, 72, 5, {0, 64, 85, 54, 0}, {74, 73, 121, 165, 175}},
    {1, 166, 5, {0, 37, 70, 49, 0}, {175, 169, 234, 270, 271}},
    {1, 245, 6, {0, 49, 63, 122, 111, 0}, {271, 270, 247, 281, 327, 328}},
    {34, 136, 7, {38, 55, 73, 121, 102, 63, 70}, {169, 165, 139, 147, 269, 247, 235}},
    {63, 71, 6, {64, 180, 194, 120, 73, 86}, {73, 73, 131, 147, 139, 121}},
    {112, 130, 5, {120, 194, 221, 217, 113}, {147, 131, 149, 208, 201}},
    {101, 198, 5, {113, 217, 209, 122, 101}, {202, 209, 261, 281, 268}},
    {107, 256, 4, {123, 209, 219, 111}, {281, 261, 327, 327}},
    {178, 72, 4, {181, 313, 221, 194}, {73, 73, 149, 131}},
    {206, 111, 6, {221, 267, 304, 271, 214, 217}, {149, 113, 175, 217, 232, 208}},
    {203, 210, 6, {214, 269, 286, 280, 220, 209}, {232, 216, 269, 327, 327, 261}},
    {276, 71, 5, {313, 396, 394, 369, 283}, {73, 73, 114, 119, 99}},
    {264, 101, 6, {282, 369, 371, 324, 305, 267}, {100, 119, 156, 189, 175, 113}},
    {263, 171, 5, {305, 364, 351, 286, 271}, {175, 218, 276, 268, 217}},
    {275, 267, 4, {286, 384, 470, 280}, {269, 280, 327, 327}},
    {313, 109, 6, {369, 395, 440, 364, 325, 371}, {119, 114, 186, 218, 189, 156}},
    {347, 188, 6, {364, 440, 449, 413, 384, 352}, {217, 188, 239, 295, 280, 276}},
    {391, 73, 5, {396, 471, 482, 411, 395}, {73, 73, 132, 138, 114}},
    {402, 115, 5, {410, 518, 519, 444, 441}, {138, 130, 181, 206, 188}},
    {435, 178, 6, {445, 519, 572, 566, 507, 449}, {207, 181, 196, 227, 245, 239}},
    {406, 234, 5, {449, 507, 505, 468, 412}, {239, 245, 327, 327, 295}},
    {470, 73, 4, {471, 572, 555, 483}, {73, 73, 127, 132}},
    {517, 126, 6, {517, 555, 639, 639, 573, 520}, {130, 127, 142, 172, 195, 181}},
    {563, 168, 5, {573, 639, 639, 611, 566}, {196, 172, 244, 259, 288}},
    {501, 227, 6, {508, 567, 611, 573, 571, 506}, {246, 228, 260, 290, 327, 327}},
    {547, 73, 4, {572, 639, 639, 555}, {73, 73, 141, 127}},
    {563, 242, 5, {573, 611, 638, 639, 570}, {290, 260, 244, 327, 327}},
};

static const char *const MARKER_IMAGES[3] = {"ATpoint", "HKpoint", "ORpoint"};

const GlobeRegion *globe_region(int index)
{
    if (index < 1 || index > GLOBE_REGIONS) return NULL;
    return &REGIONS[index - 1];
}

/* ---- the region hit test: GDI's polygon region ---- */

/* One polygon edge as GDI's scan conversion steps it: the integer
   Bresenham walk of the X11 region code that CreatePolygonRgn uses, one
   x per scanline from the edge's upper end. */
typedef struct ScanEdge {
    int x, error, step, step_long, increment_long, increment;
} ScanEdge;

static void scan_edge_start(ScanEdge *edge, int dy, int top_x, int bottom_x)
{
    int dx = bottom_x - top_x;
    edge->x = top_x;
    edge->step = dx / dy;
    if (dx < 0) {
        edge->step_long = edge->step - 1;
        edge->increment_long = -2 * dx + 2 * dy * edge->step_long;
        edge->increment = -2 * dx + 2 * dy * edge->step;
        edge->error = 2 * edge->step * dy - 2 * dx - 2 * dy;
    } else {
        edge->step_long = edge->step + 1;
        edge->increment_long = 2 * dx - 2 * dy * edge->step_long;
        edge->increment = 2 * dx - 2 * dy * edge->step;
        edge->error = -2 * edge->step * dy + 2 * dx;
    }
}

static void scan_edge_next_row(ScanEdge *edge)
{
    bool long_step = edge->step_long > 0 ? edge->error > 0 : edge->error >= 0;
    edge->x += long_step ? edge->step_long : edge->step;
    edge->error += long_step ? edge->increment_long : edge->increment;
}

static int compare_ints(const void *left, const void *right)
{
    int a = *(const int *)left, b = *(const int *)right;
    return (a > b) - (a < b);
}

bool globe_point_in_region(int region, int x, int y)
{
    /* PtInRegion on CreatePolygonRgn(..., ALTERNATE) (0x415030, 0x415140):
       an edge covers the scanlines from its upper end to one above its
       lower end (horizontal edges none); on each scanline the edges' x
       values, sorted, pair up into spans [left, right) - so the right and
       bottom boundary pixels stay outside. Checked pixel for pixel against
       GDI (Wine 11.21) for all 27 regions over the 640 x 400 screen. */
    const GlobeRegion *r = globe_region(region);
    if (r == NULL) return false;
    int crossings[GLOBE_MAX_POINTS];
    int count = 0;
    for (int i = 0; i < r->point_count; i++) {
        int j = i == 0 ? r->point_count - 1 : i - 1;
        if (r->y[i] == r->y[j]) continue;
        bool downwards = r->y[j] < r->y[i];
        int top_x = downwards ? r->x[j] : r->x[i], top_y = downwards ? r->y[j] : r->y[i];
        int bottom_x = downwards ? r->x[i] : r->x[j], bottom_y = downwards ? r->y[i] : r->y[j];
        if (y < top_y || y >= bottom_y) continue;
        ScanEdge edge;
        scan_edge_start(&edge, bottom_y - top_y, top_x, bottom_x);
        for (int row = top_y; row < y; row++) scan_edge_next_row(&edge);
        crossings[count++] = edge.x;
    }
    qsort(crossings, (size_t)count, sizeof crossings[0], compare_ints);
    for (int k = 0; k + 1 < count; k += 2) {
        if (x >= crossings[k] && x < crossings[k + 1]) return true;
    }
    return false;
}

/* ---- the owners (CreateGlobe 0x413d80) ---- */

static bool valid_region(int region)
{
    return region >= 1 && region <= GLOBE_REGIONS;
}

/* One record painted: the A / H / O groups (+0x24 / +0x27 / +0x2a) take their
   houses, then the offered regions (+0x00 / +0x01) the player's house. */
static void paint_record(const CampaignRecord *record, int player_house, int owner[], bool pending[])
{
    const uint8_t *groups[3] = {record->regions_atreides, record->regions_harkonnen, record->regions_ordos};
    for (int house = 0; house < 3; house++) {
        for (int i = 0; i < 3; i++) {
            int region = groups[house][i];
            if (!valid_region(region)) continue;
            owner[region] = house;
            if (pending != NULL) pending[region] = true;
        }
    }
    const int offered[2] = {record->region1, record->region2};
    for (int i = 0; i < 2; i++) {
        if (!valid_region(offered[i])) continue;
        owner[offered[i]] = player_house;
        if (pending != NULL) pending[offered[i]] = true;
    }
}

void globe_paint(const GameData *data, int house, int mission, GlobeMap *map)
{
    for (int region = 0; region <= GLOBE_REGIONS; region++) {
        map->static_owner[region] = GLOBE_NO_OWNER;
        map->owner[region] = GLOBE_NO_OWNER;
        map->pending[region] = false;
    }
    if (mission < 1 || mission > 9) return;
    /* 0x413e25..0x413ff6: records 0 .. M-2 (record 0 is the starting map) */
    for (int m = 0; m < mission - 1; m++) paint_record(&data->campaign[house * 10 + m], house, map->static_owner, NULL);
    memcpy(map->owner, map->static_owner, sizeof map->owner);
    /* 0x414155..0x414351: record M-1 paints again and marks what it touches */
    paint_record(&data->campaign[house * 10 + mission - 1], house, map->owner, map->pending);
}

/* ---- the reveal (0x414ad0, 0x4147d0) ---- */

void globe_reveal_start(GlobeReveal *reveal, const CampaignRecord *record)
{
    memset(reveal, 0, sizeof *reveal);
    reveal->stage = GLOBE_STAGE_MAP_FADE;
    for (int group = 0; group < 3; group++) reveal->voice_house[group] = record->voice_house[group];
}

/* 0x4147d0: the first pending region with a picture owned by speech house 0,
   else 1, else 2, in region order. Returns 0 when none is left. */
static int next_pending_region(const GlobeReveal *reveal, const GlobeMap *map, bool pending[], int *group)
{
    for (int g = 0; g < 3; g++) {
        for (int region = 1; region <= GLOBE_REGIONS; region++) {
            if (pending[region] && reveal->has_picture[region] && map->owner[region] == reveal->voice_house[g]) {
                *group = g;
                return region;
            }
        }
    }
    *group = -1;
    return 0;
}

static void pending_now(const GlobeReveal *reveal, const GlobeMap *map, bool pending[])
{
    memcpy(pending, map->pending, sizeof map->pending);
    for (int i = 0; i < reveal->revealed_count; i++) pending[reveal->order[i]] = false;
}

/* The busy loops of 0x4147d0 wait for the playing speech before a group's
   first region (0x414879, 0x41495f, 0x414a3f) and before reporting the end
   (0x414a00). The whole program stands still in them; the menus report
   the wait as a hold (MENU_HOLD_GLOBE_SPEECH) and the application keeps
   the window alive until the speech has ended. */
static bool must_wait_for_speech(const GlobeReveal *reveal, int region, int group, bool speech_playing)
{
    if (!speech_playing) return false;
    return region == 0 || !reveal->voice_started[group];
}

static void begin_region(GlobeReveal *reveal, int region, int group, GlobeRevealOutput *output)
{
    reveal->current_region = region;
    reveal->order[reveal->revealed_count++] = region;
    if (!reveal->voice_started[group]) {
        reveal->voice_started[group] = true;
        output->speech_group = group;
    }
}

/* 0x414d2e..0x414d9f: the last region is copied, the reveal is over and the
   menus take input again (0x459610(1)). */
static void finish_reveal(GlobeReveal *reveal, GlobeRevealOutput *output)
{
    reveal->stage = GLOBE_STAGE_DONE;
    reveal->current_region = 0;
    output->input_changed = true;
    output->input_enabled = true;
}

/* The counter passed 32: the map fade or the current region is complete and
   the next pending region starts (0x414ae9..0x414d9f). False while waiting. */
static bool advance_reveal(GlobeReveal *reveal, const GlobeMap *map, bool speech_playing, GlobeRevealOutput *output)
{
    bool pending[GLOBE_REGIONS + 1];
    pending_now(reveal, map, pending);
    int group;
    int region = next_pending_region(reveal, map, pending, &group);
    if (must_wait_for_speech(reveal, region, group, speech_playing)) {
        output->waiting_for_speech = true;
        return false;
    }
    reveal->counter = 0;
    if (region == 0) finish_reveal(reveal, output);
    else {
        reveal->stage = GLOBE_STAGE_REGION_FADE;
        begin_region(reveal, region, group, output);
    }
    return true;
}

void globe_reveal_step(GlobeReveal *reveal, const GlobeMap *map, bool speech_playing, GlobeRevealOutput *output)
{
    output->speech_group = -1;
    output->input_changed = false;
    output->input_enabled = true;
    output->waiting_for_speech = false;
    if (reveal->stage == GLOBE_STAGE_DONE) return;
    if (reveal->counter > GLOBE_FADE_LIMIT && !advance_reveal(reveal, map, speech_playing, output)) return;
    if (reveal->stage == GLOBE_STAGE_DONE) return;
    /* 0x414da2 / 0x414df4: every fade frame keeps the input off (0x459610(0)) */
    output->input_changed = true;
    output->input_enabled = false;
    reveal->shown_counter = reveal->counter;
    reveal->counter += reveal->stage == GLOBE_STAGE_MAP_FADE ? GLOBE_MAP_FADE_STEP : GLOBE_REGION_FADE_STEP;
}

void globe_marker_position(int region, int record_x, int record_y, int *x, int *y)
{
    *x = record_x;
    *y = record_y;
    const GlobeRegion *r = globe_region(region);
    if (r == NULL || record_x != 0 || record_y != 0) return;
    /* 0x414045..0x414075: the mean of the points minus (16, 32), truncating */
    int sum_x = 0, sum_y = 0;
    for (int p = 0; p < r->point_count; p++) {
        sum_x += r->x[p];
        sum_y += r->y[p];
    }
    *x = sum_x / r->point_count - 16;
    *y = sum_y / r->point_count - 32;
}

/* ---- the page ---- */

/* UI_gfx\Regions\<a|h|o><n> by owner (0x4140a7, 0x41435d). */
static const UiImage *region_picture(MenuSystem *menu, MenuPage *page, int region, int owner)
{
    if (owner < 0 || owner > 2) return NULL;
    char name[32];
    snprintf(name, sizeof name, "Regions/%c%d", "AHO"[owner], region);
    return menu_page_image(menu, page, name);
}

static void load_pictures(MenuSystem *menu, MenuPage *page, GlobeScreen *globe)
{
    for (int region = 1; region <= GLOBE_REGIONS; region++) {
        globe->static_picture[region] = region_picture(menu, page, region, globe->map.static_owner[region]);
        globe->final_picture[region] = region_picture(menu, page, region, globe->map.owner[region]);
        globe->reveal.has_picture[region] = globe->final_picture[region] != NULL;
    }
    globe->dunemap = menu_page_image(menu, page, "dunemap");
    /* the marker strip is loaded with the page */
    (void)menu_page_image(menu, page, MARKER_IMAGES[globe->house]);
}

static void place_markers(GlobeScreen *globe, const CampaignRecord *record)
{
    globe->offered[0] = record->region1;
    globe->offered[1] = record->region2;
    globe_marker_position(record->region1, record->marker1_x, record->marker1_y, &globe->marker_x[0], &globe->marker_y[0]);
    globe_marker_position(record->region2, record->marker2_x, record->marker2_y, &globe->marker_x[1], &globe->marker_y[1]);
}

void globe_open(MenuSystem *menu, MenuPage *page)
{
    globe_close(menu);
    GlobeScreen *globe = calloc(1, sizeof *globe);
    if (globe == NULL) return;
    globe->from_layer = calloc(1, sizeof *globe->from_layer);
    globe->to_layer = calloc(1, sizeof *globe->to_layer);
    menu->globe = globe;
    globe->house = menu_get_int(menu, "gSideId") % 3;
    globe->mission = menu_get_int(menu, "gMissionNumber");
    if (globe->mission < 1) globe->mission = 1;
    if (globe->mission > 9) globe->mission = 9;
    const CampaignRecord *record = &menu->data->campaign[globe->house * 10 + globe->mission];
    globe_paint(menu->data, globe->house, globe->mission, &globe->map);
    globe_reveal_start(&globe->reveal, record);
    load_pictures(menu, page, globe);
    place_markers(globe, record);
    globe->markers_pending = true;
}

void globe_close(MenuSystem *menu)
{
    if (menu->globe == NULL) return;
    free(menu->globe->from_layer);
    free(menu->globe->to_layer);
    free(menu->globe);
    menu->globe = NULL;
    menu->cursor_id = 0;   /* 0x41447e */
}

/* 0x415140: inside offered region 1 or 2 (record M +0x00 / +0x01). */
static int offered_variant_at(const GlobeScreen *globe, int x, int y)
{
    for (int variant = 0; variant < 2; variant++) {
        if (valid_region(globe->offered[variant]) && globe_point_in_region(globe->offered[variant], x, y)) return variant + 1;
    }
    return 0;
}

static void request_speech(MenuSystem *menu, const GlobeScreen *globe, int group)
{
    const CampaignRecord *record = &menu->data->campaign[globe->house * 10 + globe->mission];
    const char *sample = record->voice_sample[group];
    /* 0x4148c5: "NONE" plays nothing; 0x4149dc queues the voice
       (0x458760(id, 0, 0, 0)) and UpdateSpeech starts it at once (0x4149f4) */
    if (strcmp(sample, "NONE") != 0) menu_request(menu, MENU_REQUEST_VOICE, sample, 1);
}

/* 0x414584..0x4147b3: region1anim / region2anim with the player's house
   strip, an endless forward loop (CAnimation::SetMode(1) 0x475570). */
static void create_markers(MenuSystem *menu, MenuPage *page, GlobeScreen *globe)
{
    static const char *const NAMES[2] = {"region1anim", "region2anim"};
    for (int i = 0; i < 2; i++) {
        if (!valid_region(globe->offered[i])) continue;
        MenuWidget *marker = menu_add_animation(menu, page, NAMES[i], globe->marker_x[i], globe->marker_y[i],
                                                GLOBE_MARKER_WIDTH, GLOBE_MARKER_HEIGHT, MARKER_IMAGES[globe->house],
                                                GLOBE_MARKER_FPS);
        if (marker == NULL) continue;
        marker->mode = ANIM_LOOP_FORWARD_CYCLE;
        marker->direction = 1;
        marker->frame = 0;
    }
    globe->markers_pending = false;
}

/* The reveal's part of 0x414520 (AnimateGlobe 0x414ad0, then the
   markers). Returns true when a speech wait holds the program. */
static bool run_reveal(MenuSystem *menu, MenuPage *page, GlobeScreen *globe)
{
    GlobeRevealOutput output;
    globe_reveal_step(&globe->reveal, &globe->map, menu->speech_playing, &output);
    if (output.waiting_for_speech) {
        menu->hold = MENU_HOLD_GLOBE_SPEECH;
        return true;
    }
    menu->hold = MENU_HOLD_NONE;
    if (output.speech_group >= 0) request_speech(menu, globe, output.speech_group);
    if (output.input_changed) menu_set_input_enabled(menu, output.input_enabled);
    if (globe->markers_pending && globe->reveal.stage == GLOBE_STAGE_DONE) create_markers(menu, page, globe);
    return false;
}

void globe_update(MenuSystem *menu, MenuPage *page)
{
    GlobeScreen *globe = menu->globe;
    if (globe == NULL) return;
    menu->cursor_id = offered_variant_at(globe, menu->mouse_x, menu->mouse_y) > 0 ? GLOBE_ATTACK_CURSOR : 0;
    run_reveal(menu, page, globe);
}

bool globe_continue_reveal(MenuSystem *menu, MenuPage *page)
{
    GlobeScreen *globe = menu->globe;
    if (globe == NULL || page == NULL) {
        menu->hold = MENU_HOLD_NONE;
        return false;
    }
    return run_reveal(menu, page, globe);
}

void globe_mouse_down(MenuSystem *menu, int x, int y)
{
    GlobeScreen *globe = menu->globe;
    if (globe == NULL) return;
    int variant = offered_variant_at(globe, x, y);
    if (variant == 0) return;
    /* GlobeClick (0x415030): LoadMission 0x45d430 with the stem at +0x02 or
       +0x07 of the record; the mouse offsets g_50c580 / g_50c584 are never
       written, so 0 */
    const CampaignRecord *record = &menu->data->campaign[globe->house * 10 + globe->mission];
    menu_command_load_mission(menu, variant == 1 ? record->stem1 : record->stem2);
}

bool globe_revealing(const MenuSystem *menu)
{
    return menu->globe != NULL && menu->globe->reveal.stage != GLOBE_STAGE_DONE;
}

/* ---- drawing ---- */

/* The dunemap surface: the outlined map, the static pictures (0x414490), then
   the first `revealed` regions of the reveal (0x414b99 / 0x414cca). */
static void draw_dunemap_layer(const GlobeScreen *globe, Framebuffer *target, int revealed)
{
    if (globe->dunemap != NULL) menu_blit_image(target, &SCREEN_CLIP, globe->dunemap, 0, 0, true);
    for (int region = 1; region <= GLOBE_REGIONS; region++) {
        const UiImage *picture = globe->static_picture[region];
        if (picture != NULL) menu_blit_image(target, &SCREEN_CLIP, picture, REGIONS[region - 1].blit_x, REGIONS[region - 1].blit_y, false);
    }
    for (int i = 0; i < revealed; i++) {
        int region = globe->reveal.order[i];
        menu_blit_image(target, &SCREEN_CLIP, globe->final_picture[region], REGIONS[region - 1].blit_x, REGIONS[region - 1].blit_y, false);
    }
}

/* 0x414bb7..0x414bfb: the current region's picture rectangle, clipped to the map. */
static ClipRect current_rect(const GlobeScreen *globe)
{
    int region = globe->reveal.current_region;
    const UiImage *picture = globe->final_picture[region];
    ClipRect rect = {REGIONS[region - 1].blit_x, REGIONS[region - 1].blit_y, 0, 0};
    rect.right = rect.left + (picture != NULL ? picture->width : 0);
    rect.bottom = rect.top + (picture != NULL ? picture->height : 0);
    if (rect.right > SCREEN_WIDTH) rect.right = SCREEN_WIDTH;
    if (rect.bottom > SCREEN_HEIGHT) rect.bottom = SCREEN_HEIGHT;
    return rect;
}

/* 0x414e50 in 5:5:5 (0x414f4a): each channel (from * (32 - level) + to * level) / 32. */
static uint16_t blend15(uint16_t from, uint16_t to, int level)
{
    int keep = GLOBE_FADE_LIMIT - level;
    int red = (((from & 0x7c00) * keep + (to & 0x7c00) * level) >> 5) & 0x7c00;
    int green = (((from & 0x03e0) * keep + (to & 0x03e0) * level) >> 5) & 0x03e0;
    int blue = (((from & 0x001f) * keep + (to & 0x001f) * level) >> 5) & 0x001f;
    return (uint16_t)(red | green | blue);
}

/* A 16-bit colour on the output: the globe is a top-level page, so the
   menus' 16-bit display (0x42a460) always shows it. */
static void put_colour(Framebuffer *buffer, int index, uint16_t colour)
{
    buffer->rgb[index] = colour;
}

static void compose_fade(Framebuffer *buffer, const GlobeScreen *globe, const ClipRect *rect)
{
    for (int y = 0; y < SCREEN_HEIGHT; y++) {
        for (int x = 0; x < SCREEN_WIDTH; x++) {
            int index = y * SCREEN_WIDTH + x;
            bool inside = x >= rect->left && x < rect->right && y >= rect->top && y < rect->bottom;
            uint16_t colour = globe->from_layer->rgb[index];
            if (inside) colour = blend15(colour, globe->to_layer->rgb[index], globe->reveal.shown_counter);
            put_colour(buffer, index, colour);
        }
    }
}

static void prepare_layer(Framebuffer *layer, const Framebuffer *buffer)
{
    layer->true_colour = true;
    memcpy(layer->lut, buffer->lut, sizeof layer->lut);
    memset(layer->rgb, 0, sizeof layer->rgb);
}

/* While the reveal runs the screen is the fade alone: the map fade covers the
   whole surface (0x414dd5 with the page rectangle), widgets included, and
   nothing redraws them until the markers' full redraw (0x414597). */
static void draw_reveal(MenuPage *page, Framebuffer *buffer, const GlobeScreen *globe)
{
    if (globe->from_layer == NULL || globe->to_layer == NULL) return;
    prepare_layer(globe->from_layer, buffer);
    prepare_layer(globe->to_layer, buffer);
    ClipRect rect = SCREEN_CLIP;
    if (globe->reveal.stage == GLOBE_STAGE_MAP_FADE) {
        if (page->has_background) menu_blit_image(globe->from_layer, &SCREEN_CLIP, page->background, 0, 0, true);
        draw_dunemap_layer(globe, globe->to_layer, 0);
    } else {
        draw_dunemap_layer(globe, globe->from_layer, globe->reveal.revealed_count - 1);
        draw_dunemap_layer(globe, globe->to_layer, globe->reveal.revealed_count);
        rect = current_rect(globe);
    }
    compose_fade(buffer, globe, &rect);
}

void globe_draw_map(MenuSystem *menu, MenuPage *page, Framebuffer *buffer)
{
    const GlobeScreen *globe = menu->globe;
    if (globe == NULL) return;
    if (globe->reveal.stage != GLOBE_STAGE_DONE) {
        draw_reveal(page, buffer, globe);
        return;
    }
    /* the page background is the dunemap surface after the reveal (0x414d83) */
    draw_dunemap_layer(globe, buffer, globe->reveal.revealed_count);
}
