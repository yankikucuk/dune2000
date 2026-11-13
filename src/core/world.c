#include "core/world.h"
#include "core/production.h"
#include "core/bullet.h"
#include "core/credits.h"
#include "core/explosion.h"
#include "core/shroud.h"
#include "core/unit.h"
#include "core/building.h"
#include "core/delivery.h"
#include "core/transport.h"
#include "data/uib.h"

#include <string.h>

#define THIN_SPICE_FLAGS 0x216000u
#define THICK_SPICE_FLAGS 0x416000u
#define BLOOM_FLAGS 0x217000u
#define THICK_SPICE_TILE 0x2ed
#define SAND_TILE 0x319
#define SPECIAL_THIN_SPICE 1
#define SPECIAL_THICK_SPICE 2
#define SPECIAL_SUPER_DENSE 3
#define SPECIAL_FLAG 23
#define SPECIAL_BLOOM_FIRST 41
#define SPECIAL_BLOOM_LAST 45
#define SPECIAL_MARKER_FIRST 60
#define SPECIAL_MARKER_LAST 62
#define TILE_DATA_ENTRIES 1000

void world_init(World *world, const GameData *data, uint32_t random_seed)
{
    memset(world, 0, sizeof *world);
    world->data = data;
    /* the port's fixed 640 x 400 layout: a 480 x 380 map view (render/framebuffer.h) */
    world->view_width = 480;
    world->view_height = 380;
    rng_seed(&world->rng, random_seed);
    trig_init(&world->trig);
    for (int i = 0; i < SIDE_COUNT; i++) {
        side_create(&world->sides[i], (uint8_t)i, (uint8_t)i);
        world->sides[i].colour = (uint8_t)i;
    }
    for (int i = 0; i < 64; i++) {
        world->spice_pattern[i] = (uint8_t)(rng_next(&world->rng) & 3);
    }
    /* Setup goes on with the crater jitter of the tile pass (0x44f325 ..
       0x44f373): an x then a y offset per entry, each rand % 12 - 12 */
    for (int i = 0; i < 16; i++) {
        world->crater_jitter_x[i] = (int8_t)((int)(rng_next(&world->rng) % 12) - 12);
        world->crater_jitter_y[i] = (int8_t)((int)(rng_next(&world->rng) % 12) - 12);
    }
    world->mission_timer = -1;
    world->order_latency = ORDER_LATENCY_SINGLE;
    for (int i = 0; i < SIDE_COUNT; i++) opponent_init(&world->opponents[i], (uint8_t)i);
}

void world_activate_opponent(World *world, int side)
{
    opponent_activate(world, &world->opponents[side]);
}

void world_sound_at(World *world, int sound, int x, int y)
{
    if (sound < 0) return;
    SoundEvent event = {SOUND_EFFECT_AT_TILE, (int16_t)sound, (uint8_t)x, (uint8_t)y, 0, 0, 0, 0};
    sound_events_push(&world->sounds, &event);
}

void world_sound_if_seen(World *world, int sound, int x, int y)
{
    if (sound < 0 || !map_contains(&world->map, x, y)) return;
    if (world->map.cells[y * world->map.width + x].shroud != 0) return;    /* shrouded: silent */
    SoundEvent event = {SOUND_EFFECT_IF_SEEN, (int16_t)sound, (uint8_t)x, (uint8_t)y, 0, 0, 0, 0};
    sound_events_push(&world->sounds, &event);
}

void world_voice_if_seen(World *world, int sound, int x, int y, int interval)
{
    if (sound < 0 || !map_contains(&world->map, x, y)) return;
    if (world->map.cells[y * world->map.width + x].shroud != 0) return;
    SoundEvent event = {SOUND_VOICE_IF_SEEN, (int16_t)sound, (uint8_t)x, (uint8_t)y, 1, 0, (int16_t)interval, world->local_side};
    sound_events_push(&world->sounds, &event);
}

void world_voice(World *world, int side, int sound, bool unique, int interval, int priority)
{
    if (sound < 0 || side != world->local_side) return;
    SoundEvent event = {SOUND_VOICE, (int16_t)sound, 0, 0, (uint8_t)unique, (uint8_t)priority, (int16_t)interval, (uint8_t)side};
    sound_events_push(&world->sounds, &event);
}

