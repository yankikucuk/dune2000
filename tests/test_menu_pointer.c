/* The menus' pointer and input over every shipped page. Each of the 274
   menus.uib pages is reached the way a script reaches it (JumpToMenu from
   a page already up) in three settings: the menu loop in 16-bit colour,
   and above a running game (gGameState 2) in 8-bit and in 16-bit colour.
   Frames run as the application runs them (update, draw, the pointer
   check, the screen kept for the next transition) until the transition
   is over and the 10 refused checks are used up; then:
   - in the menu loop the pointer is drawn (MenuState 0x42a62a /
     DrawMenuFrame 0x47addc -> 0x459640), except on CREDITS, whose Draw
     switches the input off every frame (0x424690), and on the globe until
     its reveal is over (0x414da2, 0x414d9a);
   - above the game the pointer is drawn (GameLoop 0x4312dc passes 1) and
     the input flag 0x4e1c60 is on again (BeginPageTransition 0x45a9a7 and
     StepPageTransition 0x45ac96 switch it on in the game), CREDITS
     excepted.
   A movie a page asks for ends at once (the film's end, 0x475cc4). Pages
   whose scripts close every page or start a game leave nothing to check
   and are counted apart. Needs DUNE2000_DATA (skipped with 77 otherwise). */
#include "data/game_data.h"
#include "interface/menu.h"
#include "render/framebuffer.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

/* Frames after the jump: a fade (two halves of 10 steps, one per 12 ms or
   more, at 16 ms frames) and the 10 refused checks fit well inside; the
   globe's reveal runs longer, so its page gets the reveal's time too. */
enum { SETTLE_FRAMES = 60, GLOBE_FRAMES = 2400 };

typedef enum Setting { MENU_LOOP, OVER_GAME_8BIT, OVER_GAME_16BIT, SETTING_COUNT } Setting;

static const char *const SETTING_NAMES[SETTING_COUNT] = {"menu loop", "over the game, 8-bit", "over the game, 16-bit"};

typedef struct Walk {
    MenuSystem *menu;
    Framebuffer *buffer;
    Setting setting;
    unsigned now;
    bool pointer_shown;    /* the last frame drew the pointer */
} Walk;

/* One frame of the application's loop: the update with the pointer at
   rest, the requests (a film ends at once), the draw, the pointer check
   and the screen kept for the next transition. */
static void run_frame(Walk *walk)
{
    MenuSystem *menu = walk->menu;
    InputState input;
    memset(&input, 0, sizeof input);
    input.mouse_x = 4;
    input.mouse_y = 4;
    menu_update(menu, &input, walk->now += 16);
    MenuRequest requests[MENU_REQUESTS];
    int count = menu_take_requests(menu, requests, MENU_REQUESTS);
    for (int i = 0; i < count; i++) {
        if (requests[i].type == MENU_REQUEST_MOVIE) menu_movie_finished(menu);
    }
    walk->buffer->true_colour = walk->setting != OVER_GAME_8BIT;
    framebuffer_clear(walk->buffer, 0);
    menu_draw(menu, walk->buffer);
    walk->pointer_shown = menu_pointer_shown(menu, walk->setting != MENU_LOOP);
    menu_remember_screen(menu, walk->buffer);
}

static void run_frames(Walk *walk, int frames)
{
    for (int i = 0; i < frames; i++) run_frame(walk);
}

/* Every page closed and the base page up again for the setting: the main
   menu in the menu loop, the in-game menu above the game. */
static void start_from_base(Walk *walk)
{
    MenuSystem *menu = walk->menu;
    menu_close_all(menu);
    menu->pending = NAV_NONE;
    bool over_game = walk->setting != MENU_LOOP;
    menu->over_game = over_game;
    menu_set_int(menu, "gGameState", over_game ? GAME_STATE_MAIN_LOOP : GAME_STATE_BRIEFING);
    menu_set_int(menu, "gGameBitsPerPixel", walk->setting == OVER_GAME_8BIT ? 8 : 16);
    EXPECT(menu_open(menu, over_game ? "INGAME" : "MAINMENU"));
    run_frames(walk, SETTLE_FRAMES);
}

/* Jump to `page` from the base page and check the pointer and the input
   once the page has settled. Returns false when the page could not be
   checked (its scripts closed every page or left the setting). */
static bool check_page(Walk *walk, const char *page, int *failures)
{
    MenuSystem *menu = walk->menu;
    start_from_base(walk);
    menu_navigate(menu, NAV_JUMP, page, NULL, 0);
    bool credits_hidden = true;
    for (int i = 0; i < SETTLE_FRAMES; i++) {
        run_frame(walk);
        if (menu_top(menu) != NULL && strcmp(menu_top(menu)->name, "CREDITS") == 0) credits_hidden &= !walk->pointer_shown;
    }
    /* the globe (reached directly or after a film) keeps the input off while its reveal runs (0x414da2) */
    if (menu_top(menu) != NULL && strcmp(menu_top(menu)->name, "GLOBE") == 0) run_frames(walk, GLOBE_FRAMES);
    MenuPage *top = menu_top(menu);
    bool over_game = walk->setting != MENU_LOOP;
    if (top == NULL || menu->over_game != over_game) return false;
    bool ok;
    if (strcmp(top->name, "CREDITS") == 0) {
        /* the credits' Draw keeps the input off (0x424690); the pointer
           shows only above the game, where GameLoop draws it anyway */
        ok = !menu->input_enabled && (over_game ? walk->pointer_shown : credits_hidden && !walk->pointer_shown);
    } else {
        ok = walk->pointer_shown && (!over_game || menu->input_enabled);
    }
    if (!ok) {
        fprintf(stderr, "%s: %s (top %s): pointer %s, input %s\n", SETTING_NAMES[walk->setting], page, top->name,
                walk->pointer_shown ? "shown" : "hidden", menu->input_enabled ? "on" : "off");
        (*failures)++;
    }
    return true;
}

int main(void)
{
    const char *directory = getenv("DUNE2000_DATA");
    if (directory == NULL || directory[0] == 0) {
        fprintf(stderr, "DUNE2000_DATA not set, skipping\n");
        return 77;
    }
    GameData *data = calloc(1, sizeof *data);
    char error[256];
    if (!game_data_load(data, directory, error, sizeof error)) {
        fprintf(stderr, "%s\n", error);
        return 1;
    }
    static Font font;
    static HudAssets hud;
    hud.font = &font;
    hud.font_colour = &font;
    font.line_height = 10;
    MenuSystem *menu = calloc(1, sizeof *menu);
    EXPECT(menu_init(menu, data, directory, &hud));
    menu_set_game_palette(menu, &data->palette);
    Framebuffer *buffer = calloc(1, sizeof *buffer);
    framebuffer_set_palette(buffer, &data->palette);
    EXPECT(data->menus.count == 274);
    int failures = 0;
    for (int setting = 0; setting < SETTING_COUNT; setting++) {
        Walk walk = {menu, buffer, (Setting)setting, 1000, false};
        int checked = 0, unchecked = 0;
        for (int i = 0; i < data->menus.count; i++) {
            if (check_page(&walk, data->menus.entries[i].key, &failures)) checked++;
            else unchecked++;
        }
        printf("%s: %d pages checked, %d left by their own scripts\n", SETTING_NAMES[setting], checked, unchecked);
        EXPECT(checked > 200);
    }
    EXPECT(failures == 0);
    menu_free(menu);
    free(menu);
    free(buffer);
    game_data_free(data);
    free(data);
    return 0;
}
