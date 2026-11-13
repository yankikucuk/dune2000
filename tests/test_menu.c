/* The widget engine on synthetic scripts and tables: parsing of the text
   and binary script forms, widget building, events, navigation, the
   variable commands, the score formulas, hs.dat and the globe: its regions,
   owners, reveal, input gate and markers. */
#include "interface/credits_page.h"
#include "interface/globe.h"
#include "interface/menu.h"
#include "interface/menu_widgets.h"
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

/* The 16-bit word a colours.uib row draws as (ColourToPixel16 0x4174f0, 5:5:5). */
static uint16_t row_pixel(const MenuSystem *menu, const char *name)
{
    uint32_t rgb = menu_colour_rgb(menu, menu_colour((MenuSystem *)menu, name));
    return rgb15((rgb >> 16) & 0xff, (rgb >> 8) & 0xff, rgb & 0xff);
}

static void write_file(const char *path, const char *text)
{
    FILE *stream = fopen(path, "wb");
    EXPECT(stream != NULL);
    fputs(text, stream);
    fclose(stream);
}

/* Run QuitAndJumpToMenu `target` and expect the stack bottom-up (NULL ends it). */
static void quit_and_jump_expect(MenuSystem *menu, const char *target, unsigned *now, const char *first,
                                 const char *second, const char *third)
{
    InputState input;
    memset(&input, 0, sizeof input);
    menu_navigate(menu, NAV_QUIT_AND_JUMP, target, NULL, 0);
    menu_update(menu, &input, *now += 16);
    const char *expected[3] = {first, second, third};
    int count = 0;
    while (count < 3 && expected[count] != NULL) count++;
    EXPECT(menu->page_count == count);
    for (int i = 0; i < count && i < menu->page_count; i++) EXPECT(strcmp(menu->pages[i]->name, expected[i]) == 0);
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
    "SetValueU1To gMissionNumber 5\n"
    "JumpToMenu TWO\n"
    "END_BUTTON\n"
    "BUTTON blocked 0\n"
    "120, 170\n"
    "80, 20\n"
    "NoText\n"
    "Red\nBlack\nRed\nBlack\nWhite\nYellow\nNONE\nNONE\n"
    "CheckIfValueU2 gDifficultyLevel 1\n"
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
    "END_BUTTON\n"
    "BUTTON pictured\n"
    "300, 80\n"
    "90, 15\n"
    "Ok\nRed\nBlack\nRed\nBlack\nWhite\nYellow\nbtnup\nbtndn\n"
    "END_BUTTON\n"
    "BUTTON upOnly\n"
    "300, 110\n"
    "90, 15\n"
    "Ok\nRed\nBlack\nRed\nBlack\nWhite\nYellow\nbtnup\nNONE\n"
    "END_BUTTON\n"
    "VALUEBAR aiBar\n"
    "300, 140\n"
    "90, 12\n"
    "Black\nRed\nRed\nBlack\nWhite\nBlack\nNONE\nNONE\n"
    "1 5 1 1\n"
    "GetValueU1Init gNetAIPlayers\n"
    "SetValueU1Special gNetAIPlayers\n"
    "END_VALUEBAR\n"
    "VALUEBAR unitBar\n"
    "300, 160\n"
    "90, 12\n"
    "Black\nRed\nRed\nBlack\nWhite\nBlack\nNONE\nNONE\n"
    "0 10 1 1\n"
    "GetValueU1Init gNetUnitCount\n"
    "END_VALUEBAR\n";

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

/* A page change arms a transition, which switches the menus' input off
   until it ends and refuses ten more checks (0x459610): one idle update
   ends it (nothing is drawn here), then the checks are used up like the
   cursor's per-frame check would. */
static void settle(MenuSystem *menu, unsigned *now)
{
    InputState input;
    frame(&input, menu->mouse_x, menu->mouse_y, false, false);
    menu_update(menu, &input, *now += 16);
    for (int i = 0; i < 20 && !menu_input_allowed(menu); i++) {
    }
}

static void click(MenuSystem *menu, int x, int y, unsigned *now)
{
    InputState input;
    settle(menu, now);
    frame(&input, x, y, true, false);
    menu_update(menu, &input, *now += 16);
    frame(&input, x, y, false, true);
    menu_update(menu, &input, *now += 16);
    frame(&input, x, y, false, false);
    menu_update(menu, &input, *now += 16);   /* the deferred navigation */
}

/* ---- the globe (spec 3.8) ---- */

/* A synthetic campaign for house 0 before mission 2: record 0 is the starting
   map, record 1 conquers more, record 2 offers region 9 and its speech. */
static void build_globe_campaign(GameData *data)
{
    CampaignRecord *start = &data->campaign[0], *last = &data->campaign[1], *next = &data->campaign[2];
    start->region1 = 7;
    start->regions_atreides[0] = 2; start->regions_harkonnen[0] = 12; start->regions_ordos[0] = 21;
    last->region1 = 5; last->region2 = 6;
    last->regions_atreides[0] = 3; last->regions_harkonnen[0] = 13; last->regions_ordos[0] = 14;
    last->regions_harkonnen[1] = 2;    /* a static region taken over */
    next->region1 = 9; next->region2 = 0;
    next->regions_atreides[0] = 20;    /* record M is never painted */
    next->voice_house[0] = 2; next->voice_house[1] = 0; next->voice_house[2] = 1;
    snprintf(next->voice_sample[0], sizeof next->voice_sample[0], "S_ORDOS");
    snprintf(next->voice_sample[1], sizeof next->voice_sample[1], "NONE");
    snprintf(next->voice_sample[2], sizeof next->voice_sample[2], "S_HARK");
}

static void test_globe_tables(void)
{
    EXPECT(globe_point_in_region(1, 30, 120) && !globe_point_in_region(1, 300, 120));
    EXPECT(globe_point_in_region(27, 610, 300) && !globe_point_in_region(2, 10, 100));
    /* boundary pixels as GDI's CreatePolygonRgn / PtInRegion decide them
       (taken from a dump of PtInRegion under Wine): an even-odd ray cast
       answers the opposite for each of these */
    EXPECT(!globe_point_in_region(19, 410, 139) && !globe_point_in_region(22, 471, 74));
    EXPECT(globe_point_in_region(20, 571, 197) && globe_point_in_region(24, 637, 245));
    EXPECT(globe_region(27)->point_count == 5 && globe_region(28) == NULL && globe_region(0) == NULL);
    /* the explicit picture positions of 0x4bb3b4, not the polygons' corners */
    EXPECT(globe_region(1)->blit_x == 1 && globe_region(1)->blit_y == 72);
    EXPECT(globe_region(19)->blit_x == 402 && globe_region(19)->blit_y == 115);
    EXPECT(globe_region(27)->blit_x == 563 && globe_region(27)->blit_y == 242);
    int x, y;
    globe_marker_position(9, 0, 0, &x, &y);       /* (909 / 4 - 16, 426 / 4 - 32) */
    EXPECT(x == 211 && y == 74);
    globe_marker_position(9, 0, 50, &x, &y);      /* only both zero falls back */
    EXPECT(x == 0 && y == 50);
}

static void test_globe_paint(void)
{
    static GameData data;
    build_globe_campaign(&data);
    GlobeMap map;
    globe_paint(&data, 0, 2, &map);
    /* records 0 .. M-2 for good: the starting map and its offered region */
    EXPECT(map.static_owner[2] == 0 && map.static_owner[12] == 1 && map.static_owner[21] == 2 && map.static_owner[7] == 0);
    EXPECT(map.static_owner[3] == GLOBE_NO_OWNER && map.static_owner[5] == GLOBE_NO_OWNER);
    /* record M-1 painted and pending, offered ones the player's */
    EXPECT(map.owner[3] == 0 && map.owner[13] == 1 && map.owner[14] == 2 && map.owner[5] == 0 && map.owner[6] == 0);
    EXPECT(map.owner[2] == 1 && map.static_owner[2] == 0);
    EXPECT(map.pending[3] && map.pending[13] && map.pending[14] && map.pending[5] && map.pending[6] && map.pending[2]);
    EXPECT(!map.pending[12] && !map.pending[7] && !map.pending[21]);
    /* record M is not painted */
    EXPECT(map.owner[20] == GLOBE_NO_OWNER && map.owner[9] == GLOBE_NO_OWNER && !map.pending[9]);
    /* mission 1: nothing static, the starting map is revealed */
    globe_paint(&data, 0, 1, &map);
    EXPECT(map.static_owner[2] == GLOBE_NO_OWNER && map.owner[2] == 0 && map.pending[2] && map.pending[7]);
}

/* Steps until the reveal starts another region or ends; returns the frames taken. */
static int step_until_change(GlobeReveal *reveal, const GlobeMap *map, bool speech, GlobeRevealOutput *output)
{
    int region = reveal->current_region;
    GlobeStage stage = reveal->stage;
    for (int frames = 1; frames < 100; frames++) {
        globe_reveal_step(reveal, map, speech, output);
        if (reveal->current_region != region || reveal->stage != stage) return frames;
        EXPECT(output->input_changed && !output->input_enabled && output->speech_group < 0);
    }
    return 100;
}

static void test_globe_reveal(void)
{
    static GameData data;
    build_globe_campaign(&data);
    GlobeMap map;
    globe_paint(&data, 0, 2, &map);
    GlobeReveal reveal;
    globe_reveal_start(&reveal, &data.campaign[2]);
    for (int region = 1; region <= GLOBE_REGIONS; region++) reveal.has_picture[region] = map.owner[region] >= 0;
    GlobeRevealOutput output;

    /* the map fade: 9 frames at 0, 4, .. 32, input off */
    globe_reveal_step(&reveal, &map, false, &output);
    EXPECT(reveal.stage == GLOBE_STAGE_MAP_FADE && reveal.shown_counter == 0 && output.input_changed && !output.input_enabled);
    EXPECT(step_until_change(&reveal, &map, false, &output) == 9);
    /* speech house 0 is Ordos: region 14 first, with its group's sample, shown at 0 */
    EXPECT(reveal.stage == GLOBE_STAGE_REGION_FADE && reveal.current_region == 14 && output.speech_group == 0);
    EXPECT(reveal.shown_counter == 0 && reveal.counter == GLOBE_REGION_FADE_STEP);
    /* 17 frames per region (0, 2, .. 32); a new group waits for the speech */
    for (int i = 0; i < 16; i++) globe_reveal_step(&reveal, &map, false, &output);
    EXPECT(reveal.shown_counter == GLOBE_FADE_LIMIT && reveal.current_region == 14);
    globe_reveal_step(&reveal, &map, true, &output);    /* 0x414a48 spins: the step stops there */
    EXPECT(reveal.current_region == 14 && !output.input_changed && reveal.shown_counter == GLOBE_FADE_LIMIT);
    EXPECT(output.waiting_for_speech && output.speech_group < 0);
    globe_reveal_step(&reveal, &map, false, &output);
    /* then Atreides (2 now Harkonnen, so 3, 5, 6) in region order */
    EXPECT(reveal.current_region == 3 && output.speech_group == 1);
    EXPECT(step_until_change(&reveal, &map, true, &output) == 17);
    EXPECT(reveal.current_region == 5 && output.speech_group < 0);     /* the group's speech already ran */
    EXPECT(step_until_change(&reveal, &map, false, &output) == 17 && reveal.current_region == 6);
    EXPECT(step_until_change(&reveal, &map, false, &output) == 17 && reveal.current_region == 2 && output.speech_group == 2);
    EXPECT(step_until_change(&reveal, &map, false, &output) == 17 && reveal.current_region == 13);
    /* the end waits for the last speech too, then gives the input back */
    for (int i = 0; i < 17; i++) globe_reveal_step(&reveal, &map, true, &output);
    EXPECT(reveal.stage == GLOBE_STAGE_REGION_FADE && !output.input_changed && output.waiting_for_speech);    /* 0x414a12 */
    globe_reveal_step(&reveal, &map, false, &output);
    EXPECT(reveal.stage == GLOBE_STAGE_DONE && output.input_changed && output.input_enabled);
    const int expected[] = {14, 3, 5, 6, 2, 13};
    EXPECT(reveal.revealed_count == 6);
    for (int i = 0; i < 6; i++) EXPECT(reveal.order[i] == expected[i]);
    /* a pending region without its picture is skipped */
    globe_reveal_start(&reveal, &data.campaign[2]);
    for (int region = 1; region <= GLOBE_REGIONS; region++) reveal.has_picture[region] = map.owner[region] >= 0 && region != 3;
    for (int i = 0; i < 400 && reveal.stage != GLOBE_STAGE_DONE; i++) globe_reveal_step(&reveal, &map, false, &output);
    EXPECT(reveal.revealed_count == 5 && reveal.order[1] == 5);
}

static void test_menu_input_gate(MenuSystem *menu)
{
    EXPECT(menu->input_enabled && menu_input_allowed(menu));
    menu_set_input_enabled(menu, false);
    EXPECT(!menu_input_allowed(menu));
    menu_set_input_enabled(menu, true);
    for (int i = 0; i < 10; i++) EXPECT(!menu_input_allowed(menu));    /* 0x79006c = 10 */
    EXPECT(menu_input_allowed(menu));
    menu_set_input_enabled(menu, true);                                /* no change, no new countdown */
    EXPECT(menu_input_allowed(menu));
}

/* An 8-bit BMP strip: frame f filled with palette index f + 1. */
static void write_strip_bmp(const char *path, int width, int height, int frame_width)
{
    int stride = (width + 3) & ~3;
    size_t size = 54 + 1024 + (size_t)stride * (size_t)height;
    uint8_t *bytes = calloc(1, size), *p = bytes;
    *p++ = 'B'; *p++ = 'M';
    put_u32(&p, (unsigned)size); put_u32(&p, 0); put_u32(&p, 54 + 1024);
    put_u32(&p, 40); put_u32(&p, (unsigned)width); put_u32(&p, (unsigned)height);
    put_u16(&p, 1); put_u16(&p, 8); put_u32(&p, 0); put_u32(&p, 0); put_u32(&p, 0); put_u32(&p, 0);
    put_u32(&p, 256); put_u32(&p, 0);
    for (int c = 0; c < 256; c++) { *p++ = (uint8_t)(255 - c); *p++ = (uint8_t)(60 + c / 2); *p++ = 220; *p++ = 0; }
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) p[y * stride + x] = (uint8_t)(x / frame_width + 1);
    }
    FILE *stream = fopen(path, "wb");
    EXPECT(stream != NULL);
    fwrite(bytes, 1, size, stream);
    fclose(stream);
    free(bytes);
}

