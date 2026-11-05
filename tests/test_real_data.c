/* Loads an installed copy named by DUNE2000_DATA and checks the shipped values
   that the specification quotes. Skipped (exit 77) without the variable. */
#include "data/game_data.h"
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
    EXPECT(data->vars.harvest_blob_value == 100 && data->vars.starport_frigate_delay == 1500);
    EXPECT(data->sprites.count == 6267 && data->sprite_index.consumed == (int)data->sprites.count);
    EXPECT(data->cursors.count == 265);
    EXPECT(data->text.count == 1255 && data->samples.count == 327 && data->menus.count == 274);
    EXPECT(uib_find_key(&data->samples, "S_LMG") == 0);
    EXPECT(strcmp(data->campaign[1].stem1, "a1v1") == 0 && data->campaign[1].region1 == 7);
    printf("real data ok: %zu sprites, %zu texts\n", data->sprites.count, data->text.count);
    game_data_free(data);
    free(data);
    return 0;
}
