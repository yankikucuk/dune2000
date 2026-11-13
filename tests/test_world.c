/* World milestone: random numbers, the side pool, credits, shroud, the
   specials table, explosions and bullets (spec 6.3 .. 6.11, 8.3, 8.6). */
#include "core/building.h"
#include "core/bullet.h"
#include "core/credits.h"
#include "core/explosion.h"
#include "core/shroud.h"
#include "core/unit.h"
#include "core/orders.h"
#include "core/radar.h"
#include "core/world.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

/* ColourToPixel16 on the 5:5:5 frame. */
static uint16_t rgb15_of(int red, int green, int blue)
{
    return (uint16_t)(((red >> 3) << 10) | ((green >> 3) << 5) | (blue >> 3));
}

static void test_rng(void)
{
    Rng rng;
    rng_seed(&rng, 1);
    /* the well-known sequence of the C runtime generator seeded with 1 */
    EXPECT(rng_next(&rng) == 41 && rng_next(&rng) == 18467 && rng_next(&rng) == 6334 && rng_next(&rng) == 26500);
}

static void test_facing(void)
{
    EXPECT(facing_towards(10, 10, 10, 0) == 0);     /* up */
    EXPECT(facing_towards(10, 10, 20, 10) == 8);    /* right */
    EXPECT(facing_towards(10, 10, 10, 20) == 16);   /* down */
    EXPECT(facing_towards(10, 10, 0, 10) == 24);    /* left */
    EXPECT(facing_towards(10, 10, 20, 0) == 4);     /* up-right */
    EXPECT(facing_towards(0, 0, 0, 0) == 0);
}

static void test_trig(void)
{
    TrigTables *trig = malloc(sizeof *trig);
    trig_init(trig);
    EXPECT(trig->sine[0][100] == 0 && trig->cosine[0][100] == 100 * 2048);
    EXPECT(trig->sine[8][100] == 100 * 2048 && trig->cosine[16][100] == -100 * 2048);
    EXPECT((trig->sine[4][4] + 0x7ff) >> 11 == 3);   /* 4 * sin(45 deg) = 2.83, rounded up */
    free(trig);
}

static void test_pool(void)
{
    Side *side = malloc(sizeof *side);
    side_create(side, 3, 1);
    EXPECT(side->active && side->index == 3 && side->house == 1 && side->free_count == SIDE_POOL_SIZE);
    uint16_t first = side_allocate(side, OBJECT_UNIT);
    uint16_t second = side_allocate(side, OBJECT_UNIT);
    uint16_t bullet = side_allocate(side, OBJECT_BULLET);
    EXPECT(first == 999 && second == 998 && bullet == 997);   /* the allocator pops the tail */
    EXPECT(side_first(side, OBJECT_UNIT) == first && side_object(side, first)->next == second);
    EXPECT(side->lists[OBJECT_UNIT].count == 2 && side->lists[OBJECT_BULLET].tail == bullet);
    side_release(side, first);
    EXPECT(side_first(side, OBJECT_UNIT) == second && side_object(side, second)->previous == NO_OBJECT);
    EXPECT(side_allocate(side, OBJECT_EXPLOSION) == first);   /* freed records are reused first */
    while (side_allocate(side, OBJECT_UNIT) != NO_OBJECT) {
    }
    EXPECT(side->free_count == 0 && side->lists[OBJECT_UNIT].count == 998);
    free(side);
}

