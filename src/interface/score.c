#include "interface/score.h"

#include "data/file_bytes.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SCORE_PAUSE_MS 2000
#define SCORE_TICK_MS 40
#define BAR_X 265
#define HIGH_SCORE_RECORD 220

static const int WEIGHTS[3] = {150, 100, 50};       /* 0x4d8e84.. */
static const int ROW_Y[3][2] = {{38, 58}, {98, 118}, {158, 178}};
static const int RANK_THRESHOLDS[12] = {0, 250, 300, 350, 500, 650, 800, 950, 1100, 1200, 1300, 1350};

/* ---- formulas (11.6) ---- */

void score_targets(const ScoreStats *stats, int our[3], int their[3])
{
    long units = 0, buildings = 0, spice = 0;
    const ScoreRecord *own = &stats->records[stats->local_side];
    for (int s = 0; s < 8; s++) {
        const ScoreRecord *record = &stats->records[s];
        if (!record->active) continue;
        units += record->units_lost;
        buildings += record->buildings_lost;
        spice += record->spice_harvested;
    }
    our[0] = units > 0 ? (int)(150 * (units - own->units_lost) / units) : 0;
    our[1] = buildings > 0 ? (int)(100 * (buildings - own->buildings_lost) / buildings) : 0;
    our[2] = spice > 0 ? (int)(50 * own->spice_harvested / spice) : 0;
    for (int i = 0; i < 3; i++) their[i] = WEIGHTS[i] - our[i];
}

void score_totals(const ScoreStats *stats, const int our[3], const int their[3], int *our_score, int *their_score)
{
    double m = stats->multiplier > 0 ? stats->multiplier : 1.0;
    int divisor = stats->lost ? 2 : 1;
    int theirs = 0, ours = 0;
    for (int i = 0; i < 3; i++) {
        theirs += (int)(their[i] * m);
        ours += (int)(our[i] * m) / divisor;
    }
    *their_score = theirs;
    *our_score = ours / divisor;
}

int score_rank(int score)
{
    int rank = 0;
    for (int i = 1; i < 12; i++) if (score >= RANK_THRESHOLDS[i]) rank = i;
    return rank;
}

/* ---- hs.dat ---- */

bool high_scores_load(const char *path, HighScoreTable *table)
{
    memset(table, 0, sizeof *table);
    table->new_slot = -1;
    FileBytes file;
    if (!file_bytes_read(path, &file)) return false;
    bool ok = file.size >= HIGH_SCORE_RECORD * HIGH_SCORE_SLOTS;
    if (ok) {
        for (int i = 0; i < HIGH_SCORE_SLOTS; i++) {
            const uint8_t *r = file.bytes + i * HIGH_SCORE_RECORD;
            HighScore *slot = &table->slots[i];
            slot->used = r[0];
            memcpy(&slot->rank, r + 4, 4);
            memcpy(slot->name, r + 8, HIGH_SCORE_NAME);
            slot->name[HIGH_SCORE_NAME - 1] = 0;
            memcpy(&slot->house, r + 0xd0, 4);
            slot->mission = r[0xd4];
            memcpy(&slot->score, r + 0xd8, 4);
        }
    }
    file_bytes_free(&file);
    return ok;
}

bool high_scores_save(const char *path, const HighScoreTable *table)
{
    uint8_t bytes[HIGH_SCORE_RECORD * HIGH_SCORE_SLOTS];
    memset(bytes, 0, sizeof bytes);
    for (int i = 0; i < HIGH_SCORE_SLOTS; i++) {
        uint8_t *r = bytes + i * HIGH_SCORE_RECORD;
        const HighScore *slot = &table->slots[i];
        r[0] = slot->used;
        memcpy(r + 4, &slot->rank, 4);
        memcpy(r + 8, slot->name, HIGH_SCORE_NAME);
        memcpy(r + 0xd0, &slot->house, 4);
        r[0xd4] = slot->mission;
        memcpy(r + 0xd8, &slot->score, 4);
    }
    FILE *stream = fopen(path, "wb");
    if (stream == NULL) return false;
    bool ok = fwrite(bytes, 1, sizeof bytes, stream) == sizeof bytes;
    fclose(stream);
    return ok;
}