static const char *const GLOBE_PAGE =
    "GROUPBOX mapbtton\n"
    "157, 329\n"
    "5 5\n"
    "Red\nRed\nNONE\n"
    "END_GROUPBOX\n"
    "BUTTON cancel\n"
    "372, 331\n"
    "60, 60\n"
    "Cancel\nRed\nBlack\nRed\nBlack\nWhite\nYellow\nNONE\nNONE\n"
    "JumpToMenu ONE\n"
    "END_BUTTON\n";

/* The page: the reveal owns the screen and the input, then the marker comes. */
static void test_globe_page(void)
{
    test_make_directory(TEST_ROOT);
    test_make_directory(TEST_ROOT "/UI_DATA");
    test_make_directory(TEST_ROOT "/UI_GFX");
    write_file(TEST_ROOT "/UI_DATA/Globe.uil", GLOBE_PAGE);
    write_strip_bmp(TEST_ROOT "/UI_GFX/ATpoint.bmp", 1440, 70, GLOBE_MARKER_WIDTH);
    static GameData data;
    for (int i = 0; i < 256; i++) data.palette.red[i] = data.palette.green[i] = data.palette.blue[i] = (uint8_t)i;
    static const char *const texts[][2] = {{"Cancel", "Cancel"}};
    build_strings(&data.text, texts, 1);
    static const char *const menus[][2] = {{"GLOBE", "Globe.uid"}, {"ONE", "One.uid"}};
    build_menus(&data.menus, menus, 2);
    build_colours(&data.colours);
    build_globe_campaign(&data);
    static Font font;
    font.line_height = 10;
    static HudAssets hud;
    hud.font = &font;
    hud.font_colour = &font;
    MenuSystem *menu = calloc(1, sizeof *menu);
    EXPECT(menu_init(menu, &data, TEST_ROOT, &hud));
    test_menu_input_gate(menu);
    menu_set_int(menu, "gSideId", 0);
    menu_set_int(menu, "gMissionNumber", 2);
    EXPECT(menu_open(menu, "GLOBE"));
    EXPECT(menu->globe != NULL && menu->globe->offered[0] == 9 && menu->globe->offered[1] == 0);
    MenuPage *page = menu_top(menu);
    Framebuffer *buffer = calloc(1, sizeof *buffer);
    buffer->true_colour = true;
    InputState input;
    unsigned now = 1000;
    /* no region pictures here: the map fade alone, 9 frames; clicks are dropped */
    frame(&input, 400, 360, true, false);
    menu_update(menu, &input, now += 16);
    EXPECT(globe_revealing(menu) && !menu->input_enabled);
    menu_draw(menu, buffer);
    EXPECT(buffer->rgb[331 * SCREEN_WIDTH + 159] != row_pixel(menu, "Red"));   /* widgets covered */
    /* a voice still speaks when the reveal ends: the update stops in the
       busy loop 0x414a00 and holds the program until it is over */
    menu->speech_playing = true;
    for (int i = 0; i < 9; i++) {
        frame(&input, 400, 360, i == 3, i == 4);
        menu_update(menu, &input, now += 16);
    }
    EXPECT(globe_revealing(menu) && menu->hold == MENU_HOLD_GLOBE_SPEECH);
    EXPECT(menu_find_widget(page, "region1anim") == NULL);
    EXPECT(menu_continue_hold(menu, now += 700, true) && globe_revealing(menu));
    EXPECT(!menu_continue_hold(menu, now += 16, false) && menu->hold == MENU_HOLD_NONE);
    EXPECT(!globe_revealing(menu) && menu->input_enabled && menu->pending == NAV_NONE);
    MenuWidget *marker = menu_find_widget(page, "region1anim");
    EXPECT(marker != NULL && menu_find_widget(page, "region2anim") == NULL);
    EXPECT(marker->x == 211 && marker->y == 74 && marker->width == 72 && marker->height == 70);
    EXPECT(marker->frame_count == 20 && marker->fps == 14 && marker->mode == ANIM_LOOP_FORWARD_CYCLE && marker->frame == 0);
    menu_draw(menu, buffer);
    EXPECT(buffer->rgb[331 * SCREEN_WIDTH + 159] == row_pixel(menu, "Red"));   /* widgets back */
    uint16_t under_marker = buffer->rgb[100 * SCREEN_WIDTH + 240];
    /* drawn only from its first step, 1000 / 14 = 71 ms later, at frame 1 */
    frame(&input, 400, 360, false, false);
    menu_update(menu, &input, now += 70);
    EXPECT(marker->hidden_until_step && marker->frame == 0);
    menu_update(menu, &input, now += 1);
    EXPECT(!marker->hidden_until_step && marker->frame == 1);
    menu_draw(menu, buffer);
    EXPECT(buffer->rgb[100 * SCREEN_WIDTH + 240] != under_marker);
    for (int i = 0; i < 19; i++) menu_update(menu, &input, now += 71);
    EXPECT(marker->frame == 0);                                     /* an endless forward loop of 20 */
    /* the attack cursor over the offered region only */
    frame(&input, 240, 100, false, false);
    menu_update(menu, &input, now += 16);
    EXPECT(menu->cursor_id == GLOBE_ATTACK_CURSOR);
    frame(&input, 400, 200, false, false);
    menu_update(menu, &input, now += 16);
    EXPECT(menu->cursor_id == 0);
    /* the countdown of ten checks has run out on the moves: a click in region 9 picks variant 1 */
    for (int i = 0; i < 10 && !menu_input_allowed(menu); i++) {}
    snprintf(data.campaign[2].stem1, sizeof data.campaign[2].stem1, "a2v1");
    click(menu, 240, 100, &now);
    EXPECT(strcmp(menu->chosen_stem, "a2v1") == 0);
    free(buffer);
    menu_free(menu);
    free(menu);
}