static void test_credits(void)
{
    Side *side = malloc(sizeof *side);
    side_create(side, 0, 0);
    side->spice = 300;
    side->cash = 500;
    EXPECT(!credits_take(side, 801));
    EXPECT(credits_take(side, 400) && side->spice_drip == -300 && side->cash_drip == -100);
    credits_update_drip(side);
    EXPECT(side->spice == 275 && side->cash == 475);   /* step = max(10, 400 / 16) = 25 */
    for (int i = 0; i < 40; i++) {
        credits_update_drip(side);
    }
    EXPECT(side->spice == 0 && side->cash == 400 && side->spice_drip == 0 && side->cash_drip == 0);
    /* opposite drips cancel first by moving real money between the pools
       (0x455790): the spice payment of 10 is taken from cash's income */
    side->spice = 50;
    credits_add_cash(side, 30);
    credits_add_spice(side, -10);
    EXPECT(credits_update_drip(side) == 1);
    EXPECT(side->cash == 420 && side->spice == 40 && side->cash_drip == 10 && side->spice_drip == 0);
    /* a cash payment against spice income: the income lands in spice */
    side->cash_drip = -20;
    side->spice_drip = 50;
    EXPECT(credits_update_drip(side) == 1);
    EXPECT(side->cash == 400 && side->spice == 70 && side->cash_drip == 0 && side->spice_drip == 20);
    /* both pools moving: two money ticks */
    side->cash_drip = 15;
    side->spice_drip = 15;
    EXPECT(credits_update_drip(side) == 2);
    /* silo overflow (0x432a32): income dropped, a payment keeps spice + drip */
    Templates *templates = calloc(1, sizeof *templates);
    side->spice = 120;
    side->spice_drip = -30;
    credits_update_capacity(side, templates);
    EXPECT(side->spice == 0 && side->spice_drip == 90);
    side->spice = 120;
    side->spice_drip = 30;
    credits_update_capacity(side, templates);
    EXPECT(side->spice == 0 && side->spice_drip == 0);
    free(templates);
    EXPECT(credits_cost_percent(0) == 75 && credits_cost_percent(2) == 125 && credits_speed_percent(2) == 75);
    free(side);
}

static GameData *make_data(void)
{
    GameData *data = calloc(1, sizeof *data);
    /* circle masks of CIRCLES.BIN: 0 inside, 0xff outside; radius 1 = a plus */
    int offset = 0;
    for (int r = 0; r < 8; r++) {
        data->circles.offset[r] = offset;
        int d = 2 * r + 1;
        for (int row = 0; row < d; row++) {
            for (int col = 0; col < d; col++) {
                int dx = col - r, dy = row - r;
                data->circles.pixels[offset + row * d + col] = (dx * dx + dy * dy <= r * r) ? 0 : 0xff;
            }
        }
        offset += d * d;
    }
    data->templates.explosion_frames[5] = 3;
    data->templates.bullets[7].speed = 8 << 16;
    data->templates.bullets[7].hit_explosion = 5;
    data->templates.bullet_facing_frames[7] = 1;
    data->templates.special_ids[SPECIAL_ID_SPICE_BULLET] = 7;
    data->templates.special_ids[SPECIAL_ID_BLOOM_EXPLOSION] = 5;
    data->templates.explosion_frames[5] = 3;
    data->vars.number_of_crates = 0;
    return data;
}

static World *make_world(GameData *data, int size)
{
    World *world = calloc(1, sizeof *world);
    world_init(world, data, 1);
    world->map.width = size;
    world->map.height = size;
    for (int i = 0; i < size * size; i++) {
        world->map.cells[i].flags = CELL_SAND | CELL_WALK_ON | CELL_DRIVE_ON | CELL_BUILD_ON;
        world->map.cells[i].shroud = SHROUD_INITIAL;
    }
    return world;
}

static void test_shroud(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 12);
    world_start(world, NULL, 0, GAME_SKIRMISH, 1);
    shroud_reveal_circle(&world->map, &data->circles, 5, 5, 1, &world->radar);
    EXPECT(shroud_is_revealed(map_cell(&world->map, 5, 5)) && shroud_is_revealed(map_cell(&world->map, 4, 5)));
    EXPECT(!shroud_is_revealed(map_cell(&world->map, 4, 4)));
    /* the diagonal neighbour of a plus has hidden cells on every side but one corner */
    unsigned shape = map_cell(&world->map, 4, 4)->shroud & 0xf;
    EXPECT(shape >= 2 && shape <= 15);
    EXPECT(shroud_is_hidden(map_cell(&world->map, 0, 0)));
    EXPECT(world->radar.visible[5 * 12 + 5] == world->radar.colours.sand.index && world->radar.visible[0] == 0);
    /* 0x434bd1: an already revealed cell of the rectangle has its radar
       pixel copied again, a fully hidden one (shape 1) not */
    world->radar.full[5 * 12 + 5] = 77;
    world->radar.full[0] = 78;
    shroud_recompute_edges(&world->map, 0, 0, 6, 6, &world->radar);
    EXPECT(world->radar.visible[5 * 12 + 5] == 77 && world->radar.visible[0] == 0);
    shroud_reveal_all(&world->map, &world->radar);
    EXPECT(shroud_is_revealed(map_cell(&world->map, 0, 0)) && world->radar.visible[0] == 78);
    free(world);
    free(data);
}

