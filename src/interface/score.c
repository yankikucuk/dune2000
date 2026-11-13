#include "interface/score.h"

#include "data/file_bytes.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BAR_X 265                /* 0x4273b0 */
#define BAR_HEIGHT 16
#define BAR_WIDTH 100            /* dword 0x4d8e9c */
#define HIGH_SCORE_RECORD 220
#define HOUSE_PICTURE_X 16       /* 0x425d41 */
#define HOUSE_PICTURE_Y 12

static const int WEIGHTS[3] = {150, 100, 50};       /* 0x4d8e84.. */
/* The bars' rows (0x4278f0, 0x427638, 0x4273b0): ours, theirs 20 below. */
static const int ROW_Y[3][2] = {{40, 60}, {100, 120}, {160, 180}};
static const int RANK_THRESHOLDS[12] = {0, 250, 300, 350, 500, 650, 800, 950, 1100, 1200, 1300, 1350};

/* ---- formulas (11.6) ---- */

/* ComputeScore (0x426d80): unsigned 32-bit sums and shares; a sum of 0
   gives both sides 0 for that part. */
void score_targets(const ScoreStats *stats, int our[3], int their[3])
{
    uint32_t sums[3] = {0, 0, 0};
    const ScoreRecord *own = &stats->records[stats->local_side];
    for (int s = 0; s < 8; s++) {
        const ScoreRecord *record = &stats->records[s];
        if (!record->active) continue;
        sums[0] += (uint32_t)record->units_lost;
        sums[1] += (uint32_t)record->buildings_lost;
        sums[2] += (uint32_t)record->spice_harvested;
    }
    uint32_t shares[3] = {sums[0] - (uint32_t)own->units_lost, sums[1] - (uint32_t)own->buildings_lost,
                          (uint32_t)own->spice_harvested};
    for (int i = 0; i < 3; i++) {
        our[i] = sums[i] != 0 ? (int)(shares[i] * (uint32_t)WEIGHTS[i] / sums[i]) : 0;
        their[i] = sums[i] != 0 ? WEIGHTS[i] - our[i] : 0;
    }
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

/* LoadHighScores (0x426ff0): with no file every entry is empty with house
   3 (0x42707d); a file is read over the table, at most 0x44c bytes (a
   shorter one leaves the rest of the zeroed table), and the scratch entry
   is emptied with house 3. */
bool high_scores_load(const char *path, HighScoreTable *table)
{
    memset(table, 0, sizeof *table);
    table->new_slot = -1;
    table->slots[HIGH_SCORE_SLOTS].house = 3;    /* the scratch record (0x427062) */
    FileBytes file;
    if (!file_bytes_read(path, &file)) {
        for (int i = 0; i < HIGH_SCORE_SLOTS; i++) table->slots[i].house = 3;
        return false;
    }
    uint8_t bytes[HIGH_SCORE_RECORD * HIGH_SCORE_SLOTS];
    memset(bytes, 0, sizeof bytes);
    memcpy(bytes, file.bytes, file.size < sizeof bytes ? file.size : sizeof bytes);
    bool ok = true;
    if (ok) {
        for (int i = 0; i < HIGH_SCORE_SLOTS; i++) {
            const uint8_t *r = bytes + i * HIGH_SCORE_RECORD;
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
    for (int i = 0; i < HIGH_SCORE_ROWS; i++) {
        if (!table->slots[i].used || table->slots[i].score < score) {    /* equal scores stay above */
            row = i;
            break;
        }
    }
    if (row < 0) return -1;
    /* 0x4288be: the records from the row on move down one, the fifth into
       the scratch record, which the table shows as a sixth row */
    for (int i = HIGH_SCORE_ROWS - 1; i > row; i--) table->slots[i] = table->slots[i - 1];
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
    MenuWidget *box = menu_find_widget_of_type(page, name, WIDGET_TEXTBOX);   /* FindTextBox 0x4292d0 */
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

/* One header of the table: centred and white; only the title is
   underlined (0x426102, 0x4260e1..0x42652e). */
static void add_header(MenuSystem *menu, MenuPage *page, const char *name, int x, int y, int width, int height,
                       const char *key)
{
    MenuColour white = menu_colour(menu, "White");
    bool underline = strcmp(name, "title") == 0;
    const MenuTextBoxSpec spec = {name, x, y, width, height, MENU_COLOUR_TRANSPARENT, white, MENU_COLOUR_TRANSPARENT, white, key, NULL,
                                  TEXT_CENTRE, underline};
    menu_add_text_box(menu, page, &spec);
}

/* One left-aligned box of a row (0x426633..0x426d40). */
static void add_cell(MenuSystem *menu, MenuPage *page, const char *format, int row, int x, int y, int width,
                     MenuColour colour, const char *text)
{
    char name[32];
    snprintf(name, sizeof name, format, row);
    const MenuTextBoxSpec spec = {name, x, y, width, 0x18, MENU_COLOUR_TRANSPARENT, MENU_COLOUR_TRANSPARENT, MENU_COLOUR_TRANSPARENT, colour, NULL, text,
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
    menu_remove_widget(page, "dune", WIDGET_ANIMATION);    /* FindAnimation 0x429350 */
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
        menu_add_group_box(menu, page, name, 0x57, y + 1, 0x18, 0x18, MENU_COLOUR_TRANSPARENT, MENU_COLOUR_TRANSPARENT,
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
    static const char *const PICTURES[3] = {"at_score", "hk_score", "od_score"};
    static const char *const BAR_COLOURS[3] = {"b", "r", "g"};     /* blue Atreides, red Harkonnen, green Ordos */
    int house = screen->stats.house % 3;
    screen->house_picture = menu_page_image(menu, page, PICTURES[house]);
    /* the enemy's bars (0x42599a): the dword at 0x78e1dc + (house * 10 +
       gMissionNumber) * 0x104, the table starting at 0x78e1e0, is +0x100 of
       the record before, so with gMissionNumber already advanced by the win
       it is the mission just played; an enemy outside 0..2 is the fatal
       "Enemy house not valid", the port loads no enemy bars */
    int record_index = house * 10 + menu_get_int(menu, "gMissionNumber") - 1;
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
    high_scores_load(path, &screen->table);      /* 0x425940 */
    show_number(page, "ourScore", 0);
    show_number(page, "theirScore", 0);
}

/* The page closes (0x425d70): the table with the name typed into the new
   row goes back to GameSave/hs.dat (0x4270e0). */
void score_close(MenuSystem *menu)
{
    ScoreScreen *screen = menu->score;
    if (screen != NULL && screen->table_built && screen->table.new_slot >= 0) {
        char variable[24];
        snprintf(variable, sizeof variable, "gHighScore%d", screen->table.new_slot);
        const char *name = menu_get_string(menu, variable);
        if (name != NULL) snprintf(screen->table.slots[screen->table.new_slot].name, HIGH_SCORE_NAME, "%s", name);
    }
    if (screen != NULL && screen->stats.campaign) {
        char path[1100];
        snprintf(path, sizeof path, "%s/hs.dat", menu->save_directory);
        high_scores_save(path, &screen->table);
    }
    free(screen);
    menu->score = NULL;
}

bool score_finish_count(MenuSystem *menu)
{
    ScoreScreen *screen = menu->score;
    if (screen == NULL || screen->count_done) return false;
    screen->count_done = true;          /* byte 0x50ede0 */
    screen->finish_requested = true;    /* byte 0x50ede4 */
    return true;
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

/* One call of 0x427140: units, then buildings, then spice, each pair
   one point nearer its target with the tick sound, two seconds of pause
   after a phase. Returns whether the count still runs. */
static bool count_step(MenuSystem *menu, ScoreScreen *screen, MenuPage *page)
{
    if (screen->paused && menu->now_ms - screen->pause_start_ms < SCORE_PAUSE_MS) return true;
    screen->paused = false;
    screen->pause_start_ms = menu->now_ms;
    int phase = 0;
    while (phase < 3 && screen->our_shown[phase] == screen->our_target[phase] &&
           screen->their_shown[phase] == screen->their_target[phase]) {
        phase++;
    }
    if (phase == 3) {
        screen->count_done = true;      /* 0x427291 */
        return false;
    }
    /* PlaySpeech(FindSampleId("S_SCORETICK"), 0, 0, 0) (0x4272b5,
       0x42753e, 0x4277f7): a non-urgent voice, dropped while a ring holds one */
    menu_request(menu, MENU_REQUEST_VOICE, "S_SCORETICK", 0);
    if (screen->our_shown[phase] != screen->our_target[phase]) screen->our_shown[phase]++;
    if (screen->their_shown[phase] != screen->their_target[phase]) screen->their_shown[phase]++;
    /* the units and buildings phases end with a pause (0x427a8e), the spice phase does not */
    if (phase < 2 && screen->our_shown[phase] == screen->our_target[phase] &&
        screen->their_shown[phase] == screen->their_target[phase]) {
        screen->paused = true;
        screen->pause_start_ms = menu->now_ms;
    }
    refresh_boxes(screen, page);
    return true;
}

/* The count waits out a phase pause that has not lasted two seconds yet
   (the test at the top of 0x427140). */
static bool pause_running(const MenuSystem *menu, const ScoreScreen *screen)
{
    return screen->paused && menu->now_ms - screen->pause_start_ms < SCORE_PAUSE_MS;
}

/* The loop of 0x427ce1..0x427cfd: ScoreTally until it reports the end.
   A phase pause makes the original spin in it until two seconds have
   passed, drawing nothing and reading no input; that is a hold of the
   whole program (MENU_HOLD_SCORE_PAUSE), continued by
   score_continue_finish. Returns true while held. */
static bool run_finish(MenuSystem *menu, ScoreScreen *screen, MenuPage *page)
{
    while (count_step(menu, screen, page)) {
        if (pause_running(menu, screen)) {
            menu->hold = MENU_HOLD_SCORE_PAUSE;
            return true;
        }
    }
    menu->hold = MENU_HOLD_NONE;
    return false;
}

/* 0x427c70: every pair one short of its target, then counted to the end,
   pauses included: each of the units and buildings phases ends with its
   two-second pause again, and a pause already running is waited out. */
static void finish_count(MenuSystem *menu, ScoreScreen *screen, MenuPage *page)
{
    for (int i = 0; i < 3; i++) {
        if (screen->our_target[i] > 0) screen->our_shown[i] = screen->our_target[i] - 1;
        if (screen->their_target[i] > 0) screen->their_shown[i] = screen->their_target[i] - 1;
    }
    run_finish(menu, screen, page);
}

bool score_continue_finish(MenuSystem *menu, MenuPage *page)
{
    ScoreScreen *screen = menu->score;
    if (screen == NULL || page == NULL) {
        menu->hold = MENU_HOLD_NONE;
        return false;
    }
    return run_finish(menu, screen, page);
}

static void add_table_text(MenuSystem *menu, MenuPage *page, const char *name, int x, int y, int width,
                           const char *text, MenuTextAlign align)
{
    const MenuTextBoxSpec spec = {name, x, y, width, 0xf, MENU_COLOUR_TRANSPARENT, MENU_COLOUR_TRANSPARENT, MENU_COLOUR_TRANSPARENT,
                                  menu_colour(menu, "White"), NULL, text, align, false};
    menu_add_text_box(menu, page, &spec);
}

static const char *text_of(MenuSystem *menu, const char *key)
{
    return menu_text(menu, menu_text_id(menu, key));
}

/* One row of the table (0x428996..0x429256): the new row's name is an
   edit box whose Enter stores it in gHighScore<n> and leaves the page. */
static void add_table_row(MenuSystem *menu, MenuPage *page, const HighScoreTable *table, int row, int y)
{
    const HighScore *slot = &table->slots[row];
    char name[24], text[32];
    snprintf(name, sizeof name, "name%d", row);
    if (row == table->new_slot) {
        MenuWidget *edit = menu_add_edit_box(menu, page, name, 0x6e, y, 0x64, 0xf, MENU_COLOUR_TRANSPARENT, MENU_COLOUR_TRANSPARENT,
                                             menu_colour(menu, "White"), true);
        if (edit != NULL) {
            menu_widget_set_text(edit, slot->name);
            char command[48];
            snprintf(command, sizeof command, "SetFromUIStringSpecial gHighScore%d", row);
            menu_widget_add_command(edit, command);
            menu_widget_add_command(edit, "BackMenu");
        }
    } else {
        add_table_text(menu, page, name, 0x6e, y, 0x64, slot->name, TEXT_LEFT);
    }
    char rank_key[16];
    snprintf(rank_key, sizeof rank_key, "Rank%d", slot->rank >= 0 && slot->rank <= 10 ? slot->rank + 1 : 12);
    snprintf(name, sizeof name, "rank%d", row);
    add_table_text(menu, page, name, 0xd2, y, 0x82, slot->rank >= 0 && slot->rank <= 11 ? text_of(menu, rank_key) : "Error",
                   TEXT_LEFT);
    static const char *const HOUSES[3] = {"Atreides", "Harkonnen", "Ordos"};
    snprintf(name, sizeof name, "house%d", row);
    add_table_text(menu, page, name, 0x172, y, 0x50, slot->house >= 0 && slot->house < 3 ? text_of(menu, HOUSES[slot->house]) : "Error",
                   TEXT_LEFT);
    snprintf(name, sizeof name, "mission%d", row);
    snprintf(text, sizeof text, "%d", slot->mission);
    add_table_text(menu, page, name, 0x1c2, y, 0x28, text, TEXT_LEFT);
    snprintf(name, sizeof name, "score%d", row);
    snprintf(text, sizeof text, "%d", slot->score);
    add_table_text(menu, page, name, 0x1f4, y, 0x3c, text, TEXT_LEFT);
}

/* 0x427da0, once the count has ended: the new score goes into the table
   and the table is built from widgets. */
static void build_table(MenuSystem *menu, ScoreScreen *screen, MenuPage *page)
{
    screen->table_built = true;         /* byte 0x50eddc */
    int side = menu_get_int(menu, "gSideId");
    int house = side >= 0 && side < 3 ? side : 3;
    int mission = menu_get_int(menu, "gMissionNumber") - 1;
    if (mission == 0) mission = 1;      /* 0x428954 */
    int rank = score_rank(screen->our_score);
    int row = high_scores_insert(&screen->table, "", house, mission, screen->our_score, rank > 11 ? 11 : rank);
    if (row >= 0) {
        char variable[24];
        snprintf(variable, sizeof variable, "gHighScore%d", row);
        menu_set_string(menu, variable, "");
    }
    MenuColour none = MENU_COLOUR_TRANSPARENT;
    menu_add_group_box(menu, page, "hs_border", 0x5a, 0xe9, 0xa, 0xa, none, none, "hs_table");
    add_table_text(menu, page, "high_scores", 0x5a, 0xdc, 0x19a, text_of(menu, "SS_HighScore"), TEXT_CENTRE);
    add_table_text(menu, page, "name", 0x6e, 0xeb, 0x64, text_of(menu, "SS_Name"), TEXT_LEFT);
    add_table_text(menu, page, "rank", 0xd2, 0xeb, 0xa0, text_of(menu, "SS_Rating"), TEXT_LEFT);
    add_table_text(menu, page, "house", 0x172, 0xeb, 0x50, text_of(menu, "SS_House"), TEXT_LEFT);
    add_table_text(menu, page, "mission", 0x1c2, 0xeb, 0x28, text_of(menu, "SS_Mission"), TEXT_LEFT);
    add_table_text(menu, page, "score", 0x1f4, 0xeb, 0x3c, text_of(menu, "SS_Score"), TEXT_LEFT);
    static const char *const NUMBERS[HIGH_SCORE_ROWS] = {"1", "2", "3", "4", "5", "6"};
    for (int i = 0; i < HIGH_SCORE_ROWS; i++) {
        char name[16];
        snprintf(name, sizeof name, "slot%d", i + 1);
        add_table_text(menu, page, name, 0x5a, 0xfa + 0xf * i, 0x14, NUMBERS[i], TEXT_LEFT);
    }
    for (int i = 0; i < HIGH_SCORE_ROWS; i++) {
        if (screen->table.slots[i].used) add_table_row(menu, page, &screen->table, i, 0xfa + 0xf * i);
    }
}

/* Every frame of the score page (0x426f90): a requested finish counts to
   the end within this update (holding the program through the phase
   pauses), else one count step; when the count is over the high score
   table is built once. */
void score_update(MenuSystem *menu, MenuPage *page, const InputState *input)
{
    (void)input;
    ScoreScreen *screen = menu->score;
    if (screen == NULL) return;
    if (screen->count_done && screen->finish_requested) {
        finish_count(menu, screen, page);
        screen->finish_requested = false;
        return;
    }
    if (!count_step(menu, screen, page) && !screen->table_built) build_table(menu, screen, page);
}

static void draw_bar(Framebuffer *buffer, const UiImage *image, int x, int y, int width)
{
    if (width <= 0 || image == NULL) return;
    ClipRect bar_clip = {x, y, x + width, y + BAR_HEIGHT};
    menu_blit_image(buffer, &bar_clip, image, x, y, false);
}

/* The parts CreateScore and the count draw on the page: the house picture
   (0x425d52) and the bars, as long as their counted share (0x427406). */
void score_draw(MenuSystem *menu, MenuPage *page, Framebuffer *buffer)
{
    static const ClipRect clip = {0, 0, SCREEN_WIDTH, SCREEN_HEIGHT};
    (void)page;
    ScoreScreen *screen = menu->score;
    if (screen == NULL) return;
    if (screen->house_picture != NULL) {
        menu_blit_image(buffer, &clip, screen->house_picture, HOUSE_PICTURE_X, HOUSE_PICTURE_Y, false);
    }
    for (int i = 0; i < 3; i++) {
        draw_bar(buffer, screen->our_bar[i], BAR_X, ROW_Y[i][0], screen->our_shown[i] * BAR_WIDTH / WEIGHTS[i]);
        draw_bar(buffer, screen->their_bar[i], BAR_X, ROW_Y[i][1], screen->their_shown[i] * BAR_WIDTH / WEIGHTS[i]);
    }
}