/* A page made in memory for the command rules below; the widgets are
   zeroed and named, the caller fills in what each test needs. */
static MenuPage *command_page(MenuWidget *widgets, int count)
{
    MenuPage *page = calloc(1, sizeof *page);
    EXPECT(page != NULL);
    snprintf(page->name, sizeof page->name, "RULES");
    page->widgets = widgets;
    page->widget_count = count;
    return page;
}

static void add_line(MenuSystem *menu, MenuPage *page, MenuWidget *widget, const char *line)
{
    MenuCommand command;
    bool init = false;
    EXPECT(menu_command_parse(line, &command, &init));
    if (init) menu_command_immediate(menu, page, widget, &command);
    else widget->commands[widget->command_count++] = command;
}

/* The typed UI variables (ui-variables.md) and the executors' rules
   (run-commands.md, special-and-init-commands.md). */
static void test_command_rules(MenuSystem *menu)
{
    MenuWidget widgets[6];
    memset(widgets, 0, sizeof widgets);
    MenuPage *page = command_page(widgets, 6);
    MenuWidget *button = &widgets[0], *check = &widgets[1], *toggle = &widgets[2], *bar = &widgets[3];
    MenuWidget *list = &widgets[4], *worms = &widgets[5];
    button->type = WIDGET_BUTTON;
    check->type = WIDGET_CHECKBOX;
    toggle->type = WIDGET_TOGGLE;
    bar->type = WIDGET_VALUEBAR;
    list->type = WIDGET_LISTBOX;
    worms->type = WIDGET_TEXTBOX;
    snprintf(worms->name, sizeof worms->name, "worms");
    snprintf(check->name, sizeof check->name, "box");

    /* the command codes are the table index (0x4bbb48); MaxInit is U1, U2, U4, S1, S2, S4 */
    bool init = false;
    EXPECT(menu_command_id("GetValueU1MaxInit", &init) == 107 && init);
    EXPECT(menu_command_id("GetValueS4MaxInit", &init) == 112 && init);
    EXPECT(menu_command_id("StaySelected", &init) == 41 && init);
    EXPECT(menu_command_id("GetToggleStatus", &init) == 215 && init);
    EXPECT(menu_command_id("SetValueECSpecialFrom", &init) == 171 && !init);
    EXPECT(menu_command_is_at_end(148) && menu_command_is_at_end(155) && !menu_command_is_at_end(156));

    /* a kind's table only: gMissionNumber is U1, so SetValueS4To ignores it,
       and a U1 write keeps the low byte; a name in no table does nothing */
    menu_set_int(menu, "gMissionNumber", 3);
    add_line(menu, page, button, "SetValueS4To gMissionNumber 7");
    add_line(menu, page, button, "SetValueU1To gMissionNumber 300");
    add_line(menu, page, button, "SetValueBFTo gNetConcrete TRUE");
    menu_run_commands(menu, page, button, false);
    EXPECT(menu_get_int(menu, "gMissionNumber") == 44);
    EXPECT(menu_get_string(menu, "gNetConcrete") == NULL && menu_get_int(menu, "gNetConcrete") == 0);

    /* CheckIfValue tests only check boxes: on a button it ends the list */
    button->command_count = 0;
    menu_set_int(menu, "gDifficultyLevel", 1);
    add_line(menu, page, button, "CheckIfValueU2 gDifficultyLevel 1");
    add_line(menu, page, button, "SetValueU1To gMissionNumber 6");
    menu_run_commands(menu, page, button, false);
    EXPECT(menu_get_int(menu, "gMissionNumber") == 44);

    /* only the first navigation command of a list is queued (0x45b940) */
    button->command_count = 0;
    menu->pending = NAV_NONE;
    add_line(menu, page, button, "JumpToMenu FIRST");
    add_line(menu, page, button, "JumpToMenu SECOND");
    add_line(menu, page, button, "GoBackMenuAndJumpTo 1 THIRD");
    menu_run_commands(menu, page, button, false);
    EXPECT(menu->pending == NAV_JUMP && strcmp(menu->pending_target, "FIRST") == 0);
    menu->pending = NAV_NONE;

    /* the gNetWorms callback (0x4784b0) refreshes the worms text; the
       gGameBitsPerPixel one (0x479ee0) toggles the changed flag; the speed
       (0x4438a0) stops at 100 */
    menu_set_int(menu, "gNetWorms", 0);
    menu_set_int(menu, "gBitsPerPixelChanged", 0);
    menu_set_int(menu, "gGameBitsPerPixel", 16);
    menu->pages[menu->page_count++] = page;
    button->command_count = 0;
    add_line(menu, page, button, "SetValueU1To gNetWorms 2");
    add_line(menu, page, button, "SetValueS2To gGameBitsPerPixel 8");
    add_line(menu, page, button, "SetValueS2To gGameBitsPerPixel 16");
    menu_run_commands(menu, page, button, false);
    EXPECT(menu_get_int(menu, "gNetWorms") == 2 && worms->has_text_override);
    EXPECT(menu_get_int(menu, "gGameBitsPerPixel") == 16 && menu_get_int(menu, "gBitsPerPixelChanged") == 0);
    bar->minimum = 0;
    bar->maximum = 200;
    bar->low_limit = 0;
    bar->high_limit = 200;
    bar->value = 150;
    add_line(menu, page, bar, "SetValueU2Special gLimitedModelPct");
    menu_command_value_changed(menu, page, bar);
    EXPECT(menu_get_int(menu, "gLimitedModelPct") == 100);

    /* SetFromUIValueU4To matches the U1 table's names and writes the U4
       entry of the same index (0x466840): gNetUnitCount -> gLoadFileID */
    menu_set_int(menu, "gLoadFileID", 0);
    bar->command_count = 0;
    bar->value = 7;
    add_line(menu, page, bar, "SetFromUIValueU4To gNetUnitCount");
    menu_run_commands(menu, page, bar, false);
    EXPECT(menu_get_int(menu, "gLoadFileID") == 7);

    /* the at-end pass flips toggles too (ParseEndCommands, a faithful quirk),
       and a checked check box hands over its command's number */
    toggle->toggle_state = false;
    check->checked = true;
    add_line(menu, page, check, "SetValueU1AtEnd gNetTechLevel 4");
    button->command_count = 0;
    add_line(menu, page, button, "ParseEndCommands");
    menu_run_commands(menu, page, button, false);
    EXPECT(toggle->toggle_state && menu_get_int(menu, "gNetTechLevel") == 4);

    /* init commands: GetToggleStatus OFF flips a toggle whose flag is set,
       Check sets the box, a value bar clamps its variable */
    menu_set_int(menu, "gRepeatTrack", 1);
    toggle->toggle_state = false;
    add_line(menu, page, toggle, "GetToggleStatus gRepeatTrack OFF");
    EXPECT(toggle->toggle_state);
    check->checked = false;
    add_line(menu, page, check, "Check");
    EXPECT(check->checked);
    menu_set_int(menu, "gNetUnitCount", 40);
    bar->minimum = 1;
    bar->maximum = 25;
    bar->low_limit = 1;
    bar->high_limit = 25;
    add_line(menu, page, bar, "GetValueU1Init gNetUnitCount");
    EXPECT(bar->value == 25 && menu_get_int(menu, "gNetUnitCount") == 25);

    /* the skirmish map list (0x462590, 0x478ed0): map_<name> texts with a
       map file, in text-table order; with no current map the first one is
       chosen and selected, and a new row sets gNetMap and its description */
    test_make_directory(TEST_ROOT "/maps");
    write_file(TEST_ROOT "/maps/TWO.map", "x");
    write_file(TEST_ROOT "/maps/ONE.map", "x");
    menu_command_reset_net_map(menu);
    EXPECT(strcmp(menu_get_string(menu, "gNetMapDesc"), "No map") == 0);
    list->command_count = 0;
    list->height = 40;
    list->rows = 4;
    add_line(menu, page, list, "GetMapFromList");
    add_line(menu, page, list, "GetMapList");
    EXPECT(list->entry_count == 2 && strcmp(list->entries[0], "Two Map") == 0 && strcmp(list->entries[1], "One Map") == 0);
    EXPECT(list->selected == 1 && strcmp(menu_get_string(menu, "gNetMap"), "TWO") == 0);
    EXPECT(strcmp(menu_get_string(menu, "gNetMapDesc"), "Two Map") == 0);
    list->selected = 2;
    menu_command_value_changed(menu, page, list);
    EXPECT(strcmp(menu_get_string(menu, "gNetMap"), "ONE") == 0);
    /* StaySelected (0x4793f0) gives a list without a selection row 1 */
    list->selected = 0;
    add_line(menu, page, list, "StaySelected");
    EXPECT(list->selected == 1 && strcmp(menu_get_string(menu, "gNetMap"), "TWO") == 0);
    menu_list_free_entries(list);

    menu->pages[--menu->page_count] = NULL;
    free(page);
}