/* The radar images (09 radar.md, 0x44b040 .. 0x44b220): the colours of
   both depths, the repaint that blanks the shown images, and the two
   pixel setters with their different tests. */
static void test_radar_images(void)
{
    GameData *data = make_data();
    for (int colour = 0; colour < 8; colour++) {
        for (int entry = 0; entry < 16; entry++) data->house_colours[colour][entry] = (uint16_t)(colour * 100 + entry);
    }
    World *world = make_world(data, 12);
    world->sides[3].colour = 5;
    world_start(world, NULL, 0, GAME_SKIRMISH, 1);
    Radar *radar = &world->radar;
    /* 0x44b090: 8-bit colour * 16 - 0x78, 16-bit word 8 of the ramp */
    EXPECT(radar->colours.side[3].index == (uint8_t)(world->sides[3].colour * 16 - 0x78));
    EXPECT(radar->colours.side[3].pixel == data->house_colours[world->sides[3].colour][8]);
    /* 0x432aa0: the 16-bit colours from the 8-bit levels */
    EXPECT(radar->colours.sand.pixel == rgb15_of(30, 30, 30) && radar->colours.spice.pixel == rgb15_of(100, 100, 100));
    EXPECT(radar->colours.drive_on.pixel == rgb15_of(60, 50, 50) && radar->colours.rock.pixel == rgb15_of(70, 70, 70));
    /* 0x44b220: a revealed cell is blank on the shown images after the repaint */
    map_cell(&world->map, 2, 2)->shroud = 0;
    radar_rebuild(radar, &world->map);
    EXPECT(radar->visible[2 * 12 + 2] == 0 && radar->visible16[2 * 12 + 2] == 0);
    EXPECT(radar->full[2 * 12 + 2] == radar->colours.sand.index && radar->full16[2 * 12 + 2] == radar->colours.sand.pixel);
    /* an edge cell copied by the shroud code: 8-bit tests the shroud byte
       (not 0: the shown pixel stays), 16-bit the shown pixel (not black:
       it follows) */
    map_cell(&world->map, 3, 3)->shroud = 0x25;
    radar_copy_visible(radar, 3, 3);
    radar_set_pixel_colour(radar, &world->map, 3, 3, radar->colours.spice);
    EXPECT(radar->visible[3 * 12 + 3] == radar->colours.sand.index && radar->visible16[3 * 12 + 3] == radar->colours.spice.pixel);
    EXPECT(radar->full[3 * 12 + 3] == radar->colours.spice.index && radar->full16[3 * 12 + 3] == radar->colours.spice.pixel);
    /* a revealed cell never copied: 8-bit shows the change, 16-bit (still black) not */
    radar_set_pixel_colour(radar, &world->map, 2, 2, radar->colours.spice);
    EXPECT(radar->visible[2 * 12 + 2] == radar->colours.spice.index && radar->visible16[2 * 12 + 2] == 0);
    /* the load (0x429f54): only cells with shroud byte 0 come back */
    uint8_t side_colour[SIDE_COUNT];
    for (int side = 0; side < SIDE_COUNT; side++) side_colour[side] = world->sides[side].colour;
    radar_reload(radar, &world->map, &data->palette, (const uint16_t (*)[16])data->house_colours, side_colour);
    EXPECT(radar->visible16[2 * 12 + 2] == radar->colours.sand.pixel && radar->visible16[3 * 12 + 3] == 0);
    free(world);
    free(data);
}

