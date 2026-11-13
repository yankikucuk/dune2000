/* Synthetic fixtures for the fixed tables (spec 2.2 .. 2.7, 3.3, 11.1). */
#include "data/game_tables.h"
#include "data/mission_file.h"
#include "data/templates.h"
#include "data/uib.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

static void put_i32(uint8_t *p, int32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static void put_u16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

static void test_vars(void)
{
    uint8_t bytes[80] = {0};
    put_i32(bytes + 0x04, 100);
    bytes[0x41] = 5;
    put_i32(bytes + 0x48, 1000);
    GameVars vars;
    EXPECT(vars_parse(bytes, sizeof bytes, &vars));
    EXPECT(vars.harvest_blob_value == 100 && vars.number_of_crates == 5 && vars.crate_cash == 1000);
    EXPECT(!vars_parse(bytes, 79, &vars));
}

static void test_armour(void)
{
    uint8_t bytes[2702] = {0};
    bytes[20 * 3 + 4] = 150;              /* warhead 3 vs class 4 */
    put_i32(bytes + 20 * 3 + 0x0c, 16);
    memcpy(bytes + 600 + 3 * 50, "W_TEST", 7);
    memcpy(bytes + 2100 + 4 * 50, "LIGHT", 6);
    bytes[2700] = 4; bytes[2701] = 5;
    ArmourTable armour;
    EXPECT(armour_parse(bytes, sizeof bytes, &armour));
    EXPECT(armour.percent[3][4] == 150 && armour.radius[3] == 16);
    EXPECT(strcmp(armour.warhead_name[3], "W_TEST") == 0 && strcmp(armour.class_name[4], "LIGHT") == 0);
    EXPECT(armour.warhead_count == 4 && armour.class_count == 5);
}

static void test_templates(void)
{
    uint8_t *bytes = calloc(TEMPLATES_FILE_SIZE, 1);
    uint8_t *unit = bytes + 256 * 2;
    unit[0x01] = 9; unit[0x02] = 4; put_i32(unit + 0x04, 600); put_i32(unit + 0x08, 64 << 10);
    unit[0x0c] = 7; unit[0x2d] = KIND_HARVESTER; put_i32(unit + 0x28, -1);
    bytes[0x0b084] = 3;                               /* unit count */
    memcpy(bytes + 0x1e6b4 + 9 * 50, "COMBAT_TANK", 12);
    bytes[0x20813] = 24;                              /* unit type name count */
    uint8_t *building = bytes + 0x03c00 + 268 * 5;
    put_i32(building, 1000); building[0x5c] = 4; building[0x88] = 7; put_i32(building + 0x50, 0x33);
    bytes[0x0b473] = 6;
    memcpy(bytes + 0x1f26c + 7 * 50, "REFINERY", 9);
    bytes[0x20812] = 24;
    uint8_t *bullet = bytes + 0x0a4b0 + 28 * 1;
    put_i32(bullet + 0x04, 125); bullet[0x15] = 2; put_i32(bullet + 0x18, 160);
    memcpy(bytes + 0x1643c + 50, "LMG", 4);
    bytes[0x0b28e] = 2;
    Templates *t = calloc(1, sizeof *t);
    EXPECT(templates_parse(bytes, TEMPLATES_FILE_SIZE, t));
    EXPECT(t->unit_count == 3 && t->units[2].hit_points == 600 && t->units[2].speed == 65536);
    EXPECT(t->units[2].special_kind == KIND_HARVESTER && t->units[2].factory_type == -1);
    EXPECT(strcmp(t->units[2].type_name, "COMBAT_TANK") == 0);
    EXPECT(templates_find_unit_type(t, "COMBAT_TANK") == 9);
    EXPECT(t->buildings[5].kind == 4 && t->buildings[5].footprint == 0x33);
    EXPECT(strcmp(t->buildings[5].type_name, "REFINERY") == 0);
    EXPECT(t->bullets[1].damage == 125 && t->bullets[1].warhead == 2 && t->bullets[1].range == 160);
    EXPECT(templates_find_bullet(t, "LMG") == 1);
    EXPECT(!templates_parse(bytes, TEMPLATES_FILE_SIZE - 1, t));
    free(t);
    free(bytes);
}

static void test_mission(void)
{
    /* 0x1800 bytes longer, like _TESTH.MIS: only the first 68 066 count */
    uint8_t *bytes = calloc(MISSION_FILE_SIZE + 0x1800, 1);
    bytes[0] = 7;                             /* tech of side 0 */
    put_i32(bytes + 8 + 4, 5000);             /* cash of side 1 */
    bytes[0x50 + 1] = 2;                      /* side 1 is Ordos */
    bytes[0x58 + 7608 + 0x1d45] = 1;          /* side 1 RebuildBuildings */
    bytes[0x0ee18 + 1 * 8 + 0] = 1;           /* side 1 hostile to side 0 */
    uint8_t *event = bytes + 0x0ee58 + 72 * 2;
    put_i32(event, 10); put_i32(event + 4, 12); event[0x0d] = 14; event[0x0e] = 3; event[0x0f] = 1;
    event[0x11] = 2;                          /* ALLEGIANCE value */
    put_i32(event + 0x44, 596);               /* SHOWMESSAGE text id (0x43be88) */
    event[0x13] = 0xff;                       /* condition index -1: a signed byte (0x43b97f movsx) */
    event[0x2f + 20] = 9;                     /* the 21st unit slot */
    uint8_t *condition = bytes + 0x10058 + 28 * 1;
    put_i32(condition, 300); condition[0x19] = 3; condition[0x1b] = 1;
    memcpy(bytes + 0x10598, "BLOXTREE", 9);
    bytes[0x10728] = 3; bytes[0x10729] = 2;
    put_i32(bytes + 0x1072a, -1);
    MissionFile *m = calloc(1, sizeof *m);
    EXPECT(!mission_parse(bytes, MISSION_FILE_SIZE - 1, m));
    EXPECT(mission_parse(bytes, MISSION_FILE_SIZE + 0x1800, m));
    EXPECT(m->tech_level[0] == 7 && m->starting_cash[1] == 5000 && m->house[1] == 2);
    EXPECT(opponent_u8(m, 1, 0x1d45) == 1 && m->diplomacy[1][0] == 1);
    EXPECT(m->events[2].x == 10 && m->events[2].action == 14 && m->events[2].unit_count == 3);
    EXPECT(m->events[2].allegiance == 2 && m->events[2].message_id == 596);
    EXPECT(m->events[2].condition[0] == -1 && m->events[2].unit[20] == 9);
    EXPECT(m->conditions[1].timer == 300 && m->conditions[1].type == 3);
    EXPECT(strcmp(m->tileset, "BLOXTREE") == 0 && m->event_count == 3 && m->timer == -1);
    free(m);
    free(bytes);
}

static void test_uib(void)
{
    uint8_t bytes[64];
    size_t n = 0;
    put_i32(bytes, 2); n += 4;
    put_u16(bytes + n, 6); n += 2; memcpy(bytes + n, "Abort", 6); n += 6;
    put_u16(bytes + n, 4); n += 2; memcpy(bytes + n, "Yes", 4); n += 4;
    put_u16(bytes + n, 3); n += 2; memcpy(bytes + n, "Ok", 3); n += 3;
    put_u16(bytes + n, 3); n += 2; memcpy(bytes + n, "OK", 3); n += 3;
    UibTable table;
    EXPECT(uib_parse(bytes, n, UIB_STRINGS, &table));
    EXPECT(table.count == 2 && strcmp(table.entries[1].value, "OK") == 0);
    EXPECT(uib_find_key_nocase(&table, "abort") == 0 && uib_find_key(&table, "abort") == -1);
    uib_free(&table);
    EXPECT(!uib_parse(bytes, n - 1, UIB_STRINGS, &table));
}

int main(void)
{
    test_vars();
    test_armour();
    test_templates();
    test_mission();
    test_uib();
    return 0;
}
