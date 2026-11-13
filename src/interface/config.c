#include "interface/config.h"
#include "core/text.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

void config_defaults(GameConfig *config)
{
    memset(config, 0, sizeof *config);
    config->first_run = 1;           /* byte 0x4e1c58 ships as 1 */
    config->unit_count = 6;          /* 0x45971c */
    config->tech_level = 7;          /* 0x45972f */
    config->starting_credits = 4000; /* 0x459746 */
    config->network_byte = 1;        /* byte 0x4e3088 ships as 1 */
    config->scroll_size = 20;        /* dword 0x4e6cf0 ships as 20 */
    config->game_speed = 75;         /* word 0x4ddcd0 ships as 75 */
    config->bits_per_pixel = 16;     /* dword 0x4e6cdc ships as 16 */
    config->sfx_volume = 100;
    config->music_volume = 100;
    config->network_tail[0] = 1;     /* bytes 0x4e498c and 0x4e4990 ship as 1 */
    config->network_tail[1] = 1;
}

void config_default_player_name(GameConfig *config, const UibTable *text)
{
    int id = uib_find_key_nocase(text, "NONAME");
    const char *name = id >= 0 && text->entries[id].value != NULL ? text->entries[id].value : "";
    snprintf(config->player_name, sizeof config->player_name, "%s", name);
}

void config_check(GameConfig *config)
{
    if (config->first_run > 1) config->first_run = 1;
    if (config->unit_count > 10) config->unit_count = 0;
    if (config->tech_level < 1 || config->tech_level > 7) config->tech_level = 1;
    if (config->starting_credits < 2500 || config->starting_credits > 7000) config->starting_credits = 2500;
    if (config->opponents > 5) config->opponents = 1;
    if (config->crates > 1) config->crates = 0;
    if (config->worms > 3) config->worms = 0;
    if (config->player_side > 2) config->player_side = 0;
    if (config->player_colour > 7) config->player_colour = 0;
    if (config->scroll_size < 4 || config->scroll_size > 40) config->scroll_size = 20;
    if (config->game_speed > 100) config->game_speed = 100;
    if (config->bits_per_pixel != 8 && config->bits_per_pixel != 16) config->bits_per_pixel = 16;
    if (config->sfx_volume < 0 || config->sfx_volume > 100) config->sfx_volume = 100;
    if (config->music_volume < 0 || config->music_volume > 100) config->music_volume = 100;
}

/* The fields in file order with their sizes (the fread / fwrite pairs). */
typedef struct ConfigField {
    size_t offset, size;
} ConfigField;

#define FIELD(name) {offsetof(GameConfig, name), sizeof(((GameConfig *)0)->name)}

static const ConfigField FIELDS[] = {
    FIELD(first_run), FIELD(unit_count), FIELD(tech_level), FIELD(starting_credits), FIELD(opponents),
    FIELD(crates), FIELD(worms), FIELD(player_name), FIELD(player_side), FIELD(player_colour),
    FIELD(network_text1), FIELD(network_text2), FIELD(network_byte), FIELD(scroll_size), FIELD(game_speed),
    FIELD(bits_per_pixel), FIELD(sfx_volume), FIELD(music_volume), FIELD(network_tail),
};