static void test_specials_and_bullets(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 16);
    map_cell(&world->map, 8, 8)->special = 42;      /* bloom with 10 bursts */
    map_cell(&world->map, 2, 2)->special = 2;       /* thick spice */
    world_start(world, NULL, 0, GAME_SKIRMISH, 1);
    /* the thick cell's 0x2ed is replaced by the fitting at the end of Setup (0x452a95) */
    static const uint16_t thick_tiles[4] = {300, 301, 320, 321};
    EXPECT(map_spice_level(map_cell(&world->map, 2, 2)) == 4 &&
           map_cell(&world->map, 2, 2)->tile == thick_tiles[world->spice_pattern[2 * 8 + 2]]);
    const SpecialEntry *bloom = &world->specials.entries[0];
    EXPECT(bloom->active && bloom->stage == 7 && bloom->bursts_left == 10 && bloom->x == 8);
    EXPECT(map_cell(&world->map, 8, 8)->flags & CELL_SPECIAL);
    /* a bloom only matures once the spice above it is gone (cell free of 0x7003f8) */
    map_cell(&world->map, 8, 8)->flags &= ~(uint32_t)CELL_SPICE_MASK;
    int ticks = 0;
    while (bloom->stage < 10 && ticks < 20000) {
        world_tick(world);
        ticks++;
    }
    EXPECT(bloom->stage == 10 && world->sides[0].lists[OBJECT_EXPLOSION].count >= 0);
    int before = world->sides[0].lists[OBJECT_BULLET].count;
    while (bloom->stage == 10 && ticks < 40000) {
        world_tick(world);
        ticks++;
    }
    EXPECT(bloom->stage == 7 && bloom->bursts_left == 9);
    (void)before;
    /* bullets fly, land and seed spice within a few hundred ticks */
    for (int i = 0; i < 400; i++) {
        world_tick(world);
    }
    int spice_cells = 0;
    for (int i = 0; i < 16 * 16; i++) {
        if (world->map.cells[i].flags & CELL_SPICE_MASK) {
            spice_cells++;
        }
    }
    EXPECT(spice_cells > 1);
    EXPECT(world->sides[0].lists[OBJECT_BULLET].count == 0);
    EXPECT(world->ticks == (uint32_t)ticks + 400);
    free(world);
    free(data);
}

/* Setup fits every spice cell to the spice round it (0x452a95 calls
   0x4368e0 on the whole map): a thin cell takes word 0x4dadd0[mask] of its
   spice neighbours, a neighbour off the map counting as spice, and a bloom
   cell (level 2) is fitted like thin spice. The fitting leaves the radar
   alone. */
static void test_spice_fitted_at_start(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 16);
    map_cell(&world->map, 0, 0)->special = 1;       /* alone in the corner: mask 0x2f */
    map_cell(&world->map, 5, 5)->special = 1;       /* alone: mask 0 */
    for (int y = 10; y <= 12; y++) {
        for (int x = 10; x <= 12; x++) map_cell(&world->map, x, y)->special = 1;
    }
    map_cell(&world->map, 13, 11)->special = 2;     /* thick, counts as a spice neighbour of (12, 11) */
    map_cell(&world->map, 8, 2)->special = 41;      /* bloom */
    world_start(world, NULL, 0, GAME_SKIRMISH, 1);
    EXPECT(map_cell(&world->map, 0, 0)->tile == 763);
    EXPECT(map_cell(&world->map, 5, 5)->tile == 794);
    EXPECT(map_cell(&world->map, 11, 11)->tile == 793);    /* surrounded: mask 0xff */
    EXPECT(map_cell(&world->map, 10, 10)->tile == 760);    /* right, below and below right: mask 0xd0 */
    EXPECT(map_cell(&world->map, 12, 11)->tile == 784);    /* mask 0x7b, the thick cell on the right included */
    EXPECT(map_cell(&world->map, 8, 2)->tile == 794 && (map_cell(&world->map, 8, 2)->flags & CELL_SPECIAL));
    EXPECT(map_cell(&world->map, 6, 6)->tile == 0);        /* sand keeps its tile */
    world->radar.full[5 * 16 + 5] = 0xaa;
    spice_redraw_tiles(world, 0, 0, 15, 15);
    EXPECT(world->radar.full[5 * 16 + 5] == 0xaa);
    free(world);
    free(data);
}

