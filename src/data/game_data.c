#include "data/game_data.h"
#include "data/file_bytes.h"

#include <stdio.h>
#include <string.h>

void game_data_path(const GameData *data, const char *relative, char *out, size_t out_size)
{
    file_path_join(out, out_size, data->directory, relative);
}

typedef bool (*TableParser)(const uint8_t *bytes, size_t size, void *out);

static bool load_table(GameData *data, const char *relative, TableParser parser, void *out,
                       char *error, size_t error_size)
{
    char path[1200];
    game_data_path(data, relative, path, sizeof path);
    FileBytes file;
    if (!file_bytes_read(path, &file)) {
        snprintf(error, error_size, "cannot read %s", path);
        return false;
    }
    bool ok = parser(file.bytes, file.size, out);
    file_bytes_free(&file);
    if (!ok) {
        snprintf(error, error_size, "unexpected layout in %s", path);
    }
    return ok;
}

/* Adapters so every parser shares the TableParser signature. */
static bool parse_palette(const uint8_t *b, size_t s, void *o) { return palette_parse(b, s, o); }
static bool parse_templates(const uint8_t *b, size_t s, void *o) { return templates_parse(b, s, o); }
static bool parse_armour(const uint8_t *b, size_t s, void *o) { return armour_parse(b, s, o); }
static bool parse_speed(const uint8_t *b, size_t s, void *o) { return speed_parse(b, s, o); }
static bool parse_vars(const uint8_t *b, size_t s, void *o) { return vars_parse(b, s, o); }
static bool parse_tile_data(const uint8_t *b, size_t s, void *o) { return tile_data_parse(b, s, o); }
static bool parse_smoke(const uint8_t *b, size_t s, void *o) { return smoke_parse(b, s, o); }
static bool parse_techpos(const uint8_t *b, size_t s, void *o) { return techpos_parse(b, s, o); }
static bool parse_colours(const uint8_t *b, size_t s, void *o) { return colours_parse(b, s, o); }
static bool parse_font_map(const uint8_t *b, size_t s, void *o) { return font_map_parse(b, s, o); }
static bool parse_circles(const uint8_t *b, size_t s, void *o) { return circles_parse(b, s, o); }
static bool parse_campaign(const uint8_t *b, size_t s, void *o) { return campaign_parse(b, s, o); }
static bool parse_resource(const uint8_t *b, size_t s, void *o) { return resource_parse(b, s, o); }
static bool parse_uib_strings(const uint8_t *b, size_t s, void *o) { return uib_parse(b, s, UIB_STRINGS, o); }
static bool parse_uib_menus(const uint8_t *b, size_t s, void *o) { return uib_parse(b, s, UIB_MENUS, o); }
static bool parse_uib_colours(const uint8_t *b, size_t s, void *o) { return uib_parse(b, s, UIB_COLOURS, o); }

bool game_data_load(GameData *data, const char *directory, char *error, size_t error_size)
{
    memset(data, 0, sizeof *data);
    snprintf(data->directory, sizeof data->directory, "%s", directory);
    error[0] = 0;
    const struct { const char *file; TableParser parser; void *out; } tables[] = {
        {"bin/PALETTE.BIN", parse_palette, &data->palette},
        {"bin/Templates.bin", parse_templates, &data->templates},
        {"bin/ARMOUR.BIN", parse_armour, &data->armour},
        {"bin/SPEED.BIN", parse_speed, &data->speed},
        {"bin/VARS.BIN", parse_vars, &data->vars},
        {"bin/TILEDATA.BIN", parse_tile_data, &data->tile_data},
        {"bin/BUILEXP.BIN", parse_smoke, data->smoke},
        {"bin/TECHPOS.BIN", parse_techpos, data->starting_units},
        {"bin/COLOURS.BIN", parse_colours, data->house_colours},
        {"bin/FONT.BIN", parse_font_map, data->font_map},
        {"bin/CIRCLES.BIN", parse_circles, &data->circles},
        {"UI_DATA/campaign.uib", parse_campaign, data->campaign},
        {"DATA.R8", parse_resource, &data->sprites},
        {"MOUSE.R8", parse_resource, &data->cursors},
        {"UI_DATA/text.uib", parse_uib_strings, &data->text},
        {"UI_DATA/samples.uib", parse_uib_strings, &data->samples},
        {"UI_DATA/menus.uib", parse_uib_menus, &data->menus},
        {"UI_DATA/colours.uib", parse_uib_colours, &data->colours},
    };
    for (size_t i = 0; i < sizeof tables / sizeof tables[0]; i++) {
        if (!load_table(data, tables[i].file, tables[i].parser, tables[i].out, error, error_size)) {
            game_data_free(data);
            return false;
        }
    }
    /* the 16-bit sets are optional: without them the 16-bit mode uses the 8-bit pictures */
    char path[1100];
    game_data_path(data, "DATA.R16", path, sizeof path);
    if (!resource_load_file(path, &data->sprites16) || data->sprites16.count != data->sprites.count) resource_free(&data->sprites16);
    game_data_path(data, "MOUSE.R16", path, sizeof path);
    if (!resource_load_file(path, &data->cursors16) || data->cursors16.count != data->cursors.count) resource_free(&data->cursors16);
    if (!sprite_index_build(&data->sprite_index, &data->templates, &data->sprites)) {
        snprintf(error, error_size, "DATA.R8 has fewer entries than Templates.bin requires");
        game_data_free(data);
        return false;
    }
    return true;
}

void game_data_free(GameData *data)
{
    resource_free(&data->sprites);
    resource_free(&data->cursors);
    resource_free(&data->sprites16);
    resource_free(&data->cursors16);
    uib_free(&data->text);
    uib_free(&data->samples);
    uib_free(&data->menus);
    uib_free(&data->colours);
}

const Resource *game_data_sprites(const GameData *data, bool true_colour)
{
    return true_colour && data->sprites16.count > 0 ? &data->sprites16 : &data->sprites;
}

const Resource *game_data_cursors(const GameData *data, bool true_colour)
{
    return true_colour && data->cursors16.count > 0 ? &data->cursors16 : &data->cursors;
}