static void push_message(World *world, GameMessage message, int text_id)
{
    if (world->message_count >= 32) return;
    int slot = (world->message_head + world->message_count) % 32;
    world->messages[slot] = message;
    world->message_text[slot] = text_id;
    world->message_tick[slot] = world->ticks;
    world->message_count++;
}

void world_announce(World *world, int side, GameMessage message)
{
    if (side != world->local_side) return;
    push_message(world, message, -1);
}

void world_announce_everyone(World *world, GameMessage message)
{
    push_message(world, message, -1);
}

void world_announce_text(World *world, int text_id)
{
    push_message(world, MESSAGE_TEXT, text_id);
}

void world_announce_text_key(World *world, const char *key)
{
    int text = uib_find_key_nocase(&world->data->text, key);
    if (text >= 0) world_announce_text(world, text);
}

static int last_message_text = -1;
static uint32_t last_message_tick;

GameMessage world_next_message(World *world)
{
    if (world->message_count == 0) return MESSAGE_NONE;
    GameMessage message = world->messages[world->message_head];
    last_message_text = world->message_text[world->message_head];
    last_message_tick = world->message_tick[world->message_head];
    world->message_head = (world->message_head + 1) % 32;
    world->message_count--;
    return message;
}

int world_last_message_text(const World *world)
{
    (void)world;
    return last_message_text;
}

uint32_t world_last_message_tick(const World *world)
{
    (void)world;
    return last_message_tick;
}

void world_clear_all_selections(World *world)
{
    for (int s = 0; s < SIDE_COUNT; s++) {
        Side *side = &world->sides[s];
        for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
            side_object(side, i)->as.unit.selected = 0;
        }
        for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
            side_object(side, i)->as.building.selected = 0;
        }
    }
}

/* The campaign part of SetupMission (0x452ac9..0x452c3b): the map's
   objects in map order (rows top to bottom, cells left to right),
   buildings and units mixed, so the slots of the side pools are taken in
   that order. A building code (bit 31) goes to the building allocator
   0x43dde0 with the side's house version of its group (0x455370); a unit
   code to ModelAddUnit 0x43d2e0 with the side's version of its group
   (0x455490), placed on its cell and heading for it. The codes
   0x800000c8..ca (map values 60..62) lay concrete slabs of side 7 with the
   side's CONCRETE version through 0x43dc40 (0x452b32..0x452bae); the
   shipped TILEDATA.BIN has -1 for those values, so only modified data
   reaches them. */
void world_place_map_objects(World *world)
{
    /* the slab masks of the codes 0xc8, 0xc9 and 0xca: 2 x 2, 3 x 3, 4 x 4 */
    static const uint32_t slab_masks[3] = {0x33, 0x777, 0xffff};
    for (int i = 0; i < world->preplaced_count; i++) {
        const PreplacedObject *object = &world->preplaced[i];
        int side = (int)(object->tile_data >> 16) & 7;
        int group = (int)(object->tile_data & 0xff);
        if (tile_data_is_building(object->tile_data)) {
            if (object->tile_data >= 0x800000c8u && object->tile_data <= 0x800000cau) {
                uint32_t mask = slab_masks[object->tile_data - 0x800000c8u];
                int concrete_group = world->data->templates.special_ids[SPECIAL_ID_CONCRETE_GROUP];
                /* MyVersionOfBuilding answers template 0 for group 0xff */
                int concrete = concrete_group == 0xff ? 0 : building_house_version(world, &world->sides[7], concrete_group);
                if (concrete >= 0) building_lay_concrete(world, 7, concrete, mask, object->x, object->y);
                continue;
            }
            int template_index = building_house_version(world, &world->sides[side], group);
            if (template_index < 0) continue;
            building_spawn(world, side, template_index, object->x, object->y, true, false, true);
        } else if (tile_data_is_unit(object->tile_data)) {
            int template_index = unit_house_version(world, &world->sides[side], group);
            if (template_index < 0) continue;
            unit_spawn(world, side, template_index, object->x, object->y, object->x, object->y, 0, 0);
        }
    }
}