static void test_explosion(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 4);
    world_start(world, NULL, 0, GAME_SKIRMISH, 1);
    uint16_t index = explosion_spawn(world, 2, 5, 32 << 16, 32 << 16, 0, 0, 0, 0, 0);
    EXPECT(index != NO_OBJECT && explosion_spawn(world, 2, 64, 0, 0, 0, 0, 0, 0, 0) == NO_OBJECT);
    Side *side = &world->sides[2];
    GameObject *object = side_object(side, index);
    /* 0x43e872: whole 16-bit pixels shifted by 16, so a fraction goes and
       a negative pixel keeps its 16-bit pattern */
    uint16_t fractional = explosion_spawn(world, 2, 5, (40 << 16) | 0x8000, -(3 << 16), 0, 0, 0, 0, 0);
    EXPECT(side_object(side, fractional)->as.explosion.x == 40 << 16);
    EXPECT(side_object(side, fractional)->as.explosion.y == (int32_t)0xfffd0000u);
    int alive_ticks = 0;
    while (explosion_tick(world, side, object)) {
        alive_ticks++;
    }
    /* frame 0 advances on the first tick (delay starts at 0), then every third tick; ends when frame reaches 3 */
    EXPECT(alive_ticks == 6);
    free(world);
    free(data);
}

/* Spread spice (0x436ba0): per burst facing, delay and distance, the
   table offsets divided by 2048 towards zero, then the y jitter before
   the x jitter. */
static void test_spread_spice_draws(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 16);
    world_start(world, NULL, 0, GAME_SKIRMISH, 1);
    world->rng.seed = 77;
    Rng expected = world->rng;
    specials_spread_spice(world, 8, 8, 1);    /* two bursts, distance always 0 */
    const Side *owners[SIDE_COUNT];
    int found = 0;
    for (int s = 0; s < SIDE_COUNT; s++) owners[s] = &world->sides[s];
    for (int burst = 0; burst < 2; burst++) {
        rng_next(&expected);                       /* facing */
        rng_next(&expected);                       /* delay */
        rng_next(&expected);                       /* distance % 1 */
        int jitter_y = rng_next(&expected) & 0x1f;
        int jitter_x = rng_next(&expected) & 0x1f;
        bool seen = false;
        for (int s = 0; s < SIDE_COUNT && !seen; s++) {
            for (uint16_t i = side_first(owners[s], OBJECT_BULLET); i != NO_OBJECT; i = side_object_const(owners[s], i)->next) {
                const Bullet *bullet = &side_object_const(owners[s], i)->as.bullet;
                if (bullet->target_x == 8 * 32 + jitter_x && bullet->target_y == 8 * 32 + jitter_y) seen = true;
            }
        }
        found += seen;
    }
    EXPECT(found == 2 && world->rng.seed == expected.seed);
    free(world);
    free(data);
}

/* ModelTick 0x432a80: the object update (0x440830) and the cash drip
   (0x4329c0) walk all eight created sides; a side out of use
   (+0x24250 = 0) is still updated. */
static void test_model_tick_all_sides(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 16);
    world_start(world, NULL, 0, GAME_SKIRMISH, 1);
    Side *side = &world->sides[5];
    side->active = false;
    uint16_t index = bullet_spawn(world, 5, 7, 0, NO_OBJECT, 40, 40, 40 + 64, 40, NO_OBJECT, NO_SIDE);
    int32_t steps = side_object(side, index)->as.bullet.steps;
    world_tick(world);
    EXPECT(side_object(side, index)->as.bullet.steps == steps - 1);
    free(world);
    free(data);
}

/* SetupMission 0x452ac9: the map's objects are placed in map order, units
   and buildings mixed, so they take the pool slots in that order (the
   pool hands out its last free slot first, 0x454c60). */
