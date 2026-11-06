/* The widget engine on synthetic scripts and tables: parsing of the text
   and binary script forms, widget building, events, navigation, the
   variable commands, the score formulas, hs.dat and the globe regions. */
#include "interface/globe.h"
#include "interface/menu.h"
#include "interface/menu_commands.h"
#include "interface/score.h"
#include "test_support.h"

#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>

#define TEST_ROOT "test_menu_data"

/* ---- synthetic tables ---- */

static void put_u16(uint8_t **p, unsigned value) { (*p)[0] = (uint8_t)value; (*p)[1] = (uint8_t)(value >> 8); *p += 2; }
static void put_u32(uint8_t **p, unsigned value) { for (int i = 0; i < 4; i++) *(*p)++ = (uint8_t)(value >> (8 * i)); }
static void put_string(uint8_t **p, const char *s) { size_t n = strlen(s) + 1; put_u16(p, (unsigned)n); memcpy(*p, s, n); *p += n; }

static void build_strings(UibTable *table, const char *const pairs[][2], int count)
{
    uint8_t bytes[4096], *p = bytes;
    put_u32(&p, (unsigned)count);
    for (int i = 0; i < count; i++) { put_string(&p, pairs[i][0]); put_string(&p, pairs[i][1]); }
    EXPECT(uib_parse(bytes, (size_t)(p - bytes), UIB_STRINGS, table));
}

static void build_menus(UibTable *table, const char *const pairs[][2], int count)
{
    uint8_t bytes[4096], *p = bytes;
    put_u32(&p, (unsigned)count);
    for (int i = 0; i < count; i++) { put_string(&p, pairs[i][0]); put_string(&p, pairs[i][1]); put_u32(&p, 3); put_u32(&p, 1); }
    EXPECT(uib_parse(bytes, (size_t)(p - bytes), UIB_MENUS, table));
}

static void build_colours(UibTable *table)
{
    static const struct { const char *name; uint8_t b, g, r; } colours[] = {
        {"Transparent", 0, 0, 0}, {"Red", 16, 0, 90}, {"White", 255, 255, 255}, {"Black", 0, 0, 0}, {"Yellow", 0, 99, 222},
    };
    uint8_t bytes[1024], *p = bytes;
    put_u32(&p, 5);
    for (int i = 0; i < 5; i++) { put_string(&p, colours[i].name); *p++ = colours[i].b; *p++ = colours[i].g; *p++ = colours[i].r; *p++ = 0; }
    EXPECT(uib_parse(bytes, (size_t)(p - bytes), UIB_COLOURS, table));
}

static void write_file(const char *path, const char *text)
{
    FILE *stream = fopen(path, "wb");
    EXPECT(stream != NULL);
    fputs(text, stream);
    fclose(stream);
}

static const char *const PAGE_ONE =
    "BACKGROUND NONE\n"
    "END_BACKGROUND\n"
    "GROUPBOX gb\n"
    "100 100\n"
    "200 150\n"
    "Black\n"
    "Red\n"
    "NONE\n"
    "END_GROUPBOX\n"
    "TEXTBOX_UL title\n"
    "110, 110\n"
    "180, 15\n"
    "Transparent\t// background\n"
    "Red\n"
    "Black\n"
    "Yellow\n"
    "TitleOne\n"
    "END_TEXTBOX\n"
    "20, 100          // a stray block without its header: skipped\n"
    "140, 20\n"
    "END_BUTTON\n"
    "BUTTON go 0\n"
    "120, 140\n"
    "80, 20\n"
    "Go\t\t\t// button text\n"
    "Red\n"
    "Black\n"
    "Red\n"
    "Black\n"
    "White\n"
    "Yellow\n"
    "NONE\n"
    "NONE\n"
    "SetValueECTo gGameType GameTypeSkirmish\n"
    "CheckIfValueU2 gDifficultyLevel 1\n"
    "SetValueU1To gMissionNumber 5\n"
    "JumpToMenu TWO\n"
    "END_BUTTON\n"
    "BUTTON blocked 0\n"
    "120, 170\n"
    "80, 20\n"
    "NoText\n"
    "Red\nBlack\nRed\nBlack\nWhite\nYellow\nNONE\nNONE\n"
    "CheckIfValueU2 gDifficultyLevel 7\n"
    "SetValueU1To gMissionNumber 9\n"
    "END_BUTTON\n"
    "CHECKBOX easy\n"
    "120, 200\n"
    "20, 15\n"
    "White\nRed\nBlack\nNONE\nNONE\n"
    "SetValueU2To gDifficultyLevel 0\n"
    "CheckIfValueU2Init gDifficultyLevel 0\n"
    "UnCheck hard\n"
    "END_CHECKBOX\n"
    "CHECKBOX hard\n"
    "150, 200\n"
    "20, 15\n"
    "White\nRed\nBlack\nNONE\nNONE\n"
    "SetValueU2To gDifficultyLevel 2\n"
    "CheckIfValueU2Init gDifficultyLevel 2\n"
    "UnCheck easy\n"
    "END_CHECKBOX\n"
    "VALUEBAR_NOVAL speed\n"
    "120, 220\n"
    "100, 10\n"
    "Black\nRed\nRed\nBlack\nWhite\nBlack\nNONE\nNONE\n"
    "15 100 5 100\n"
    "GetValueU2Init gLimitedModelPct\n"
    "SetValueU2Special gLimitedModelPct\n"
    "END_VALUEBAR\n"
    "BUTTON back\n"
    "120, 240\n"
    "80, 20\n"
    "Cancel\nRed\nBlack\nRed\nBlack\nWhite\nYellow\nNONE\nNONE\n"
    "BackMenu\n"
    "END_BUTTON\n";