static void resolve_bloom(World *world, int x, int y, int bursts)
{
    int32_t timer = 2000 + rng_next(&world->rng) % 1000;
    /* the image byte +4 starts at 4, the first bloom picture of Crate.bmp (0x4527f8) */
    specials_add(world, x, y, timer, BLOOM_FIRST_STAGE, 4, bursts);
    MapCell *cell = map_cell(&world->map, x, y);
    cell->tile = SAND_TILE;
    cell->flags = BLOOM_FLAGS;
}

void world_resolve_specials(World *world)
{
    static const int bloom_bursts[5] = {5, 10, 25, 50, 255};
    Map *map = &world->map;
    world->flag_count = 0;
    world->preplaced_count = 0;
    for (int y = 0; y < map->height; y++) {
        for (int x = 0; x < map->width; x++) {
            MapCell *cell = map_cell(map, x, y);
            unsigned value = cell->special;
            if (value == 0) {
                continue;
            }
            if (value == SPECIAL_THIN_SPICE) {
                cell->tile = SAND_TILE;
                cell->flags = THIN_SPICE_FLAGS;
            } else if (value == SPECIAL_THICK_SPICE) {
                cell->tile = THICK_SPICE_TILE;
                cell->flags = THICK_SPICE_FLAGS;
            } else if (value == SPECIAL_SUPER_DENSE) {
                /* "SuperDense spice found on map" warning, nothing placed */
            } else if (value == SPECIAL_FLAG) {
                if (world->flag_count < MAX_FLAGS) {
                    world->flag_x[world->flag_count] = (uint8_t)x;
                    world->flag_y[world->flag_count] = (uint8_t)y;
                    world->flag_count++;
                }
            } else if (value >= SPECIAL_BLOOM_FIRST && value <= SPECIAL_BLOOM_LAST) {
                resolve_bloom(world, x, y, bloom_bursts[value - SPECIAL_BLOOM_FIRST]);
            } else if (world->preplaced_count < MAX_PREPLACED) {
                /* 0x4529ae: the TILEDATA.BIN code of the value; -1 places
                   nothing, and values 60..62 store the slab codes only when
                   their entry is not -1 */
                if (value >= TILE_DATA_ENTRIES) continue;
                uint32_t entry = world->data->tile_data.entry[value];
                if (entry == 0xffffffffu) {
                    continue;
                }
                if (value >= SPECIAL_MARKER_FIRST && value <= SPECIAL_MARKER_LAST) {
                    entry = 0x800000c8u + (value - SPECIAL_MARKER_FIRST);
                }
                PreplacedObject *object = &world->preplaced[world->preplaced_count++];
                object->x = (uint8_t)x;
                object->y = (uint8_t)y;
                object->tile_data = entry;
            }
            cell->special = 0;
        }
    }
    /* 0x452a73 .. 0x452a95: then every spice cell of the map gets the tile
       that fits the spice round it (0x4368e0 on 0, 0 .. width, height) */
    spice_redraw_tiles(world, 0, 0, map->width - 1, map->height - 1);
}

void world_seed_mission(World *world, GameType type, uint32_t clock_ms)
{
    if (type == GAME_CAMPAIGN) rng_seed(&world->rng, clock_ms);
}