static void test_map_objects_in_map_order(void)
{
    GameData *data = make_data();
    Templates *t = &data->templates;
    t->unit_count = 1;
    t->units[0].hit_points = 10;
    t->units[0].house_mask = 0xff;
    t->units[0].primary_weapon = 0xff;
    t->units[0].turret_element = -1;
    t->building_count = 1;
    t->buildings[0].hit_points = 100;
    t->buildings[0].house_mask = 0xff;
    t->buildings[0].footprint = 0x1;
    t->buildings[0].solid_mask = 0x1;
    t->buildings[0].prerequisite1 = -1;
    t->buildings[0].prerequisite2 = -1;
    t->buildings[0].death_explosion = 0xff;
    data->tile_data.entry[100] = 0x00000000u;    /* unit group 0 of side 0 */
    data->tile_data.entry[101] = 0x80000000u;    /* building group 0 of side 0 */
    World *world = make_world(data, 16);
    map_cell(&world->map, 3, 2)->special = 100;   /* row 2: the unit first ... */
    map_cell(&world->map, 9, 2)->special = 101;   /* ... then the building */
    map_cell(&world->map, 1, 6)->special = 100;   /* row 6: a second unit */
    world_start(world, NULL, 0, GAME_CAMPAIGN, 1);
    world_place_map_objects(world);
    const Side *side = &world->sides[0];
    uint16_t first_unit = side->lists[OBJECT_UNIT].head;
    uint16_t building = side->lists[OBJECT_BUILDING].head;
    uint16_t second_unit = side->pool[first_unit].next;
    EXPECT(first_unit == 999 && building == 998 && second_unit == 997);
    EXPECT(side->pool[second_unit].as.unit.tile_x == 1 && side->pool[second_unit].as.unit.tile_y == 6);
    free(world);
    free(data);
}

/* SetupMission 0x452b32..0x452bae: with a TILEDATA.BIN entry other than
   -1, the map values 60, 61 and 62 lay concrete slabs of side 7 (masks
   0x33, 0x777, 0xffff) with side 7's CONCRETE version (0x6cec25). */
static void test_map_concrete_slabs(void)
{
    GameData *data = make_data();
    Templates *t = &data->templates;
    t->building_count = 2;
    t->buildings[1].type_id = 4;
    t->buildings[1].house_mask = 0xff;
    t->buildings[1].kind = BUILDING_KIND_CONCRETE;
    t->special_ids[SPECIAL_ID_CONCRETE_GROUP] = 4;
    for (int value = 60; value <= 62; value++) data->tile_data.entry[value] = 0;
    World *world = make_world(data, 16);
    map_cell(&world->map, 1, 1)->special = 60;
    map_cell(&world->map, 6, 1)->special = 61;
    map_cell(&world->map, 1, 8)->special = 62;
    world_start(world, NULL, 0, GAME_CAMPAIGN, 1);
    EXPECT(world->preplaced_count == 3);
    for (int i = 0; i < 16 * 16; i++) world->map.cells[i].flags = CELL_BUILD_ON;
    world_place_map_objects(world);
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            bool slab = (x >= 1 && x < 3 && y >= 1 && y < 3) || (x >= 6 && x < 9 && y >= 1 && y < 4)
                        || (x >= 1 && x < 5 && y >= 8 && y < 12);
            uint32_t flags = map_cell(&world->map, x, y)->flags;
            EXPECT(((flags & CELL_CONCRETE) != 0) == slab);
            if (slab) EXPECT(((flags >> CELL_CONCRETE_SIDE_SHIFT) & 7) == 7);
        }
    }
    EXPECT(world->sides[7].lists[OBJECT_BUILDING].count == 0);
    free(world);
    free(data);
}

/* SetModelLatency 0x42ff65: a campaign mission is seeded again with the
   clock; a skirmish keeps the stream LoadGraphics and the colours left
   (0x42ef85). */
static void test_mission_seed(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 16);
    rng_next(&world->rng);
    uint32_t stream = world->rng.seed;
    world_seed_mission(world, GAME_SKIRMISH, 777);
    EXPECT(world->rng.seed == stream);
    world_seed_mission(world, GAME_CAMPAIGN, 777);
    EXPECT(world->rng.seed == 777);
    free(world);
    free(data);
}