static const char *const PAGE_TWO =
    "GROUPBOX gb\n"
    "0 0\n"
    "640 400\n"
    "Black\nRed\nNONE\n"
    "END_GROUPBOX\n"
    "TEXTBOX_L msg\n"
    "10 10\n"
    "200, 15\n"
    "Transparent\nTransparent\nTransparent\nYellow\n"
    "NoText\n"
    "EnterText ZERO\n"
    "END_TEXTBOX\n"
    "EDITBOXFOCUS name\n"
    "10, 40\n"
    "200, 20\n"
    "Black\nWhite\nYellow\n"
    "MaxCharacters 5\n"
    "NoSpaces\n"
    "SetFromUIStringSpecial gNetPlayerName\n"
    "END_EDITBOX\n"
    "BUTTON done\n"
    "10, 80\n"
    "80, 20\n"
    "Ok\nRed\nBlack\nRed\nBlack\nWhite\nYellow\nNONE\nNONE\n"
    "SetValueECTo gGameState GameStateMainLoop\n"
    "QuitMenu\n"
    "EnterActions\n"
    "END_BUTTON\n";

/* The binary line list of a text script (ConvertToBinary 0x46a7f0). */
static size_t to_binary(const char *text, uint8_t *out)
{
    uint8_t *p = out + 4;
    unsigned count = 0;
    const char *line = text;
    while (*line) {
        const char *end = strchr(line, '\n');
        size_t length = end != NULL ? (size_t)(end - line) : strlen(line);
        put_u16(&p, (unsigned)length + 1);
        memcpy(p, line, length);
        p += length;
        *p++ = 0;
        count++;
        line += length + (end != NULL ? 1 : 0);
    }
    uint8_t *header = out;
    put_u32(&header, count);
    return (size_t)(p - out);
}

static void frame(InputState *input, int x, int y, bool press, bool release)
{
    memset(input, 0, sizeof *input);
    input->mouse_x = x;
    input->mouse_y = y;
    input->left_pressed = press;
    input->left_released = release;
}

static void click(MenuSystem *menu, int x, int y, unsigned *now)
{
    InputState input;
    frame(&input, x, y, true, false);
    menu_update(menu, &input, *now += 16);
    frame(&input, x, y, false, true);
    menu_update(menu, &input, *now += 16);
    frame(&input, x, y, false, false);
    menu_update(menu, &input, *now += 16);   /* the deferred navigation */
}