int high_scores_insert(HighScoreTable *table, const char *name, int house, int mission, int score, int rank)
{
    int row = -1;
    for (int i = 0; i < HIGH_SCORE_SLOTS; i++) {
        if (!table->slots[i].used || table->slots[i].score < score) {    /* equal scores stay above */
            row = i;
            break;
        }
    }
    if (row < 0) return -1;
    for (int i = HIGH_SCORE_SLOTS - 1; i > row; i--) table->slots[i] = table->slots[i - 1];
    HighScore *slot = &table->slots[row];
    memset(slot, 0, sizeof *slot);
    slot->used = 1;
    snprintf(slot->name, sizeof slot->name, "%s", name);
    slot->house = house;
    slot->mission = (uint8_t)mission;
    slot->score = score;
    slot->rank = rank;
    table->new_slot = row;
    return row;
}

/* ---- the page ---- */

static ScoreStats PENDING_STATS;
static bool PENDING_VALID;

void score_prepare(MenuSystem *menu, const ScoreStats *stats)
{
    (void)menu;
    PENDING_STATS = *stats;
    PENDING_VALID = true;
}

static void show_number(MenuPage *page, const char *name, int value)
{
    MenuWidget *box = menu_find_widget(page, name);
    if (box == NULL) return;
    char text[16];
    snprintf(text, sizeof text, "%d", value);
    menu_widget_set_text(box, text);
}

void score_open(MenuSystem *menu, MenuPage *page)
{
    score_close(menu);
    ScoreScreen *screen = calloc(1, sizeof *screen);
    if (screen == NULL) return;
    menu->score = screen;
    if (PENDING_VALID) screen->stats = PENDING_STATS;
    PENDING_VALID = false;
    score_targets(&screen->stats, screen->our_target, screen->their_target);
    score_totals(&screen->stats, screen->our_target, screen->their_target, &screen->our_score, &screen->their_score);
    screen->rank = score_rank(screen->our_score);
    screen->last_tick_ms = menu->now_ms;
    static const char *const PICTURES[3] = {"at_score", "hk_score", "od_score"};
    static const char *const BAR_COLOURS[3] = {"b", "r", "g"};     /* blue Atreides, red Harkonnen, green Ordos */
    int house = screen->stats.house % 3;
    screen->house_picture = menu_page_image(menu, page, PICTURES[house]);
    int enemy = 0;
    for (int s = 0; s < 8; s++) {
        const ScoreRecord *record = &screen->stats.records[s];
        if (record->active && s != screen->stats.local_side && record->relation != 0) enemy = record->house % 3;
    }
    static const char *const PREFIX[3] = {"u1_", "b1_", "s1_"};
    for (int i = 0; i < 3; i++) {
        char name[32];
        snprintf(name, sizeof name, "%s%s", PREFIX[i], BAR_COLOURS[house]);
        screen->our_bar[i] = menu_page_image(menu, page, name);
        snprintf(name, sizeof name, "%s%s", PREFIX[i], BAR_COLOURS[enemy]);
        screen->their_bar[i] = menu_page_image(menu, page, name);
    }
    char path[1100];
    snprintf(path, sizeof path, "%s/hs.dat", menu->save_directory);
    high_scores_load(path, &screen->table);
    if (screen->stats.campaign && !screen->saved) {
        high_scores_insert(&screen->table, menu->player_name, house, screen->stats.mission_number, screen->our_score, screen->rank);
        high_scores_save(path, &screen->table);
        screen->saved = true;
    }
    show_number(page, "ourScore", 0);
    show_number(page, "theirScore", 0);
}

void score_close(MenuSystem *menu)
{
    free(menu->score);
    menu->score = NULL;
}

static void refresh_boxes(ScoreScreen *screen, MenuPage *page)
{
    static const char *const OUR[3] = {"ourUnitCasualty", "ourBuildingCasualty", "ourSpiceHarvested"};
    static const char *const THEIR[3] = {"theirUnitCasualty", "theirBuildingCasualty", "theirSpiceHarvested"};
    double m = screen->stats.multiplier > 0 ? screen->stats.multiplier : 1.0;
    int divisor = screen->stats.lost ? 2 : 1;
    int ours = 0, theirs = 0;
    for (int i = 0; i < 3; i++) {
        int our_value = (int)(screen->our_shown[i] * m) / divisor;
        int their_value = (int)(screen->their_shown[i] * m);
        show_number(page, OUR[i], our_value);
        show_number(page, THEIR[i], their_value);
        ours += our_value;
        theirs += their_value;
    }
    show_number(page, "ourScore", ours / divisor);
    show_number(page, "theirScore", theirs);
}