/* sub_444110 stamps ++g_6b1da0 (0x444178): the first order of a mission
   carries sequence 1 and the counter keeps the last number given. */
static void test_order_sequence(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 16);
    Order order = {.type = ORDER_GUARD, .side = 0};
    EXPECT(orders_queue(world, &order) && orders_queue(world, &order));
    EXPECT(world->orders.orders[0].sequence == 1 && world->orders.orders[1].sequence == 2);
    EXPECT(world->orders.next_sequence == 2);
    free(world);
    free(data);
}

/* SetupSideColours (0x44ace0) writes the house ramps into an 8-bit
   game's palette as GetColourTables' 5-6-5 conversion (0x44ae76) left
   them: red and blue exact, green without its lowest bit. */
static void test_house_palette_of_8bit_game(void)
{
    Palette base;
    memset(&base, 0x44, sizeof base);
    uint16_t ramps[8][16];
    for (int c = 0; c < 8; c++) {
        for (int i = 0; i < 16; i++) ramps[c][i] = (uint16_t)((c << 10) | ((i + 15) << 5) | (31 - i));
    }
    Palette patched;
    palette_apply_house_colours(&patched, &base, (const uint16_t (*)[16])ramps);
    EXPECT(patched.red[127] == 0x44 && patched.green[2] == 0x44);
    /* ramp 3 entry 6: red 3, green 21 (odd: becomes 20), blue 25 */
    int index = 128 + 3 * 16 + 6;
    EXPECT(patched.red[index] == 3 << 3);
    EXPECT(patched.green[index] == 20 << 3);
    EXPECT(patched.blue[index] == 25 << 3);
    /* ramp 7 entry 1: green 16 (even) stays */
    EXPECT(patched.green[128 + 7 * 16 + 1] == 16 << 3);
}

/* BuildInterfaceColours (0x432aa0) matches the radar's 8-bit colours in
   the palette with the house ramps of an 8-bit game: those went through
   GetColourTables' 5-6-5 conversion (0x44ae76), which drops each colour's
   lowest green bit. A ramp entry that is (14, 14, 14) in 6-bit levels
   becomes (14, 12, 14) and beats an earlier grey (14, 14, 14) for the
   drive-on colour (15, 12, 12): distance 5 against 9. */
static void test_radar_colours_with_8bit_ramps(void)
{
    Palette palette;
    memset(&palette, 0, sizeof palette);
    palette.red[13] = palette.green[13] = palette.blue[13] = 14 << 2;
    for (int i = 2; i < 256; i++) {
        if (i == 13) continue;
        palette.red[i] = palette.green[i] = palette.blue[i] = 63 << 2;    /* far white */
    }
    uint16_t ramps[8][16];
    for (int c = 0; c < 8; c++) {
        for (int i = 0; i < 16; i++) ramps[c][i] = 0x7fff;
    }
    ramps[4][4] = (uint16_t)((7 << 10) | (7 << 5) | 7);    /* 5-bit 7 = 6-bit 14 in every channel */
    Map map;
    memset(&map, 0, sizeof map);
    map.width = 4;
    map.height = 4;
    uint8_t side_colour[SIDE_COUNT] = {0, 1, 2, 3, 4, 5, 6, 7};
    Radar *radar = calloc(1, sizeof *radar);
    radar_setup(radar, &map, &palette, (const uint16_t (*)[16])ramps, side_colour);
    EXPECT(radar->colours.drive_on.index == 128 + 4 * 16 + 4);
    free(radar);
}

int main(void)
{
    test_house_palette_of_8bit_game();
    test_radar_colours_with_8bit_ramps();
    test_order_sequence();
    test_mission_seed();
    test_model_tick_all_sides();
    test_map_objects_in_map_order();
    test_map_concrete_slabs();
    test_rng();
    test_facing();
    test_trig();
    test_pool();
    test_credits();
    test_shroud();
    test_radar_images();
    test_specials_and_bullets();
    test_spice_fitted_at_start();
    test_explosion();
    test_spread_spice_draws();
    return 0;
}
