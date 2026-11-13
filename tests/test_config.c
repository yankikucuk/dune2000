/* dune2000.cfg (0x460d90 / 0x461110): the field layout, the defaults, the
   range checks of LoadConfig and a short file keeping the defaults. */
#include "interface/config.h"
#include "test_support.h"

#include <string.h>

#define CONFIG_PATH "test_config.cfg"

int main(void)
{
    test_enter_output_directory();
    GameConfig config;
    config_defaults(&config);
    EXPECT(config.first_run == 1 && config.unit_count == 6 && config.tech_level == 7 && config.starting_credits == 4000);
    EXPECT(config.opponents == 0 && config.game_speed == 75 && config.scroll_size == 20 && config.bits_per_pixel == 16);
    EXPECT(config.player_name[0] == 0);

    /* the name of a new file: the text of key NONAME, found whatever its case (0x4599a5) */
    static UibEntry texts[] = {{"BreakAlly", "declares war on", {0, 0}}, {"NoName", "NONAME", {0, 0}}};
    UibTable text = {NULL, texts, 2};
    config_default_player_name(&config, &text);
    EXPECT(strcmp(config.player_name, "NONAME") == 0);
    UibTable no_text = {NULL, texts, 1};
    config_default_player_name(&config, &no_text);
    EXPECT(config.player_name[0] == 0);
    config_default_player_name(&config, &text);

    /* a round trip is 334 bytes in file order */
    config.first_run = 0;
    config.unit_count = 9;
    config.starting_credits = 6000;
    snprintf(config.player_name, sizeof config.player_name, "Duncan");
    config.player_colour = 5;
    config.game_speed = 50;
    config.bits_per_pixel = 8;
    config.music_volume = 40;
    EXPECT(config_write(CONFIG_PATH, &config));
    FILE *stream = fopen(CONFIG_PATH, "rb");
    EXPECT(stream != NULL);
    uint8_t bytes[400];
    size_t size = fread(bytes, 1, sizeof bytes, stream);
    fclose(stream);
    EXPECT(size == CONFIG_FILE_SIZE);
    EXPECT(bytes[0] == 0 && bytes[1] == 9 && bytes[3] == (6000 & 0xff) && bytes[4] == (6000 >> 8));
    EXPECT(strcmp((const char *)bytes + 8, "Duncan") == 0 && bytes[109] == 5);
    EXPECT(bytes[315] == 50 && bytes[317] == 8 && bytes[325] == 40);
    GameConfig loaded;
    config_defaults(&loaded);
    EXPECT(config_read(CONFIG_PATH, &loaded));
    EXPECT(memcmp(&loaded, &config, sizeof loaded) == 0);

    /* LoadConfig's checks: out-of-range values fall back */
    GameConfig wrong = config;
    wrong.first_run = 7;
    wrong.unit_count = 11;
    wrong.tech_level = 0;
    wrong.starting_credits = 8000;
    wrong.opponents = 6;
    wrong.crates = 2;
    wrong.worms = 4;
    wrong.player_side = 3;
    wrong.player_colour = 8;
    wrong.scroll_size = 41;
    wrong.game_speed = 101;
    wrong.bits_per_pixel = 24;
    wrong.sfx_volume = -1;
    config_check(&wrong);
    EXPECT(wrong.first_run == 1 && wrong.unit_count == 0 && wrong.tech_level == 1 && wrong.starting_credits == 2500);
    EXPECT(wrong.opponents == 1 && wrong.crates == 0 && wrong.worms == 0 && wrong.player_side == 0);
    EXPECT(wrong.player_colour == 0 && wrong.scroll_size == 20 && wrong.game_speed == 100);
    EXPECT(wrong.bits_per_pixel == 16 && wrong.sfx_volume == 100);

    /* a short file: the fields after it keep their defaults */
    stream = fopen(CONFIG_PATH, "wb");
    EXPECT(stream != NULL);
    const uint8_t start[3] = {0, 3, 2};
    fwrite(start, 1, sizeof start, stream);
    fclose(stream);
    config_defaults(&loaded);
    EXPECT(config_read(CONFIG_PATH, &loaded));
    EXPECT(loaded.first_run == 0 && loaded.unit_count == 3 && loaded.tech_level == 2 && loaded.starting_credits == 4000);
    /* a file that ends inside the credits word: its first byte is stored
       over the low byte of the default 4000 (0x0fa0), the high byte stays
       (fread of a short element, 0x460e2e): 0x0f10, inside 2500..7000 */
    stream = fopen(CONFIG_PATH, "wb");
    EXPECT(stream != NULL);
    const uint8_t cut[4] = {0, 3, 2, 0x10};
    fwrite(cut, 1, sizeof cut, stream);
    fclose(stream);
    config_defaults(&loaded);
    EXPECT(config_read(CONFIG_PATH, &loaded));
    EXPECT(loaded.unit_count == 3 && loaded.starting_credits == 0x0f10 && loaded.opponents == 0);
    remove(CONFIG_PATH);
    EXPECT(!config_read(CONFIG_PATH, &loaded));

    printf("config ok\n");
    return 0;
}
