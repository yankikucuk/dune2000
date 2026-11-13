/* The simulation state (spec 6): map, sides, specials, radar, random
   numbers and the tick loop. Everything here is deterministic and free of
   platform calls. */
#ifndef DUNE2000_CORE_WORLD_H
#define DUNE2000_CORE_WORLD_H

#include "core/map.h"
#include "core/radar.h"
#include "core/rng.h"
#include "core/side.h"
#include "core/sound.h"
#include "core/specials.h"
#include "core/particles.h"
#include "core/trig.h"
#include "data/game_data.h"
#include "data/mission_file.h"
#include "core/campaign.h"
#include "core/opponent.h"
#include "core/orders.h"
#include "core/production.h"

#include <stdbool.h>
#include <stdint.h>

#define MAX_PREPLACED 1000
#define MAX_FLAGS 8

typedef enum GameType {
    GAME_CAMPAIGN = 0,
    GAME_SKIRMISH = 1
} GameType;

/* An object queued by the map loader for ModelAddUnit / ModelAddBuilding
   (spec 3.2); consumed by the unit and building milestones. */
typedef struct PreplacedObject {
    uint8_t x, y;
    uint32_t tile_data;     /* TILEDATA.BIN entry, or 0x800000c8..ca for map values 60..62 */
} PreplacedObject;

/* Special template ids of Templates.bin block 24 used by the world code. */
enum SpecialId {
    SPECIAL_ID_CONCRETE_GROUP = 13,     /* 0x6cec25 CONCRETE building group */
    SPECIAL_ID_SPICE_BULLET = 50,       /* 0x6cec4a SpiceExpl */
    SPECIAL_ID_BLOOM_EXPLOSION = 63     /* 0x6cec57 EX_SPICEBLOOM */
};

typedef struct World {
    const GameData *data;             /* tables, not owned */
    Map map;
    Side sides[SIDE_COUNT];
    SpecialTable specials;
    Radar radar;
    Rng rng;
    TrigTables trig;
    uint32_t ticks;                   /* gGameTicks */
    uint16_t tick_random;             /* per-tick random word, the sync value (0x510528); drawn only in network games */
    uint16_t measured_ticks_per_second;   /* MTPS word 0x6b2398: model ticks run in the last second, set by the front end */
    uint8_t diplomacy[SIDE_COUNT][SIDE_COUNT];  /* 0 friendly, 1 hostile, 2 neutral */
    uint8_t local_side;               /* gSideId */
    int view_width, view_height;      /* 0x77f888 / 0x6d5078: map view size in pixels (the air strike's home view) */
    GameType game_type;
    int difficulty;                   /* 0 easy, 1 normal, 2 hard */
    int32_t mission_timer;            /* -1 none */
    uint8_t flag_x[MAX_FLAGS], flag_y[MAX_FLAGS];   /* start flags (special 23), 0x6d06e8 */
    int flag_count;
    PreplacedObject preplaced[MAX_PREPLACED];
    int preplaced_count;
    uint8_t crate_limit;              /* byte 0x540ba8; 0 unless the skirmish crate option is on */
    bool won, lost;
    uint32_t reveal_counter;          /* 0x540bac, selects the eighth of units revealed per tick */
    int screen_shake;                 /* 0x510440: ticks the screen still shakes (10 when a building with +0x08 dies) */
    int shake_offset;                 /* 0x51043c: rows the frame is shifted by this tick, -2..2 */
    ParticleList particles;           /* the sandworm's sand specks (0x6b2460) */
    uint8_t spice_pattern[64];        /* 0x789050: 8 x 8 random pattern selecting thick spice tiles */
    int8_t crater_jitter_x[16];       /* 0x4fc9e0: crater offsets of the tile pass, rand % 12 - 12 (0x44f325) */
    int8_t crater_jitter_y[16];       /* 0x4fb930 */
    uint8_t worms_option;             /* 0x6b2378 gWormLimit: the skirmish page's worm count 0..3, 0 = no worms */
    bool radar_announced;             /* 0x50eff1: S_RADARONLINE played for the current outpost */
    Opponent opponents[SIDE_COUNT];
    Campaign campaign;
    int message_text[32];             /* text.uib ids for MESSAGE_TEXT entries of the ring */
    uint32_t message_tick[32];        /* the game tick each entry of the ring was raised in (message line expiry, 0x40cff5) */
    SoundEvents sounds;
    OrderQueue orders;
    int order_latency;                /* 0x4ddca0 */
    GameMessage messages[32];         /* pending announcements of the local side (ring) */
    int message_head, message_count;
} World;