void world_start(World *world, const MissionFile *mission, uint8_t local_side, GameType type, int difficulty)
{
    world->local_side = local_side;
    world->game_type = type;
    world->difficulty = difficulty;
    world->ticks = 0;
    world->won = false;
    world->lost = false;
    uint8_t side_colour[SIDE_COUNT];
    for (int i = 0; i < SIDE_COUNT; i++) {
        Side *side = &world->sides[i];
        if (mission != NULL) {
            if (i == 0) campaign_load_mission(&world->campaign, mission);
            opponent_load_parameters(&world->opponents[i], mission);
            side->house = mission->house[i];
            side->tech_level = mission->tech_level[i];
            side->starting_cash = mission->starting_cash[i];
            for (int j = 0; j < SIDE_COUNT; j++) {
                world->diplomacy[i][j] = mission->diplomacy[i][j];
            }
        } else {
            for (int j = 0; j < SIDE_COUNT; j++) {
                world->diplomacy[i][j] = (i == j) ? 0 : 1;
            }
        }
        /* LoadObjectives 0x437afd: the campaign keeps the houses as the
           side colours; a skirmish has drawn its slot colours before */
        if (type != GAME_SKIRMISH) side->colour = side->house;
        side_colour[i] = side->colour;
    }
    world->mission_timer = mission != NULL ? mission->timer : -1;
    /* GameLoop 0x4305b8: the crate limit is 0 in the campaign; a skirmish
       sets it from its options in skirmish_setup (0x4325ee) */
    world->crate_limit = 0;
    world_resolve_specials(world);
    radar_setup(&world->radar, &world->map, &world->data->palette, (const uint16_t (*)[16])world->data->house_colours, side_colour);
    radar_rebuild(&world->radar, &world->map);
    /* Starting cash goes into the cash pool (0x454c40). */
    for (int i = 0; i < SIDE_COUNT; i++) {
        Side *side = &world->sides[i];
        side->cash = side->starting_cash;
        side->shown_power_ratio = POWER_RATIO_UNSHOWN;
        for (int t = 0; t < TYPE_COUNT; t++) {
            side->buildable_building[t] = -1;
            side->buildable_unit[t] = -1;
        }
        side->building_build.type = -1;
        side->upgrade_build.type = -1;
        for (int q = 0; q < UNIT_QUEUE_SLOTS; q++) side->unit_queue[q].type = -1;
        production_starport_offers(world, side);
    }
}

int world_next_active_side(const World *world, int side)
{
    for (int step = 0; step < SIDE_COUNT; step++) {
        side = (side + 1) & 7;
        if (world->sides[side].active) {
            return side;
        }
    }
    return side;
}

/* The object update 0x440830: for every created side (all eight, whether
   in use or not) the units, then the buildings, bullets and explosions;
   the next link is read before the update so a dying object can be
   released (FreeSlot 0x454cd0). */
static void model_tick(World *world)
{
    for (int s = 0; s < SIDE_COUNT; s++) {
        Side *side = &world->sides[s];
        for (ObjectKind kind = OBJECT_UNIT; kind < OBJECT_KIND_COUNT; kind++) {
            uint16_t index = side_first(side, kind);
            while (index != NO_OBJECT) {
                GameObject *object = side_object(side, index);
                uint16_t next = object->next;
                bool alive = true;
                if (kind == OBJECT_UNIT) {
                    alive = unit_update(world, side, object);
                    if (!alive) {
                        const Unit *unit = &object->as.unit;
                        int special = world->data->templates.units[unit->template_index].special_kind;
                        if (special == KIND_HARVESTER) side->live_harvesters--;
                        /* 0x4408db: the delivery flag 0x800 decides; every carryall leaves +0x2688d */
                        if (special == KIND_CARRYALL && !(unit->flags & UNIT_DELIVERY_FLIGHT)) side->live_carryalls--;
                        if (special == KIND_CARRYALL) side->carryalls_in_requests--;
                        side->live_units_per_template[unit->template_index]--;
                    }
                } else if (kind == OBJECT_BUILDING) {
                    alive = building_update(world, side, object);
                    if (!alive && (object->as.building.flags & BUILDING_SOLD)) {
                        /* half the side's price, unsigned; a refinery first takes
                           off the harvester it came with (0x4409b7 .. 0x4409fb) */
                        int template_index = object->as.building.template_index;
                        uint32_t value = (uint32_t)production_building_cost(world, side, template_index, 0);
                        if (world->data->templates.buildings[template_index].kind == BUILDING_KIND_REFINERY) {
                            int harvester = world->data->templates.special_ids[16];
                            if (harvester != 0xff) value -= (uint32_t)production_unit_cost(world, side, harvester);
                        }
                        credits_add_cash(side, (int32_t)(value >> 1));
                    }
                } else if (kind == OBJECT_BULLET) {
                    alive = bullet_tick(world, side, object);
                } else if (kind == OBJECT_EXPLOSION) {
                    alive = explosion_tick(world, side, object);
                }
                if (!alive) {
                    side_release(side, index);
                    /* 0x440a0b: BuildableSet after every released building */
                    if (kind == OBJECT_BUILDING) production_recompute_buildable(world, side);
                }
                index = next;
            }
        }
    }
}

