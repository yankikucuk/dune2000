/* Loads an installed copy named by DUNE2000_DATA and checks the shipped values
   that the specification quotes. Skipped (exit 77) without the variable. */
#include "data/game_data.h"
#include "data/ui_image.h"
#include "data/ui_script.h"
#include "interface/menu.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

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
    const Templates *t = &data->templates;
    EXPECT(t->unit_count == 27 && t->building_count == 62 && t->bullet_count == 32 && t->explosion_count == 59);
    EXPECT(t->unit_element_count == 28 && t->building_element_count == 65);
    EXPECT(templates_find_unit_type(t, "HARVESTER") == 8);
    EXPECT(templates_find_building_type(t, "REFINERY") == 7);
    EXPECT(strcmp(data->armour.class_name[1], "WALL") == 0 && data->armour.warhead_count == 14);
    /* SPEED.BIN's eight 0x20-byte class names (0x4ddef0) */
    EXPECT(strcmp(data->speed.class_name[1], "Tracked") == 0 && strcmp(data->speed.class_name[3], "Flying") == 0);
    EXPECT(data->speed.class_name[4][0] == 0 && data->speed.factor[2][2] == 0.5f);
    EXPECT(data->vars.harvest_blob_value == 100 && data->vars.starport_frigate_delay == 1500);
    /* order 48 takes the palace items from special ids 0x6cec2a .. 0x6cec2d
       and calls NumberOfFremen (VARS.BIN 0x3c) Fremen at once */
    EXPECT(data->vars.number_of_fremen == 2);
    EXPECT(t->special_ids[18] == 20 && t->units[20].special_kind == KIND_ORNITHOPTER);
    EXPECT(t->special_ids[19] == 24 && t->units[24].special_kind == KIND_DEATH_HAND);
    EXPECT(t->special_ids[20] == 23 && t->units[23].special_kind == KIND_SABOTEUR);
    EXPECT(t->special_ids[21] == 21 && t->units[21].special_kind == KIND_FREMEN && t->units[21].infantry);
    /* 0x42ab00's factory type ids: barracks, light, heavy, high tech, WOR
       (none), the three palaces; FR NON STEALTH's type 5 is not among them */
    EXPECT(t->special_ids[1] == 4 && t->special_ids[3] == 13 && t->special_ids[4] == 15);
    EXPECT(t->special_ids[5] == 12 && t->special_ids[6] == 11 && t->special_ids[2] == 0xff);
    EXPECT(t->special_ids[10] == 19 && t->special_ids[11] == 20 && t->special_ids[12] == 21);
    EXPECT(t->units[22].factory_type == 5);
    EXPECT(data->sprites.count == 6267 && data->sprite_index.consumed == (int)data->sprites.count);
    /* the crater columns: 32 rock images, then 32 sand images (0x44993b) */
    EXPECT(data->sprite_index.crater[1][0] == data->sprite_index.crater[0][0] + 32);
    EXPECT(data->sprite_index.crater[0][1] == data->sprite_index.crater[0][0] + 1);
    EXPECT(data->cursors.count == 265);
    EXPECT(data->text.count == 1255 && data->samples.count == 327 && data->menus.count == 274);
    EXPECT(uib_find_key(&data->samples, "S_LMG") == 0);
    EXPECT(strcmp(data->campaign[1].stem1, "a1v1") == 0 && data->campaign[1].region1 == 7);

    /* the menu pages: scripts, images and the registry */
    PaletteMatcher matcher;
    palette_matcher_init(&matcher, &data->palette);
    UiImage title;
    EXPECT(ui_image_load(directory, "title", &matcher, &title) && title.width == 640 && title.height == 400);
    ui_image_free(&title);
    UiImage box;
    EXPECT(ui_image_load(directory, "box4", &matcher, &box) && box.width == 240 && box.height == 130);
    ui_image_free(&box);
    UiImage region;
    EXPECT(ui_image_load(directory, "Regions/A1", &matcher, &region) && region.width == 96);
    EXPECT(region.pixels[0] == 0);     /* magenta corner is transparent */
    ui_image_free(&region);
    palette_matcher_free(&matcher);
    UiScript script;
    EXPECT(ui_script_load(directory, "MainMenu.uid", &script));
    int buttons = 0;
    for (int i = 0; i < script.count; i++) buttons += script.blocks[i].keyword == UI_KEYWORD_BUTTON;
    EXPECT(script.count == 14 && buttons == 8);    /* three headerless buttons are skipped like the original */
    ui_script_free(&script);
    static Font font;
    static HudAssets hud;
    hud.font = &font;
    hud.font_colour = &font;
    font.line_height = 10;
    MenuSystem *menu = calloc(1, sizeof *menu);
    EXPECT(menu_init(menu, data, directory, &hud));
    static const char *const PAGES[] = {"MAINMENU", "DIFFICULTY", "HOUSESELECTION", "GLOBE", "SCORE_SINGLE", "OPTIONS",
                                        "LOAD", "SAVE", "INGAME", "LOADMISSION", "CREDITS", "PRECAP", "RECAP", "SKIRMISH"};
    for (size_t i = 0; i < sizeof PAGES / sizeof PAGES[0]; i++) {
        EXPECT(menu_open(menu, PAGES[i]));
        /* credits.uil only names its background: the page is built in code (CreateCredits 0x425380) */
        EXPECT(menu_top(menu)->widget_count > 0 || strcmp(PAGES[i], "CREDITS") == 0);
        menu_close_top(menu);
    }
    /* the skirmish buttons take the box of rBut4 (70 x 22 in the 16-bit .tga
       the menus load) over the script's 90 x 15 (0x46d4d0) */
    EXPECT(menu_open(menu, "SKIRMISH"));
    static const char *const SKIRMISH_BUTTONS[] = {"start", "cancel", "loadMission"};
    for (size_t i = 0; i < sizeof SKIRMISH_BUTTONS / sizeof SKIRMISH_BUTTONS[0]; i++) {
        MenuWidget *button = menu_find_widget(menu_top(menu), SKIRMISH_BUTTONS[i]);
        EXPECT(button != NULL && button->image[1] != NULL);
        EXPECT(button != NULL && button->width == 70 && button->height == 22);
    }
    menu_close_top(menu);
    EXPECT(menu_open(menu, "MAINMENU") && menu_top(menu)->has_background);
    MenuWidget *campaign = menu_find_widget(menu_top(menu), "startCampaignGame");
    EXPECT(campaign != NULL && campaign->command_count == 4 && campaign->image[0] != NULL && campaign->image[0]->width == 140);
    EXPECT(strcmp(menu_text(menu, campaign->text_id), "Start New Game") == 0);
    MenuWidget *logo = menu_find_widget(menu_top(menu), "duneLogo");
    EXPECT(logo != NULL && logo->frame_count == 72);
    /* the jukebox page lists the music_<stem> titles of the music directory */
    const char *music = getenv("DUNE2000_MUSIC");
    if (music != NULL && music[0] != 0) {
        snprintf(menu->music_directory, sizeof menu->music_directory, "%s", music);
        EXPECT(menu_open(menu, "SOUNDOPTIONS"));
        MenuWidget *tracks = menu_find_widget(menu_top(menu), "musicList");
        EXPECT(tracks != NULL && tracks->entry_count == 15 && strcmp(tracks->entries[0], "The Ambush") == 0);
        EXPECT(strcmp(menu->track_stems[0], "ambush") == 0);
        /* row 8 is "Plotting", but the row-th file of the folder is OPTIONS.AUD,
           which has no music_ text (GetMusicFileName 0x45e8d0); the last row
           (WAITGAME's title) plays SPICESCT.AUD */
        EXPECT(strcmp(menu->track_stems[7], "landsand") == 0);
        EXPECT(strcmp(menu->track_stems[8], "options") == 0);
        EXPECT(strcmp(menu->track_stems[14], "spicesct") == 0);
        menu_close_top(menu);
    }
    menu_free(menu);
    free(menu);

    /* tooltip names: every template's type name has a text.uib entry */
    for (int i = 0; i < t->unit_count; i++) {
        EXPECT(uib_find_key_nocase(&data->text, t->unit_type_names[t->units[i].type_id]) >= 0);
    }
    for (int i = 0; i < t->building_count; i++) {
        EXPECT(uib_find_key_nocase(&data->text, t->building_type_names[t->buildings[i].type_id]) >= 0);
    }
    int light_infantry = uib_find_key_nocase(&data->text, t->unit_type_names[t->units[0].type_id]);
    EXPECT(light_infantry >= 0 && strcmp(data->text.entries[light_infantry].value, "Light Infantry") == 0);
    EXPECT(strcmp(data->text.entries[229].value, "Spice") == 0);    /* the TILEATR terrain text id */
    printf("real data ok: %zu sprites, %zu texts\n", data->sprites.count, data->text.count);
    game_data_free(data);
    free(data);
    return 0;
}