int main(void)
{
    /* ---- the script parser ---- */
    UiScript script;
    EXPECT(ui_script_parse((const uint8_t *)PAGE_ONE, strlen(PAGE_ONE), &script));
    EXPECT(script.count == 9);     /* background, group box, text box, 3 buttons, 2 check boxes, value bar */
    EXPECT(script.blocks[0].keyword == UI_KEYWORD_BACKGROUND && strcmp(script.blocks[0].name, "NONE") == 0);
    EXPECT(script.blocks[2].keyword == UI_KEYWORD_TEXTBOX_UL && strcmp(script.blocks[2].attributes[2], "Transparent") == 0);
    EXPECT(script.blocks[3].keyword == UI_KEYWORD_BUTTON && strcmp(script.blocks[3].name, "go") == 0);
    EXPECT(script.blocks[3].attribute_count == 11 && script.blocks[3].command_count == 4);
    EXPECT(strcmp(script.blocks[3].commands[3], "JumpToMenu TWO") == 0);
    ui_script_free(&script);
    static uint8_t binary[8192];
    size_t binary_size = to_binary(PAGE_ONE, binary);
    EXPECT(ui_script_parse(binary, binary_size, &script));
    EXPECT(script.count == 9 && strcmp(script.blocks[3].commands[3], "JumpToMenu TWO") == 0);
    ui_script_free(&script);

    MenuCommand command;
    bool immediate = false;
    EXPECT(menu_command_parse("SetValueBFTo gUseCampaignSelection TRUE", &command, &immediate));
    EXPECT(command.id == CMD_SET_VALUE_BF_TO && !immediate && strcmp(command.arguments[1], "TRUE") == 0);
    EXPECT(menu_command_parse("GetValueU2Init gLimitedModelPct", &command, &immediate) && immediate);
    EXPECT(!menu_command_parse("RefreshINetChatList", &command, &immediate));
    int32_t constant;
    EXPECT(menu_constant("GameStateQuit", &constant) && constant == GAME_STATE_QUIT);
    EXPECT(menu_constant("AnimLoopBackwardCycle", &constant) && constant == ANIM_LOOP_BACKWARD_CYCLE);
    EXPECT(menu_constant("GameTypeInternet", &constant) && constant == 5);

    /* ---- a data directory with two pages ---- */
    test_make_directory(TEST_ROOT);
    test_make_directory(TEST_ROOT "/UI_DATA");
    write_file(TEST_ROOT "/UI_DATA/One.uil", PAGE_ONE);
    FILE *stream = fopen(TEST_ROOT "/UI_DATA/two.uil", "wb");
    EXPECT(stream != NULL);
    binary_size = to_binary(PAGE_TWO, binary);
    fwrite(binary, 1, binary_size, stream);
    fclose(stream);

    static GameData data;
    for (int i = 0; i < 256; i++) {
        data.palette.red[i] = (uint8_t)i;
        data.palette.green[i] = (uint8_t)(i / 2);
        data.palette.blue[i] = (uint8_t)(255 - i);
    }
    static const char *const texts[][2] = {{"TitleOne", "Page One"}, {"Go", "Go"}, {"Cancel", "Cancel"}, {"Ok", "Ok"}, {"NoText", ""}};
    build_strings(&data.text, texts, 5);
    static const char *const menus[][2] = {{"ONE", "One.uid"}, {"TWO", "TWO.uid"}, {"MAINMENU", "One.uid"}};
    build_menus(&data.menus, menus, 3);
    build_colours(&data.colours);

    static Font font;
    font.line_height = 10;
    font.space_advance = 4;
    static HudAssets hud;
    hud.font = &font;
    hud.font_colour = &font;

    MenuSystem *menu = calloc(1, sizeof *menu);
    EXPECT(menu_init(menu, &data, TEST_ROOT, &hud));
    EXPECT(menu_colour(menu, "Transparent") == COLOUR_NONE && menu_colour(menu, "NONE") == COLOUR_NONE);
    EXPECT(menu_colour(menu, "White") != COLOUR_NONE);

    /* ---- opening a page ---- */
    EXPECT(menu_open(menu, "ONE"));
    MenuPage *one = menu_top(menu);
    EXPECT(one != NULL && one->widget_count == 8);
    MenuWidget *title = menu_find_widget(one, "title");
    EXPECT(title != NULL && title->type == WIDGET_TEXTBOX && title->underline && title->align == TEXT_CENTRE);
    EXPECT(strcmp(menu_text(menu, title->text_id), "Page One") == 0);
    EXPECT(one->left == 100 && one->top == 100 && one->right == 300 && one->bottom == 260);
    MenuWidget *easy = menu_find_widget(one, "easy"), *hard = menu_find_widget(one, "hard");
    EXPECT(easy != NULL && hard != NULL && !easy->checked && !hard->checked);    /* difficulty 1: neither */
    MenuWidget *speed = menu_find_widget(one, "speed");
    EXPECT(speed != NULL && speed->value == 75 && speed->minimum == 15 && speed->step == 5);   /* the shipped default speed */

    /* ---- events: check box radio behaviour, value bar, abort on CheckIfValue ---- */
    unsigned now = 1000;
    click(menu, 125, 205, &now);
    EXPECT(easy->checked && !hard->checked && menu_get_int(menu, "gDifficultyLevel") == 0);
    click(menu, 155, 205, &now);
    EXPECT(!easy->checked && hard->checked && menu_get_int(menu, "gDifficultyLevel") == 2);
    click(menu, 120 + 10, 225, &now);     /* near the left end of the bar */
    EXPECT(speed->value < 100 && speed->value % 5 == 0 && menu_get_int(menu, "gLimitedModelPct") == speed->value);
    click(menu, 160, 180, &now);          /* "blocked": CheckIfValueU2 7 fails, the mission number stays */
    EXPECT(menu_get_int(menu, "gMissionNumber") == 1 && menu->page_count == 1);
    menu_set_int(menu, "gDifficultyLevel", 1);
    click(menu, 160, 150, &now);          /* "go": type, check passes, mission 5, jump to TWO */
    EXPECT(menu_get_int(menu, "gGameType") == GAME_TYPE_SKIRMISH && menu_get_int(menu, "gMissionNumber") == 5);
    EXPECT(menu->page_count == 2 && strcmp(menu_top(menu)->name, "TWO") == 0);
    MenuPage *two = menu_top(menu);
    MenuWidget *msg = menu_find_widget(two, "msg");
    EXPECT(msg != NULL && msg->has_text_override && strcmp(msg->text, "0") == 0);
    MenuWidget *name = menu_find_widget(two, "name");
    EXPECT(name != NULL && name->focused && name->max_characters == 5 && (name->edit_flags & 1));

    /* typing: spaces refused, five characters at most, the string variable follows */
    InputState input;
    frame(&input, 0, 0, false, false);
    snprintf(input.text, sizeof input.text, "ab cdefg");
    menu_update(menu, &input, now += 16);
    EXPECT(strcmp(name->text, "abcde") == 0);
    EXPECT(strcmp(menu_get_string(menu, "gNetPlayerName"), "abcde") == 0);
    frame(&input, 0, 0, false, false);
    input.pressed[KEY_BACKSPACE] = true;
    menu_update(menu, &input, now += 16);
    EXPECT(strcmp(name->text, "abcd") == 0);

    /* Enter runs the EnterActions button: state MainLoop, a start request, the page closes */
    frame(&input, 0, 0, false, false);
    input.pressed[KEY_RETURN] = true;
    menu_update(menu, &input, now += 16);
    frame(&input, 0, 0, false, false);
    menu_update(menu, &input, now += 16);
    EXPECT(menu_get_int(menu, "gGameState") == GAME_STATE_MAIN_LOOP);
    EXPECT(menu->page_count == 1 && strcmp(menu_top(menu)->name, "ONE") == 0);
    MenuRequest requests[MENU_REQUESTS];
    int count = menu_take_requests(menu, requests, MENU_REQUESTS);
    bool start_seen = false;
    for (int i = 0; i < count; i++) start_seen |= requests[i].type == MENU_REQUEST_START_MISSION;
    EXPECT(start_seen);

    /* ESC runs the first BackMenu button; the last page closing raises a quit request */
    menu_set_int(menu, "gGameState", GAME_STATE_BRIEFING);
    frame(&input, 0, 0, false, false);
    input.pressed[KEY_ESCAPE] = true;
    menu_update(menu, &input, now += 16);
    frame(&input, 0, 0, false, false);
    menu_update(menu, &input, now += 16);
    EXPECT(menu->page_count == 0);
    count = menu_take_requests(menu, requests, MENU_REQUESTS);
    EXPECT(count == 1 && requests[0].type == MENU_REQUEST_QUIT);

    /* QuitAndJumpToMenu puts the main menu underneath; a release outside a small page closes it */
    EXPECT(menu_open(menu, "TWO"));
    menu_navigate(menu, NAV_QUIT_AND_JUMP, "ONE", NULL, 0);
    frame(&input, 0, 0, false, false);
    menu_update(menu, &input, now += 16);
    EXPECT(menu->page_count == 2 && strcmp(menu->pages[0]->name, "MAINMENU") == 0 && strcmp(menu->pages[1]->name, "ONE") == 0);
    click(menu, 500, 350, &now);
    EXPECT(menu->page_count == 1 && strcmp(menu_top(menu)->name, "MAINMENU") == 0);
    menu_take_requests(menu, requests, MENU_REQUESTS);

    /* ---- drawing runs without a background ---- */
    Framebuffer *buffer = calloc(1, sizeof *buffer);
    menu_draw(menu, buffer);
    EXPECT(buffer->pixels[150 * SCREEN_WIDTH + 100] == (uint8_t)menu_colour(menu, "Red"));   /* the group box border */
    free(buffer);
    menu_free(menu);
    free(menu);

    /* ---- the score formulas (11.6) ---- */
    ScoreStats stats;
    memset(&stats, 0, sizeof stats);
    stats.local_side = 0;
    stats.records[0] = (ScoreRecord){true, 0, 0, 10, 2, 3000, 40, 8};
    stats.records[1] = (ScoreRecord){true, 1, 1, 40, 8, 1000, 10, 2};
    stats.multiplier = 1.5f;
    int our[3], their[3], our_score, their_score;
    score_targets(&stats, our, their);
    EXPECT(our[0] == 120 && their[0] == 30);       /* 150 * (50 - 10) / 50 */
    EXPECT(our[1] == 80 && their[1] == 20);        /* 100 * (10 - 2) / 10 */
    EXPECT(our[2] == 37 && their[2] == 13);        /* 50 * 3000 / 4000 */
    score_totals(&stats, our, their, &our_score, &their_score);
    EXPECT(our_score == 180 + 120 + 55 && their_score == 45 + 30 + 19);
    EXPECT(score_rank(our_score) == 3 && score_rank(0) == 0 && score_rank(1350) == 11 && score_rank(249) == 0);
    stats.lost = true;
    score_totals(&stats, our, their, &our_score, &their_score);
    EXPECT(our_score == (90 + 60 + 27) / 2);

    HighScoreTable table;
    memset(&table, 0, sizeof table);
    table.new_slot = -1;
    EXPECT(high_scores_insert(&table, "first", 0, 1, 500, 4) == 0);
    EXPECT(high_scores_insert(&table, "second", 1, 2, 700, 5) == 0);
    EXPECT(high_scores_insert(&table, "equal", 2, 3, 700, 5) == 1);     /* equal scores stay above */
    EXPECT(strcmp(table.slots[0].name, "second") == 0 && strcmp(table.slots[2].name, "first") == 0);
    EXPECT(high_scores_save(TEST_ROOT "/hs.dat", &table));
    HighScoreTable loaded;
    EXPECT(high_scores_load(TEST_ROOT "/hs.dat", &loaded));
    EXPECT(loaded.slots[1].score == 700 && loaded.slots[1].house == 2 && loaded.slots[2].mission == 1 && !loaded.slots[3].used);

    /* ---- the globe ---- */
    EXPECT(globe_point_in_region(1, 30, 120) && !globe_point_in_region(1, 300, 120));
    EXPECT(globe_point_in_region(27, 610, 300) && !globe_point_in_region(2, 10, 100));
    EXPECT(globe_region(27)->point_count == 5 && globe_region(28) == NULL);
    static GameData campaign_data;
    CampaignRecord *first = &campaign_data.campaign[1], *second = &campaign_data.campaign[2];
    first->region1 = 7; first->region2 = 8;
    first->regions_harkonnen[0] = 10; first->regions_ordos[0] = 20;
    second->region1 = 11; second->region2 = 14;
    second->regions_atreides[0] = 7; second->regions_harkonnen[0] = 12;
    int owner[GLOBE_REGIONS + 1];
    bool selectable[GLOBE_REGIONS + 1];
    globe_paint(&campaign_data, 0, 2, owner, selectable);
    EXPECT(owner[7] == 0 && owner[8] == 0 && owner[10] == 1 && owner[20] == 2);   /* mission 1 painted, offered ones ours */
    EXPECT(owner[12] == 1 && selectable[12] && selectable[11] && selectable[14] && !selectable[10]);
    EXPECT(owner[11] == -1 && owner[1] == -1);

    printf("menu ok\n");
    return 0;
}