static bool request_seen(MenuSystem *menu, MenuRequestType type, const char *text)
{
    MenuRequest requests[MENU_REQUESTS];
    int count = menu_take_requests(menu, requests, MENU_REQUESTS);
    bool seen = false;
    for (int i = 0; i < count; i++) seen |= requests[i].type == type && (text == NULL || strcmp(requests[i].text, text) == 0);
    return seen;
}

/* The request of one type raised since the last take, or NULL. */
static bool take_request(MenuSystem *menu, MenuRequestType type, MenuRequest *found)
{
    MenuRequest requests[MENU_REQUESTS];
    int count = menu_take_requests(menu, requests, MENU_REQUESTS);
    for (int i = 0; i < count; i++) {
        if (requests[i].type != type) continue;
        *found = requests[i];
        return true;
    }
    return false;
}

/* UICheckSaveGame / UISaveGame (0x45ce60, 0x45cf90) and DeleteGame (0x45e220). */
static void test_save_pages(MenuSystem *menu)
{
    MenuWidget save_widgets[3], confirm_widgets[1];
    memset(save_widgets, 0, sizeof save_widgets);
    memset(confirm_widgets, 0, sizeof confirm_widgets);
    MenuPage *save = command_page(save_widgets, 3), *confirm = command_page(confirm_widgets, 1);
    snprintf(save->name, sizeof save->name, "SAVE");
    snprintf(confirm->name, sizeof confirm->name, "CONFIRM_DELETE");
    MenuWidget *list = &save_widgets[0], *edit = &save_widgets[1], *button = &save_widgets[2];
    list->type = WIDGET_LISTBOX;
    list->empty_slot = true;
    snprintf(list->name, sizeof list->name, "saveList");
    edit->type = WIDGET_EDITBOX;
    snprintf(edit->name, sizeof edit->name, "saveEdit");
    button->type = WIDGET_BUTTON;
    menu->pages[menu->page_count++] = save;
    menu_list_add(menu, save, list, "", MENU_COLOUR_TRANSPARENT);       /* the empty slot, entry 0 */
    menu_list_add(menu, save, list, "newest", MENU_COLOUR_TRANSPARENT);
    menu_list_add(menu, save, list, "older", MENU_COLOUR_TRANSPARENT);
    add_line(menu, save, button, "UICheckSaveGame saveList saveEdit");
    MenuRequest request;

    /* a new description with the empty slot chosen: a new save */
    snprintf(edit->text, sizeof edit->text, "fresh");
    list->selected = 0;                    /* the empty slot is selection 0 (0x470572) */
    menu->pending = NAV_NONE;
    menu_run_commands(menu, save, button, false);
    EXPECT(take_request(menu, MENU_REQUEST_SAVE_SLOT, &request) && request.value == -1);
    EXPECT(menu->pending == NAV_BACK);
    EXPECT(list->entry_count == 4);
    free(list->entries[3]);                /* drop the row the save appended */
    list->entries[3] = NULL;
    list->entry_count = 3;

    /* the description of the second save (file 1), typed again: overwrite
       after the confirmation page, which runs UISaveGame */
    snprintf(edit->text, sizeof edit->text, "OLDER");
    menu->pending = NAV_NONE;
    menu_run_commands(menu, save, button, false);
    EXPECT(menu->pending == NAV_JUMP && strcmp(menu->pending_target, "CONFIRM_OVERWRITE") == 0);
    button->command_count = 0;
    add_line(menu, save, button, "UISaveGame saveList saveEdit");
    menu->pending = NAV_NONE;
    menu_run_commands(menu, save, button, false);
    EXPECT(take_request(menu, MENU_REQUEST_SAVE_SLOT, &request) && request.value == 1);
    EXPECT(menu->pending == NAV_GO_BACK && menu->pending_count == 2);

    /* DeleteGame works on the page below the confirmation and closes it */
    list->entry_count = 3;
    list->selected = 2;                    /* file 1 of a plain list */
    list->empty_slot = false;
    MenuWidget *yes = &confirm_widgets[0];
    yes->type = WIDGET_BUTTON;
    menu->pages[menu->page_count++] = confirm;
    add_line(menu, confirm, yes, "DeleteGame saveList");
    menu->pending = NAV_NONE;
    menu_run_commands(menu, confirm, yes, false);
    EXPECT(take_request(menu, MENU_REQUEST_DELETE_SLOT, &request) && request.value == 1);
    EXPECT(list->entry_count == 2 && strcmp(list->entries[1], "older") == 0 && menu->pending == NAV_BACK);
    menu->pending = NAV_NONE;

    menu->pages[--menu->page_count] = NULL;
    menu->pages[--menu->page_count] = NULL;
    menu_list_free_entries(list);
    free(save);
    free(confirm);
}