/* Record an effect at a tile (0x458460) or a voice for a side. */
void world_sound_at(World *world, int sound, int x, int y);

/* A tile effect heard only when the tile is explored, on screen and the
   sample is not already playing (thumper 0x483784, worm sign 0x4830c0). */
void world_sound_if_seen(World *world, int sound, int x, int y);

/* A unique voice heard only when the tile is explored and on screen (S_WORMSIGN, 0x4830c0). */
void world_voice_if_seen(World *world, int sound, int x, int y, int interval);
void world_voice(World *world, int side, int sound, bool unique, int interval, int priority);

/* Queue a message for the local side (voices of the audio milestone). */
void world_announce(World *world, int side, GameMessage message);

/* Queue a SHOWMESSAGE text id for the local side. */
void world_announce_text(World *world, int text_id);
/* A message line by its text.uib key (0x475f90 / 0x475ff0 + 0x40cf30); nothing when the key is missing. */
void world_announce_text_key(World *world, const char *key);

/* An announcement the local player hears whoever caused it (the Death Hand launch). */
void world_announce_everyone(World *world, GameMessage message);

/* Pop the oldest pending message, MESSAGE_NONE when there is none. */
GameMessage world_next_message(World *world);
int world_last_message_text(const World *world);   /* the text id of the message just popped */
uint32_t world_last_message_tick(const World *world);   /* the game tick the message just popped was raised in */

/* ClearAllSelections (0x4a2390): every unit's +0x19 and every building's
   +0x35 of every side go to 0 (sub_4a2350 per side). Shared by the
   interface's selection code and the building capture 0x4565f0. */
void world_clear_all_selections(World *world);

/* ActivateAI for a side (spec 9.1); the mission's record marks the computer sides. */
void world_activate_opponent(World *world, int side);

/* The campaign part of SetupMission (0x452ac9): every building and unit
   of the map in map order, each as its side's house version. */
void world_place_map_objects(World *world);

/* CreateSide for the eight sides, trig tables, random seed; the map must
   be loaded into world->map by the caller before world_start. */
void world_init(World *world, const GameData *data, uint32_t random_seed);

/* SetModelLatency (0x42ef10, called by GameLoop at 0x430512 after
   LoadGraphics' draws): a campaign mission seeds the C runtime generator a
   second time with srand(clock in milliseconds) (0x42ff5d .. 0x42ff65), so
   every mission draw of a campaign comes from that seed; a skirmish jumps
   past it (0x42ef85) and keeps the stream it had. */
void world_seed_mission(World *world, GameType type, uint32_t clock_ms);

/* Mission prologue steps 4..11 of spec 3.1 that concern the simulation:
   houses, diplomacy, tech and cash from the mission, cell specials
   (spec 3.2), radar, starting cash. mission may be NULL for a bare map. */
void world_start(World *world, const MissionFile *mission, uint8_t local_side, GameType type, int difficulty);

/* 0x4526b0: resolve the second word of every cell (spice, blooms, flags,
   pre-placed objects), then fit the tile of every spice cell to the spice
   round it (0x452a95). Called by world_start. */
void world_resolve_specials(World *world);

/* The mission start after SetupMission, in GameLoop's order
   (0x4308d3..0x430bf0): BuildableSet, starting cash and heard icon counts
   per side, ActivateAI for the opponent records marked active, the icon
   tables again, the local side's reveal (0x487730), ISideList per side and
   the side status of all sides (0x437390). */
void world_begin_mission(World *world);

/* 0x4329c0: the cash drip step (0x4556f0, S_MONEYTICK for the local
   side) and the silo capacity of every side; part of ModelTickAll and of
   a capture (0x456773). */
void world_update_credits(World *world);

/* One model tick in the order of GameLoop 0x43183c..0x431e59 (spec 6.2). */
void world_tick(World *world);

/* Next active side after `side`, wrapping (0x436cc3 idiom). */
int world_next_active_side(const World *world, int side);

#endif