void world_begin_mission(World *world)
{
    /* GameLoop 0x4308d3..0x430951: BuildableSet, the starting cash
       (0x454c40) and the icon counts taken as heard, for every side */
    for (int s = 0; s < SIDE_COUNT; s++) {
        Side *side = &world->sides[s];
        production_recompute_buildable(world, side);
        side->cash = side->starting_cash;
        production_forget_new_options(side);
    }
    /* 0x43095a: ActivateAI for every opponent record with byte +1 set */
    for (int s = 0; s < SIDE_COUNT; s++) {
        if (world->opponents[s].active) opponent_activate(world, &world->opponents[s]);
    }
    /* 0x4309dd: the icon tables again (0x455560 + BuildableSet) for the sides in use */
    for (int s = 0; s < SIDE_COUNT; s++) {
        if (world->sides[s].active) production_recompute_buildable(world, &world->sides[s]);
    }
    /* 0x430a6e: RevealAllAfterShroudCrate 0x487730 for the local side */
    shroud_reveal_side(world, world->local_side);
    /* 0x430bc4: ISideList 0x4576c0 for every side, then the side status
       of all sixteen halves (RefreshAllSideStatus 0x437390, 0x430bf0) */
    for (int s = 0; s < SIDE_COUNT; s++) production_starport_offers(world, &world->sides[s]);
    campaign_refresh_all(world);
}

void world_update_credits(World *world)
{
    for (int s = 0; s < SIDE_COUNT; s++) {
        Side *side = &world->sides[s];
        int moved = credits_update_drip(side);
        for (int i = 0; i < moved; i++) world_voice(world, s, 43, false, 15, 0);    /* S_MONEYTICK, local side only */
        credits_update_capacity(side, &world->data->templates);
    }
}

/* ModelTick (0x432a80): the order queue (0x445370), the object update
   (0x440830), DoRepairs of side ticks & 7 (0x4327d0, any of the eight
   created sides), UpdatePower of all eight sides with the local side's
   power and radar speech (0x4328c0), then the cash drip and storage of
   all eight (0x4329c0). */
static void model_tick_all(World *world)
{
    orders_process(world);
    model_tick(world);
    production_repairs(world, &world->sides[world->ticks & 7]);
    for (int s = 0; s < SIDE_COUNT; s++) {
        production_update_power(world, &world->sides[s]);
    }
    world_update_credits(world);
}

/* 0x42e500: while the shake runs the frame moves by rand % 5 - 2 rows. */
static void shake_screen(World *world)
{
    if (world->screen_shake <= 0) return;
    world->screen_shake--;
    world->shake_offset = world->screen_shake > 0 ? (int)(rng_next(&world->rng) % 5) - 2 : 0;
}

void world_tick(World *world)
{
    /* the per-tick random word 0x510528 is drawn only in network games
       (0x43186b); single player draws nothing here */
    world->ticks++;
    if (world->mission_timer != -1) {
        world->mission_timer--;
    }
    for (int i = 0; i < SIDE_COUNT; i++) {
        if (world->opponents[i].active) opponent_tick(world, &world->opponents[i]);
    }
    campaign_check_events(world);              /* 0x4318f1 */
    campaign_expose_cloaked_remnant(world);    /* 0x4318f6 */
    campaign_arm_end_countdown(world);         /* 0x43191d */
    specials_tick(world);                      /* 0x43192c MapTick */
    for (int s = 0; s < SIDE_COUNT; s++) {
        if (world->sides[s].active) production_charge_palace_items(world, &world->sides[s]);    /* 0x431931 */
    }
    shake_screen(world);                       /* 0x431936 */
    model_tick_all(world);                     /* 0x43193b */
    units_reveal_shroud(world);                /* 0x43194e */
    for (int s = 0; s < SIDE_COUNT; s++) {
        if (world->sides[s].active) production_tick(world, &world->sides[s]);    /* 0x431953 */
    }
    production_local_announcements(world);     /* the end of ProductionTick, 0x42eb78 */
    Side *phase_side = &world->sides[world->ticks & 7];
    if (phase_side->active) {
        transport_manage_requests(world, phase_side);
        production_starport_tick(world, phase_side);
        delivery_tick(world, phase_side);
    }
    campaign_record_eliminations(world);       /* 0x43198b */
    campaign_handle_outcome(world);            /* 0x431990 */
    particles_tick(&world->particles);         /* 0x431e59 */
}
