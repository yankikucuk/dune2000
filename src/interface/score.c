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

/* ---- the practice / multiplayer score table (0x4258f0, 0x425dc0) ---- */

/* The records shown (0x425e09): a computer player, or the player in a
   practice game. Network players are not modelled. */
static bool practice_record_shown(const ScoreStats *stats, int index)
{
    const ScoreRecord *record = &stats->records[index];
    return record->computer || index == stats->local_side;
}

int score_practice_order(const ScoreStats *stats, uint8_t order[8])
{
    int count = 0;
    for (int i = 0; i < 8; i++) count += practice_record_shown(stats, i);
    for (int i = 0; i < count; i++) order[i] = (uint8_t)i;
    /* 0x426088: each slot takes the highest place of the slots from it on,
       swapping as it goes; the order values are record indexes 0..count-1
       whichever sides were counted (kept as in the original) */
    for (int i = 0; i < count; i++) {
        for (int j = i; j < count; j++) {
            if (stats->records[order[i]].place < stats->records[order[j]].place) {
                uint8_t swap = order[i];
                order[i] = order[j];
                order[j] = swap;
            }
        }
    }
    return count;
}

/* One header of the table: centred, underlined, white (0x4260e1..0x42652e). */
static void add_header(MenuSystem *menu, MenuPage *page, const char *name, int x, int y, int width, int height,
                       const char *key)
{
    MenuColour white = menu_colour(menu, "White");
    const MenuTextBoxSpec spec = {name, x, y, width, height, COLOUR_NONE, white, COLOUR_NONE, white, key, NULL,
                                  TEXT_CENTRE, true};
    menu_add_text_box(menu, page, &spec);
}

/* One left-aligned box of a row (0x426633..0x426d40). */
static void add_cell(MenuSystem *menu, MenuPage *page, const char *format, int row, int x, int y, int width,
                     MenuColour colour, const char *text)
{
    char name[32];
    snprintf(name, sizeof name, format, row);
    const MenuTextBoxSpec spec = {name, x, y, width, 0x18, COLOUR_NONE, COLOUR_NONE, COLOUR_NONE, colour, NULL, text,
                                  TEXT_LEFT, false};
    menu_add_text_box(menu, page, &spec);
}

static void add_number_cell(MenuSystem *menu, MenuPage *page, const char *format, int row, int x, int y, int width,
                            MenuColour colour, int32_t value)
{
    char text[16];
    snprintf(text, sizeof text, "%d", value);
    add_cell(menu, page, format, row, x, y, width, colour, text);
}

/* The name shown in a row (0x4266ea..0x42682f): "Computer" for a computer
   player, the player's name for record 0 of a practice game. */
static const char *practice_row_name(MenuSystem *menu, const ScoreStats *stats, int index)
{
    if (stats->records[index].computer) return menu_text(menu, menu_text_id(menu, "UI_Computer"));
    if (index == 0) return menu->player_name;
    return "";
}

static void open_practice_score(MenuSystem *menu, MenuPage *page, const ScoreStats *stats)
{
    menu_set_background(menu, page, "scoreMP");
    menu_remove_widget(page, "dune");
    bool practice = menu_get_int(menu, "gGameType") == GAME_TYPE_SKIRMISH;
    add_header(menu, page, "title", 0x14, 0x14, 0x258, 0x19, practice ? "TitlePracticeScore" : "TitleMultiScore");
    add_header(menu, page, "names", 0x57, 0x35, 0x96, 0x18, "PlayerNames");
    add_header(menu, page, "casualties", 0xeb, 0x35, 0x85, 0x18, "Casualties");
    add_header(menu, page, "buildings", 0x170, 0x35, 0x7c, 0x18, "Buildings");
    add_header(menu, page, "spice", 0x1ec, 0x35, 0x3b, 0x18, "Spice");
    add_header(menu, page, "unit_dest", 0xeb, 0x4d, 0x45, 0x18, "Inflicted");
    add_header(menu, page, "unit_cas", 0x130, 0x4d, 0x40, 0x18, "Received");
    add_header(menu, page, "build_cas", 0x170, 0x4d, 0x3c, 0x18, "Lost");
    add_header(menu, page, "build_dest", 0x1ac, 0x4d, 0x40, 0x18, "Destroyed");
    add_header(menu, page, "harvested", 0x1ec, 0x4d, 0x3a, 0x18, "Harvested");
    MenuColour grey = menu_colour(menu, "LGrey");
    uint8_t order[8];
    int count = score_practice_order(stats, order);
    static const char *const ICONS[3] = {"mp_at", "mp_hk", "mp_or"};
    for (int row = 0, y = 0x65; row < count; row++, y += 0x18) {
        const ScoreRecord *record = &stats->records[order[row]];
        char key[24], name[24];
        snprintf(key, sizeof key, "NetColour%d", record->colour);
        snprintf(name, sizeof name, "icon%d", row);
        menu_add_group_box(menu, page, name, 0x57, y + 1, 0x18, 0x18, COLOUR_NONE, COLOUR_NONE,
                           record->house < 3 ? ICONS[record->house] : NULL);
        add_cell(menu, page, "name%d", row, 0x71, y, 0x7c, menu_colour(menu, key), practice_row_name(menu, stats, order[row]));
        add_number_cell(menu, page, "unitdest%d", row, 0xeb, y, 0x45, grey, record->units_destroyed);
        add_number_cell(menu, page, "unitcas%d", row, 0x130, y, 0x40, grey, record->units_lost);
        add_number_cell(menu, page, "buildcas%d", row, 0x170, y, 0x3c, grey, record->buildings_lost);
        add_number_cell(menu, page, "builddest%d", row, 0x1ac, y, 0x40, grey, record->buildings_destroyed);
        add_number_cell(menu, page, "spice%d", row, 0x1ec, y, 0x3a, grey, record->spice_harvested);
    }
}

void score_open(MenuSystem *menu, MenuPage *page)
{
    score_close(menu);
    if (menu_get_int(menu, "gGameType") != GAME_TYPE_CAMPAIGN) {
        /* the CInterface constructor (0x41e2a8) builds the table instead of CreateScore */
        if (PENDING_VALID) open_practice_score(menu, page, &PENDING_STATS);
        PENDING_VALID = false;
        return;
    }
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
    /* the enemy's bars (0x42597d): the campaign record of the player's house
       and gMissionNumber, which the win has already advanced, so the record
       of the next mission names the enemy; an index past the table or an
       enemy outside 0..2 loads no enemy bars ("Enemy house not valid") */
    int record_index = house * 10 + menu_get_int(menu, "gMissionNumber");
    int enemy = record_index >= 0 && record_index < 30 ? menu->data->campaign[record_index].enemy_house : -1;
    static const char *const OUR_PREFIX[3] = {"u1_", "b1_", "s1_"};
    static const char *const THEIR_PREFIX[3] = {"u2_", "b2_", "s2_"};
    for (int i = 0; i < 3; i++) {
        char name[32];
        snprintf(name, sizeof name, "%s%s", OUR_PREFIX[i], BAR_COLOURS[house]);
        screen->our_bar[i] = menu_page_image(menu, page, name);
        if (enemy < 0 || enemy > 2) continue;
        snprintf(name, sizeof name, "%s%s", THEIR_PREFIX[i], BAR_COLOURS[enemy]);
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
        ClipRect bar_clip = {x, y, x + w, y + image->height};
        (void)clip;
        menu_blit_image(buffer, &bar_clip, image, x, y, false);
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
        menu_blit_image(buffer, &clip, screen->house_picture, 20, 40, false);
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