/* Multi-byte fields are little endian in the file whatever the host. */
static void field_from_bytes(void *field, size_t size, const uint8_t *bytes)
{
    if (size == 2) {
        uint16_t value = (uint16_t)(bytes[0] | bytes[1] << 8);
        memcpy(field, &value, 2);
    } else if (size == 4) {
        uint32_t value = (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
        memcpy(field, &value, 4);
    } else {
        memcpy(field, bytes, size);
    }
}

static void field_to_bytes(const void *field, size_t size, uint8_t *bytes)
{
    if (size == 2 || size == 4) {
        uint32_t value = 0;
        if (size == 2) {
            uint16_t half;
            memcpy(&half, field, 2);
            value = half;
        } else {
            memcpy(&value, field, 4);
        }
        for (size_t i = 0; i < size; i++) bytes[i] = (uint8_t)(value >> (8 * i));
    } else {
        memcpy(bytes, field, size);
    }
}

bool config_read(const char *path, GameConfig *config)
{
    FILE *stream = fopen(path, "rb");
    if (stream == NULL) return false;
    uint8_t bytes[CONFIG_STRING_LENGTH];
    for (size_t i = 0; i < sizeof FIELDS / sizeof FIELDS[0]; i++) {
        /* 0x460dfb: fread of a short file stores the bytes it got over the
           field's first bytes and leaves the rest as it was; the later
           fields read nothing */
        uint8_t *field = (uint8_t *)config + FIELDS[i].offset;
        field_to_bytes(field, FIELDS[i].size, bytes);
        size_t got = fread(bytes, 1, FIELDS[i].size, stream);
        if (got == 0) break;
        field_from_bytes(field, FIELDS[i].size, bytes);
        if (got != FIELDS[i].size) break;
    }
    fclose(stream);
    config->player_name[CONFIG_STRING_LENGTH - 1] = 0;
    config->network_text1[CONFIG_STRING_LENGTH - 1] = 0;
    config->network_text2[CONFIG_STRING_LENGTH - 1] = 0;
    config_check(config);
    return true;
}

bool config_write(const char *path, const GameConfig *config)
{
    FILE *stream = fopen(path, "wb");
    if (stream == NULL) return false;
    bool ok = true;
    uint8_t bytes[CONFIG_STRING_LENGTH];
    for (size_t i = 0; i < sizeof FIELDS / sizeof FIELDS[0]; i++) {
        field_to_bytes((const uint8_t *)config + FIELDS[i].offset, FIELDS[i].size, bytes);
        ok &= fwrite(bytes, 1, FIELDS[i].size, stream) == FIELDS[i].size;
    }
    ok &= fclose(stream) == 0;
    return ok;
}

void config_to_menu(const GameConfig *config, MenuSystem *menu)
{
    menu_set_int(menu, "gNetUnitCount", config->unit_count);
    menu_set_int(menu, "gNetTechLevel", config->tech_level);
    menu_set_int(menu, "gNetStartingCredits", config->starting_credits);
    menu_set_int(menu, "gNetAIPlayers", config->opponents);
    menu_set_int(menu, "gNetCrates", config->crates);
    menu_set_int(menu, "gNetWorms", config->worms);
    menu_set_int(menu, "gNetPlayerSide", config->player_side);
    menu_set_int(menu, "gNetPlayerColour", config->player_colour);
    menu_set_int(menu, "gScrollSize", config->scroll_size);
    menu_set_int(menu, "gLimitedModelPct", config->game_speed);
    menu_set_int(menu, "gGameBitsPerPixel", config->bits_per_pixel);
    menu_set_int(menu, "gSFXVolume", config->sfx_volume);
    menu_set_int(menu, "gCDVolume", config->music_volume);
    snprintf(menu->player_name, sizeof menu->player_name, "%s", config->player_name);
    menu_set_string(menu, "gNetPlayerName", config->player_name);
}

void config_from_menu(GameConfig *config, MenuSystem *menu)
{
    config->unit_count = (uint8_t)menu_get_int(menu, "gNetUnitCount");
    config->tech_level = (uint8_t)menu_get_int(menu, "gNetTechLevel");
    config->starting_credits = (uint16_t)menu_get_int(menu, "gNetStartingCredits");
    config->opponents = (uint8_t)menu_get_int(menu, "gNetAIPlayers");
    config->crates = (uint8_t)menu_get_int(menu, "gNetCrates");
    config->worms = (uint8_t)menu_get_int(menu, "gNetWorms");
    config->player_side = (uint8_t)menu_get_int(menu, "gNetPlayerSide");
    config->player_colour = (uint8_t)menu_get_int(menu, "gNetPlayerColour");
    config->scroll_size = menu_get_int(menu, "gScrollSize");
    config->game_speed = (uint16_t)menu_get_int(menu, "gLimitedModelPct");
    config->bits_per_pixel = menu_get_int(menu, "gGameBitsPerPixel");
    config->sfx_volume = menu_get_int(menu, "gSFXVolume");
    config->music_volume = menu_get_int(menu, "gCDVolume");
    const char *name = menu_get_string(menu, "gNetPlayerName");
    text_copy(config->player_name, sizeof config->player_name, name != NULL ? name : menu->player_name);
}