/* CAnimation::SetMode / DoAnimation (0x475570, 0x475630). */
static void test_animation_modes(MenuSystem *menu)
{
    MenuWidget widgets[1];
    memset(widgets, 0, sizeof widgets);
    MenuPage *page = command_page(widgets, 1);
    MenuWidget *anim = &widgets[0];
    anim->type = WIDGET_ANIMATION;
    anim->frame_count = 3;
    anim->fps = 10;
    menu->transition.active = false;
    menu->pages[menu->page_count++] = page;
    InputState input;
    memset(&input, 0, sizeof input);
    unsigned now = 900000;
    anim->frame_time_ms = now;
    int frames[8];

    /* AnimLoopToggleCycle shows each end frame twice: 0 1 2 2 1 0 0 1 */
    menu_animation_set_mode(anim, ANIM_LOOP_TOGGLE_CYCLE);
    for (int i = 0; i < 7; i++) {
        menu_update(menu, &input, now += 100);
        frames[i] = anim->frame;
    }
    EXPECT(frames[0] == 1 && frames[1] == 2 && frames[2] == 2 && frames[3] == 1 && frames[4] == 0 && frames[5] == 0 &&
           frames[6] == 1);

    /* AnimLoopBackwardOnce starts on the last frame and stops on it again */
    menu_animation_set_mode(anim, ANIM_STOPPED);
    menu_animation_set_mode(anim, ANIM_LOOP_BACKWARD_ONCE);
    EXPECT(anim->frame == 2);
    for (int i = 0; i < 3; i++) menu_update(menu, &input, now += 100);
    EXPECT(anim->mode == ANIM_STOPPED && anim->frame == 2);

    /* AnimLoopToggleOnce is not implemented: nothing moves */
    menu_animation_set_mode(anim, ANIM_LOOP_TOGGLE_ONCE);
    menu_update(menu, &input, now += 100);
    EXPECT(anim->frame == 0 && anim->mode == ANIM_LOOP_TOGGLE_ONCE);

    menu->pages[--menu->page_count] = NULL;
    free(page);
}

/* ProcessMenuCommand (0x45ba20), ClosePage (0x45b2a0), OpenPage (0x45b650). */
/* One frame as the application runs it: the update with the pointer at
   rest, the draw (where a transition starts, 0x45a8a0), the pointer check
   of the loop the frame belongs to and the screen kept for the next
   transition. Returns whether the pointer is drawn. */
static bool application_frame(MenuSystem *menu, Framebuffer *buffer, unsigned *now, bool game_loop)
{
    InputState input;
    frame(&input, 4, 4, false, false);
    menu_update(menu, &input, *now += 16);
    menu_draw(menu, buffer);
    bool shown = menu_pointer_shown(menu, game_loop);
    menu_remember_screen(menu, buffer);
    return shown;
}

/* Frames until the pointer is drawn; the count, or -1 after 100 frames. */
static int frames_until_pointer(MenuSystem *menu, Framebuffer *buffer, unsigned *now, bool game_loop)
{
    for (int frames = 1; frames <= 100; frames++) {
        if (application_frame(menu, buffer, now, game_loop)) return frames;
    }
    return -1;
}

/* Every page change switches the menus' input off (0x41e582, 0x41f58c);
   it must come back wherever the original gives it back, or the pointer
   of the menu loop stays hidden. Page ONE enters with no transition (mode
   3) and leaves with a fade (mode 1), as build_menus writes them. */
static void test_input_after_page_changes(MenuSystem *menu)
{
    Framebuffer *buffer = calloc(1, sizeof *buffer);
    unsigned now = 50000;
    menu_close_all(menu);
    menu->pending = NAV_NONE;

    /* the menu loop in 16-bit colour: the leaving fade runs, the input
       comes back at its end and the pointer after the 10 refused checks */
    menu->over_game = false;
    menu_set_int(menu, "gGameState", GAME_STATE_BRIEFING);
    buffer->true_colour = true;
    EXPECT(menu_open(menu, "ONE"));
    EXPECT(menu_open(menu, "TWO"));
    EXPECT(frames_until_pointer(menu, buffer, &now, false) > 10);
    menu_navigate(menu, NAV_BACK, "", NULL, 0);
    application_frame(menu, buffer, &now, false);
    EXPECT(menu->transition.active && menu->transition.captured && !menu->input_enabled);
    /* a page opened while the fade still runs arms a new transition; the
       input still comes back once it is over */
    application_frame(menu, buffer, &now, false);
    EXPECT(menu->transition.active);
    EXPECT(menu_open(menu, "TWO"));
    int frames = frames_until_pointer(menu, buffer, &now, false);
    EXPECT(frames > 10 && menu->input_enabled && !menu->transition.active);

    /* 8-bit colour: BeginPageTransition starts none and switches the input
       on at once (0x45a9a7); the pointer follows the 10 refused checks */
    buffer->true_colour = false;
    menu_navigate(menu, NAV_BACK, "", NULL, 0);
    EXPECT(frames_until_pointer(menu, buffer, &now, false) == 11);

    /* above the game (gGameState 2), a page opened from the in-game menu
       (as SAVE is): no transition, the input back on the frame of the
       change, and GameLoop draws the pointer whatever the flag (0x4312dc)
       without using up the refused checks */
    menu_close_all(menu);
    menu->over_game = true;
    menu_set_int(menu, "gGameState", GAME_STATE_MAIN_LOOP);
    EXPECT(menu_open(menu, "INGAME"));
    for (int i = 0; i < 3; i++) EXPECT(application_frame(menu, buffer, &now, true));
    menu_navigate(menu, NAV_JUMP, "TWO", NULL, 0);
    EXPECT(application_frame(menu, buffer, &now, true));
    EXPECT(strcmp(menu_top(menu)->name, "TWO") == 0 && menu->input_enabled && !menu->transition.active);
    EXPECT(menu->input_countdown == 10);
    EXPECT(application_frame(menu, buffer, &now, true) && menu->input_countdown == 10);
    buffer->true_colour = true;    /* 16-bit play: the same */
    menu_navigate(menu, NAV_BACK, "", NULL, 0);
    EXPECT(application_frame(menu, buffer, &now, true) && menu->input_enabled && !menu->transition.active);

    /* StepPageTransition with nothing running switches the input on
       (0x45ac96): whatever switched it off without a transition is undone
       by the next update, unless a Draw switches it off again (credits) */
    menu_set_input_enabled(menu, false);
    EXPECT(!menu_step_transition(menu, now));
    EXPECT(menu->input_enabled && menu->input_countdown == 10);

    menu_close_all(menu);
    menu->over_game = false;
    menu->pending = NAV_NONE;
    menu_set_int(menu, "gGameState", GAME_STATE_BRIEFING);
    MenuRequest requests[MENU_REQUESTS];
    menu_take_requests(menu, requests, MENU_REQUESTS);
    free(buffer);
}