/* 0x427140: one point per call per pair, two seconds between the phases, a click finishes at once. */
void score_update(MenuSystem *menu, MenuPage *page, const InputState *input)
{
    ScoreScreen *screen = menu->score;
    if (screen == NULL || screen->phase >= 3) return;
    if (input->left_pressed) {
        for (int i = 0; i < 3; i++) {
            screen->our_shown[i] = screen->our_target[i];
            screen->their_shown[i] = screen->their_target[i];
        }
        screen->phase = 3;
        refresh_boxes(screen, page);
        return;
    }
    if (menu->now_ms < screen->pause_until_ms) return;
    if (menu->now_ms - screen->last_tick_ms < SCORE_TICK_MS) return;
    screen->last_tick_ms = menu->now_ms;
    int i = screen->phase;
    bool moved = false;
    if (screen->our_shown[i] < screen->our_target[i]) { screen->our_shown[i]++; moved = true; }
    if (screen->their_shown[i] < screen->their_target[i]) { screen->their_shown[i]++; moved = true; }
    if (moved) {
        menu_request(menu, MENU_REQUEST_SAMPLE, "S_SCORETICK", 0);
    } else {
        screen->phase++;
        screen->pause_until_ms = menu->now_ms + SCORE_PAUSE_MS;
    }
    refresh_boxes(screen, page);
}

static void draw_bar(Framebuffer *buffer, const UiImage *image, int x, int y, int width, MenuColour fallback)
{
    static const ClipRect clip = {0, 0, SCREEN_WIDTH, SCREEN_HEIGHT};
    if (width <= 0) return;
    if (image != NULL) {
        int w = width < image->width ? width : image->width;
        for (int row = 0; row < image->height; row++) {
            framebuffer_blit_transparent(buffer, &clip, x, y + row, image->pixels + (size_t)row * (size_t)image->width, w, 1);
        }
    } else if (fallback != COLOUR_NONE) {
        framebuffer_fill(buffer, &clip, x, y, width, 10, (uint8_t)fallback);
    }
}

void score_draw(MenuSystem *menu, MenuPage *page, Framebuffer *buffer)
{
    static const ClipRect clip = {0, 0, SCREEN_WIDTH, SCREEN_HEIGHT};
    ScoreScreen *screen = menu->score;
    if (screen == NULL) return;
    if (screen->house_picture != NULL) {
        framebuffer_blit_transparent(buffer, &clip, 20, 40, screen->house_picture->pixels,
                                     screen->house_picture->width, screen->house_picture->height);
    }
    MenuColour red = menu_colour(menu, "Red");
    for (int i = 0; i < 3; i++) {
        draw_bar(buffer, screen->our_bar[i], BAR_X, ROW_Y[i][0], screen->our_shown[i] * 100 / WEIGHTS[i], red);
        draw_bar(buffer, screen->their_bar[i], BAR_X, ROW_Y[i][1], screen->their_shown[i] * 100 / WEIGHTS[i], red);
    }
    /* the rank and the high score table, built in code by 0x427da0 (positions are the port's own) */
    MenuColour text = menu_colour(menu, "JHighLightText");
    MenuColour normal = menu_colour(menu, "JNormalText");
    char rank_key[16], line[256];
    snprintf(rank_key, sizeof rank_key, "Rank%d", screen->rank + 1);
    snprintf(line, sizeof line, "%s", menu_text(menu, menu_text_id(menu, rank_key)));
    menu_draw_text_in_box(menu, buffer, 180, 205, 300, 16, line, text, TEXT_LEFT, true, text);
    static const char *const HOUSES[4] = {"Atreides", "Harkonnen", "Ordos", "Other"};
    int y = 228;
    for (int i = 0; i < HIGH_SCORE_SLOTS; i++) {
        const HighScore *slot = &screen->table.slots[i];
        if (!slot->used) continue;
        char rank_name[16];
        snprintf(rank_name, sizeof rank_name, "Rank%d", slot->rank + 1);
        snprintf(line, sizeof line, "%d. %-14.14s %-18.18s %-10s %d  %d", i + 1, slot->name,
                 menu_text(menu, menu_text_id(menu, rank_name)), HOUSES[slot->house >= 0 && slot->house < 4 ? slot->house : 3],
                 slot->mission, slot->score);
        menu_draw_text_in_box(menu, buffer, 100, y, 460, 16, line, i == screen->table.new_slot ? text : normal,
                              TEXT_LEFT, false, COLOUR_NONE);
        y += 18;
    }
    (void)page;
}