static void test_navigation_rules(MenuSystem *menu)
{
    InputState input;
    memset(&input, 0, sizeof input);
    unsigned now = 50000;
    menu_close_all(menu);
    menu_set_int(menu, "gGameState", GAME_STATE_BRIEFING);
    request_seen(menu, MENU_REQUEST_NONE, NULL);     /* drop what came before */

    /* uncovering the main menu restarts its timers and refreshes it once */
    EXPECT(menu_open(menu, "MAINMENU"));
    EXPECT(menu_open(menu, "TWO"));
    menu->eyes_ms = 0;
    menu_close_top(menu);
    EXPECT(menu->eyes_ms == menu->now_ms && menu_top(menu)->needs_refresh);
    menu->transition.active = false;
    menu_update(menu, &input, now += 16);
    EXPECT(!menu_top(menu)->needs_refresh);

    /* JumpToMenu refuses only a second ERROR_MESSAGE; an empty name does nothing */
    menu_navigate(menu, NAV_JUMP, "", NULL, 0);
    menu_update(menu, &input, now += 16);
    EXPECT(menu->page_count == 1);
    menu_navigate(menu, NAV_JUMP, "ONE", NULL, 0);
    menu->transition.active = false;
    menu_update(menu, &input, now += 16);
    EXPECT(menu->page_count == 2 && strcmp(menu_top(menu)->name, "ONE") == 0);

    /* BackMenuAndJumpTo LOBBY_SCREEN opens nothing in a campaign */
    menu_set_int(menu, "gGameType", GAME_TYPE_CAMPAIGN);
    menu_navigate(menu, NAV_BACK_AND_JUMP, "LOBBY_SCREEN", NULL, 0);
    menu->transition.active = false;
    menu_update(menu, &input, now += 16);
    EXPECT(menu->page_count == 1 && strcmp(menu_top(menu)->name, "MAINMENU") == 0);

    /* BackTo a page that is not open closes nothing */
    EXPECT(menu_open(menu, "TWO"));
    menu_navigate(menu, NAV_BACK_TO_AND_JUMP, "NOWHERE", "ONE", 0);
    menu->transition.active = false;
    menu_update(menu, &input, now += 16);
    EXPECT(menu->page_count == 3 && strcmp(menu_top(menu)->name, "ONE") == 0);

    /* RemoveMenu does nothing outside the menus */
    menu_set_int(menu, "gGameState", GAME_STATE_MAIN_LOOP);
    menu_navigate(menu, NAV_REMOVE, "", NULL, 0);
    menu->transition.active = false;
    menu_update(menu, &input, now += 16);
    EXPECT(menu->page_count == 3);
    menu_set_int(menu, "gGameState", GAME_STATE_BRIEFING);

    /* CloseAllPages: with three pages the middle one is current once */
    request_seen(menu, MENU_REQUEST_NONE, NULL);     /* drop what came before */
    menu_close_all(menu);
    EXPECT(menu->page_count == 0);
    menu->transition.active = false;

    /* LOADMISSION is the house selection while gUseCampaignSelection is set (0x41dc02) */
    menu_set_int(menu, "gUseCampaignSelection", 1);
    EXPECT(menu_open(menu, "LOADMISSION") && strcmp(menu_top(menu)->name, "HOUSESELECTION") == 0);
    menu_close_all(menu);
    menu->transition.active = false;
}

int main(void)
{
    test_enter_output_directory();
    /* ---- the script parser ---- */
    UiScript script;
    EXPECT(ui_script_parse((const uint8_t *)PAGE_ONE, strlen(PAGE_ONE), &script));
    EXPECT(script.count == 9);     /* background, group box, text box, 3 buttons, 2 check boxes, value bar */
    EXPECT(script.blocks[0].keyword == UI_KEYWORD_BACKGROUND && strcmp(script.blocks[0].name, "NONE") == 0);
    EXPECT(script.blocks[2].keyword == UI_KEYWORD_TEXTBOX_UL && strcmp(script.blocks[2].attributes[2], "Transparent\t// background") == 0);
    EXPECT(script.blocks[3].keyword == UI_KEYWORD_BUTTON && strcmp(script.blocks[3].name, "go") == 0);
    EXPECT(script.blocks[3].attribute_count == 11 && script.blocks[3].command_count == 3);
    EXPECT(strcmp(script.blocks[3].commands[2], "JumpToMenu TWO") == 0);
    ui_script_free(&script);
    static uint8_t binary[8192];
    size_t binary_size = to_binary(PAGE_ONE, binary);
    EXPECT(ui_script_parse(binary, binary_size, &script));
    EXPECT(script.count == 9 && strcmp(script.blocks[3].commands[2], "JumpToMenu TWO") == 0);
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
    test_make_directory(TEST_ROOT "/UI_GFX");
    write_strip_bmp(TEST_ROOT "/UI_GFX/btnup.bmp", 72, 22, 72);
    write_strip_bmp(TEST_ROOT "/UI_GFX/btndn.bmp", 74, 24, 74);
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
    static const char *const texts[][2] = {{"NoText", ""}, {"TitleOne", "Page One"}, {"Go", "Go"}, {"Cancel", "Cancel"},
                                           {"Ok", "Ok"}, {"map_TWO", "Two Map"}, {"map_ONE", "One Map"},
                                           {"map_GONE", "Gone Map"}, {"NoMapSelected", "No map"}};
    build_strings(&data.text, texts, 9);
    static const char *const menus[][2] = {{"ONE", "One.uid"}, {"TWO", "TWO.uid"}, {"MAINMENU", "One.uid"},
                                           {"INGAME", "One.uid"}, {"LOADMISSION", "One.uid"}, {"CREDITS", "One.uid"},
                                           {"SCORE_SINGLE", "TWO.uid"}, {"HOUSESELECTION", "TWO.uid"},
                                           {"ABORTING", "TWO.uid"}};
    build_menus(&data.menus, menus, 9);
    build_colours(&data.colours);

    static Font font;
    font.line_height = 10;
    font.space_advance = 4;
    static HudAssets hud;
    hud.font = &font;
    hud.font_colour = &font;

    MenuSystem *menu = calloc(1, sizeof *menu);
    EXPECT(menu_init(menu, &data, TEST_ROOT, &hud));
    EXPECT(menu_colour(menu, "Transparent") == MENU_COLOUR_TRANSPARENT && menu_colour(menu, "NONE") == MENU_COLOUR_TRANSPARENT);
    EXPECT(menu_colour(menu, "White") != MENU_COLOUR_TRANSPARENT);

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
    /* "blocked": CheckIfValueU2 tests only check boxes (0x467dd0..), so on a
       button it answers false even though the difficulty is 1 */
    menu_set_int(menu, "gDifficultyLevel", 1);
    click(menu, 160, 180, &now);
    EXPECT(menu_get_int(menu, "gMissionNumber") == 1 && menu->page_count == 1);
    menu_set_int(menu, "gDifficultyLevel", 1);
    /* page TWO's value bars clamp their variables, not only what they show (0x46c880) */
    menu_set_int(menu, "gNetAIPlayers", 0);
    menu_set_int(menu, "gNetUnitCount", 12);
    click(menu, 160, 150, &now);          /* "go": type, mission 5, jump to TWO */
    EXPECT(menu_get_int(menu, "gGameType") == GAME_TYPE_SKIRMISH && menu_get_int(menu, "gMissionNumber") == 5);
    EXPECT(menu->page_count == 2 && strcmp(menu_top(menu)->name, "TWO") == 0);
    MenuPage *two = menu_top(menu);
    MenuWidget *msg = menu_find_widget(two, "msg");
    EXPECT(msg != NULL && msg->has_text_override && strcmp(msg->text, "0") == 0);
    MenuWidget *name = menu_find_widget(two, "name");
    EXPECT(name != NULL && name->focused && name->max_characters == 5 && (name->edit_flags & 1));
    /* a button's box is its picture's size, the down picture's when it has
       one (CButton 0x46d4d0), whatever `w h` the script gives */
    MenuWidget *pictured = menu_find_widget(two, "pictured"), *up_only = menu_find_widget(two, "upOnly");
    EXPECT(pictured != NULL && pictured->width == 74 && pictured->height == 24);
    EXPECT(up_only != NULL && up_only->width == 72 && up_only->height == 22);
    MenuWidget *ai_bar = menu_find_widget(two, "aiBar"), *unit_bar = menu_find_widget(two, "unitBar");
    EXPECT(ai_bar != NULL && ai_bar->value == 1 && menu_get_int(menu, "gNetAIPlayers") == 1);
    EXPECT(unit_bar != NULL && unit_bar->value == 10 && menu_get_int(menu, "gNetUnitCount") == 10);
    MenuWidget *done = menu_find_widget(two, "done");
    EXPECT(done != NULL && done->width == 80 && done->height == 20);     /* no pictures: the script's box */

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
    EXPECT(strcmp(name->text, "abcd") == 0 && name->cursor == 4);

    /* the cursor (0x473690, 0x4736c0): Left twice, then a character goes in
       there, Delete takes the one after it, Backspace the one before */
    for (int i = 0; i < 2; i++) {
        frame(&input, 0, 0, false, false);
        input.pressed[KEY_LEFT] = true;
        menu_update(menu, &input, now += 16);
    }
    EXPECT(name->cursor == 2);
    frame(&input, 0, 0, false, false);
    snprintf(input.text, sizeof input.text, "X");
    menu_update(menu, &input, now += 16);
    EXPECT(strcmp(name->text, "abXcd") == 0 && name->cursor == 3);
    frame(&input, 0, 0, false, false);
    input.pressed[KEY_DELETE] = true;
    menu_update(menu, &input, now += 16);
    EXPECT(strcmp(name->text, "abXd") == 0 && name->cursor == 3);
    frame(&input, 0, 0, false, false);
    input.pressed[KEY_BACKSPACE] = true;
    menu_update(menu, &input, now += 16);
    EXPECT(strcmp(name->text, "abd") == 0 && name->cursor == 2);
    /* deleting the first characters drops the spaces that come to the front (0x47373a) */
    menu_widget_set_text(name, "a bc");
    name->cursor = 1;
    frame(&input, 0, 0, false, false);
    input.pressed[KEY_BACKSPACE] = true;
    menu_update(menu, &input, now += 16);
    EXPECT(strcmp(name->text, "bc") == 0 && name->cursor == 0);
    for (int i = 0; i < 5; i++) {
        frame(&input, 0, 0, false, false);
        input.pressed[KEY_RIGHT] = true;
        menu_update(menu, &input, now += 16);
    }
    EXPECT(name->cursor == 2);
    menu_widget_set_text(name, "abcd");
    menu_command_value_changed(menu, two, name);

    /* Enter runs the EnterActions button: state MainLoop, a start request,
       QuitMenu closes every page (0x45ba5f -> 0x45b260) */
    frame(&input, 0, 0, false, false);
    input.pressed[KEY_RETURN] = true;
    menu_update(menu, &input, now += 16);
    frame(&input, 0, 0, false, false);
    menu_update(menu, &input, now += 16);
    EXPECT(menu_get_int(menu, "gGameState") == GAME_STATE_MAIN_LOOP);
    EXPECT(menu->page_count == 0);
    MenuRequest requests[MENU_REQUESTS];
    int count = menu_take_requests(menu, requests, MENU_REQUESTS);
    bool start_seen = false, quit_seen = false;
    for (int i = 0; i < count; i++) {
        start_seen |= requests[i].type == MENU_REQUEST_START_MISSION;
        quit_seen |= requests[i].type == MENU_REQUEST_QUIT;
    }
    EXPECT(start_seen && !quit_seen);

    /* ESC runs the first BackMenu button; the last page closing raises a quit request */
    EXPECT(menu_open(menu, "ONE"));
    menu_set_int(menu, "gGameState", GAME_STATE_BRIEFING);
    frame(&input, 0, 0, false, false);
    input.pressed[KEY_ESCAPE] = true;
    menu_update(menu, &input, now += 16);
    frame(&input, 0, 0, false, false);
    menu_update(menu, &input, now += 16);
    EXPECT(menu->page_count == 0);
    count = menu_take_requests(menu, requests, MENU_REQUESTS);
    EXPECT(count == 1 && requests[0].type == MENU_REQUEST_QUIT);

    /* QuitAndJumpToMenu (0x45bf22): an ordinary target opens alone */
    EXPECT(menu_open(menu, "TWO"));
    menu_navigate(menu, NAV_QUIT_AND_JUMP, "ONE", NULL, 0);
    frame(&input, 0, 0, false, false);
    menu_update(menu, &input, now += 16);
    EXPECT(menu->page_count == 1 && strcmp(menu->pages[0]->name, "ONE") == 0);
    /* HOUSESELECTION gets the main menu underneath */
    quit_and_jump_expect(menu, "HOUSESELECTION", &now, "MAINMENU", "HOUSESELECTION", NULL);
    /* the campaign score: the next mission's page under SCORE_SINGLE, the credits after mission 9 */
    menu_set_int(menu, "gGameType", GAME_TYPE_CAMPAIGN);
    menu_set_int(menu, "gUseCampaignSelection", 0);
    menu_set_int(menu, "gMissionNumber", 4);
    quit_and_jump_expect(menu, "SCORE", &now, "MAINMENU", "LOADMISSION", "SCORE_SINGLE");
    menu_set_int(menu, "gMissionNumber", 10);
    quit_and_jump_expect(menu, "SCORE", &now, "MAINMENU", "CREDITS", "SCORE_SINGLE");
    /* LOADMISSION after a lost mission: no score page (0x45c19b jumps past the open) */
    menu_set_int(menu, "gMissionNumber", 4);
    quit_and_jump_expect(menu, "LOADMISSION", &now, "MAINMENU", "LOADMISSION", NULL);
    menu_set_int(menu, "gMissionNumber", 10);
    quit_and_jump_expect(menu, "LOADMISSION", &now, "MAINMENU", NULL, NULL);
    menu_take_requests(menu, requests, MENU_REQUESTS);

    /* an in-game page closes on a click that starts and ends outside it (0x45a370) */
    menu_close_all(menu);
    menu->over_game = true;
    EXPECT(menu_open(menu, "INGAME"));
    click(menu, 500, 350, &now);
    EXPECT(menu->page_count == 0 && !menu->over_game);
    count = menu_take_requests(menu, requests, MENU_REQUESTS);
    EXPECT(count >= 1 && requests[count - 1].type == MENU_REQUEST_RESUME);
    /* other pages stay */
    EXPECT(menu_open(menu, "ONE"));
    click(menu, 500, 350, &now);
    EXPECT(menu->page_count == 1);
    menu_close_all(menu);
    EXPECT(menu_open(menu, "MAINMENU"));
    menu_take_requests(menu, requests, MENU_REQUESTS);

    /* the campaign score (0x426f90): one point per update and pair, two
       seconds after a phase, the high score table once the count is over;
       Escape finishes the count at once the first time (0x424cb7) */
    ScoreStats counted;
    memset(&counted, 0, sizeof counted);
    counted.campaign = true;
    counted.multiplier = 1.0f;
    counted.records[0] = (ScoreRecord){.active = true, .units_lost = 1, .buildings_lost = 1, .spice_harvested = 0};
    counted.records[1] = (ScoreRecord){.active = true, .house = 1, .relation = 1, .units_lost = 49, .buildings_lost = 99,
                                       .spice_harvested = 0};
    snprintf(menu->save_directory, sizeof menu->save_directory, "%s", TEST_ROOT);
    remove(TEST_ROOT "/hs.dat");
    menu_close_all(menu);
    menu_set_int(menu, "gGameType", GAME_TYPE_CAMPAIGN);
    menu_set_int(menu, "gMissionNumber", 3);
    score_prepare(menu, &counted);
    EXPECT(menu_open(menu, "SCORE_SINGLE"));
    ScoreScreen *screen = menu->score;
    EXPECT(screen != NULL && screen->our_target[0] == 147 && screen->their_target[0] == 3);
    frame(&input, 0, 0, false, false);
    menu_update(menu, &input, now += 16);      /* ends the armed transition, then the first step */
    EXPECT(screen->our_shown[0] == 1 && screen->their_shown[0] == 1);
    menu_update(menu, &input, now += 16);
    EXPECT(screen->our_shown[0] == 2 && screen->their_shown[0] == 2 && screen->our_shown[1] == 0);
    EXPECT(!screen->table_built && menu_find_widget(menu_top(menu), "high_scores") == NULL);
    menu_take_requests(menu, requests, MENU_REQUESTS);
    frame(&input, 0, 0, false, false);
    input.pressed[KEY_ESCAPE] = true;
    menu_update(menu, &input, now += 16);       /* the flag, and the finish in the same update */
    /* 0x427c70: every pair one short, the units phase ends with its pause,
       in which the finishing loop spins (0x427cf2): the program is held */
    EXPECT(screen->our_shown[0] == 147 && screen->their_shown[0] == 3 && menu->page_count == 1);
    EXPECT(screen->our_target[1] == 99 && screen->our_shown[1] == 98 && menu->hold == MENU_HOLD_SCORE_PAUSE);
    unsigned held_from = now;
    EXPECT(menu_continue_hold(menu, held_from + 1999, false) && screen->our_shown[1] == 98);
    /* two seconds: the buildings phase's last step, then its own pause */
    EXPECT(menu_continue_hold(menu, held_from + 2000, false) && screen->our_shown[1] == 99 && screen->their_shown[1] == 1);
    EXPECT(menu_continue_hold(menu, held_from + 3999, false) && !screen->table_built);
    /* the spice phase has nothing to count and no pause: the count is over */
    EXPECT(!menu_continue_hold(menu, now = held_from + 4000, false) && menu->hold == MENU_HOLD_NONE);
    EXPECT(screen->count_done && !screen->table_built);
    int voices = 0;
    count = menu_take_requests(menu, requests, MENU_REQUESTS);
    for (int i = 0; i < count; i++) {
        if (requests[i].type == MENU_REQUEST_VOICE && strcmp(requests[i].text, "S_SCORETICK") == 0) voices++;
    }
    EXPECT(voices == 2);    /* PlaySpeech once per step: units, buildings (0x4277f7, 0x42753e) */
    frame(&input, 0, 0, false, false);
    menu_update(menu, &input, now += 16);       /* the table */
    EXPECT(screen->table_built && menu_find_widget(menu_top(menu), "high_scores") != NULL);
    MenuWidget *new_name = menu_find_widget(menu_top(menu), "name0");
    EXPECT(new_name != NULL && new_name->type == WIDGET_EDITBOX && new_name->focused);
    EXPECT(screen->table.slots[0].used && screen->table.slots[0].mission == 2 && screen->table.slots[0].score == screen->our_score);
    /* the name typed into the new row goes to hs.dat when the page closes */
    frame(&input, 0, 0, false, false);
    snprintf(input.text, sizeof input.text, "Paul");
    menu_update(menu, &input, now += 16);
    frame(&input, 0, 0, false, false);
    input.pressed[KEY_RETURN] = true;
    menu_update(menu, &input, now += 16);
    menu_update(menu, &input, now += 16);
    EXPECT(menu->score == NULL);
    HighScoreTable saved;
    EXPECT(high_scores_load(TEST_ROOT "/hs.dat", &saved) && strcmp(saved.slots[0].name, "Paul") == 0);
    menu_take_requests(menu, requests, MENU_REQUESTS);

    /* ABORTING leaves a queued navigation alone (+0x28 clear, 0x41dca8);
       with no page open the navigation runs (the menu loop's entry, 0x42a625) */
    menu_close_all(menu);
    EXPECT(menu_open(menu, "ABORTING"));
    menu_navigate(menu, NAV_JUMP, "ONE", NULL, 0);
    frame(&input, 0, 0, false, false);
    menu_update(menu, &input, now += 16);
    EXPECT(menu->page_count == 1 && strcmp(menu_top(menu)->name, "ABORTING") == 0 && menu->pending == NAV_JUMP);
    menu_close_all(menu);
    menu_update(menu, &input, now += 16);
    EXPECT(menu->page_count == 1 && strcmp(menu_top(menu)->name, "ONE") == 0);
    menu_take_requests(menu, requests, MENU_REQUESTS);

    /* LoadMission from the mission list (0x45d7a5): house and mission from
       the stem, then the house's mission film, no start yet */
    MenuCommand load;
    bool load_immediate;
    EXPECT(menu_command_parse("LoadMission h3v1", &load, &load_immediate) && !load_immediate);
    menu_set_int(menu, "gGameType", GAME_TYPE_CAMPAIGN);
    menu_set_int(menu, "gGameState", GAME_STATE_BRIEFING);
    EXPECT(menu_command_execute(menu, menu_top(menu), &menu_top(menu)->widgets[0], &load));
    EXPECT(menu_get_int(menu, "gSideId") == 1 && menu_get_int(menu, "gMissionNumber") == 3);
    EXPECT(menu->pending == NAV_JUMP && strcmp(menu->pending_target, "MVE_HARKONNEN3") == 0);
    EXPECT(menu_get_int(menu, "gGameState") == GAME_STATE_BRIEFING && strcmp(menu->chosen_stem, "h3v1") == 0);
    menu->pending = NAV_NONE;

    /* ---- drawing runs without a background ---- */
    Framebuffer *buffer = calloc(1, sizeof *buffer);
    buffer->true_colour = true;
    menu_draw(menu, buffer);
    EXPECT(buffer->rgb[150 * SCREEN_WIDTH + 100] == row_pixel(menu, "Red"));   /* the group box border, exact */
    free(buffer);
    test_command_rules(menu);
    test_navigation_rules(menu);
    test_save_pages(menu);
    test_animation_modes(menu);
    test_input_after_page_changes(menu);
    menu_free(menu);
    free(menu);

    /* ---- the score formulas (11.6) ---- */
    ScoreStats stats;
    memset(&stats, 0, sizeof stats);
    stats.local_side = 0;
    stats.records[0] = (ScoreRecord){.active = true, .house = 0, .relation = 0, .units_lost = 10, .buildings_lost = 2,
                                     .spice_harvested = 3000, .units_destroyed = 40, .buildings_destroyed = 8};
    stats.records[1] = (ScoreRecord){.active = true, .house = 1, .relation = 1, .units_lost = 40, .buildings_lost = 8,
                                     .spice_harvested = 1000, .units_destroyed = 10, .buildings_destroyed = 2};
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

    /* the practice table's rows: the player and the computer players, by
       elimination place, never eliminated first (0x426088) */
    ScoreStats practice;
    memset(&practice, 0, sizeof practice);
    practice.records[0] = (ScoreRecord){.active = true, .place = 0xff};
    practice.records[1] = (ScoreRecord){.active = true, .computer = true, .place = 0};
    practice.records[2] = (ScoreRecord){.active = true, .computer = true, .place = 1};
    practice.records[5] = (ScoreRecord){.active = true, .place = 0xff};     /* neither computer nor the player */
    uint8_t order[8];
    EXPECT(score_practice_order(&practice, order) == 3);
    EXPECT(order[0] == 0 && order[1] == 2 && order[2] == 1);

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
    /* no file: every entry empty with house 3 (0x42707d); a short file is
       read as far as it goes (fread of 0x44c bytes) */
    EXPECT(!high_scores_load(TEST_ROOT "/no-such-hs.dat", &loaded));
    EXPECT(loaded.slots[0].house == 3 && loaded.slots[4].house == 3 && loaded.slots[5].house == 3);
    FILE *short_file = fopen(TEST_ROOT "/short-hs.dat", "wb");
    EXPECT(short_file != NULL);
    uint8_t first_record[220] = {1};         /* one 0xdc-byte record */
    first_record[0xd8] = 42;
    fwrite(first_record, 1, sizeof first_record, short_file);
    fclose(short_file);
    EXPECT(high_scores_load(TEST_ROOT "/short-hs.dat", &loaded));
    EXPECT(loaded.slots[0].used && loaded.slots[0].score == 42 && !loaded.slots[1].used && loaded.slots[1].house == 0);

    /* ComputeScore (0x426d80): a part nobody lost or harvested gives both sides 0 */
    ScoreStats quiet;
    memset(&quiet, 0, sizeof quiet);
    quiet.records[0] = (ScoreRecord){.active = true, .units_lost = 4};
    quiet.records[1] = (ScoreRecord){.active = true, .units_lost = 4};
    score_targets(&quiet, our, their);
    EXPECT(our[0] == 75 && their[0] == 75 && our[1] == 0 && their[1] == 0 && our[2] == 0 && their[2] == 0);

    /* ---- the credits' fades (0x425773..0x42582e): 30 pixels at each end ---- */
    EXPECT(credits_line_level(50) == -1 && credits_line_level(350) == -1);
    EXPECT(credits_line_level(51) == 1 && credits_line_level(65) == 16 && credits_line_level(80) == 32);
    EXPECT(credits_line_level(200) == 32 && credits_line_level(321) == 30 && credits_line_level(349) == 1);

    /* ---- the globe ---- */
    test_globe_tables();
    test_globe_paint();
    test_globe_reveal();
    test_globe_page();

    printf("menu ok\n");
    return 0;
}
