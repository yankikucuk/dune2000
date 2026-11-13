/* bin\Templates.bin (LoadGraphics 0x44f060, 0x4523d3..0x45263a): 29 raw
   memory blocks read in a fixed order, decoded here into typed records.
   Field offsets, widths and meanings: engine-spec-v2
   12-data-loaders/template-fields.md. Unit +0x2e / +0x34, building +0x5e
   and explosion +0x0 (no live reader) are not kept. */
#ifndef DUNE2000_DATA_TEMPLATES_H
#define DUNE2000_DATA_TEMPLATES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define TEMPLATES_FILE_SIZE 133140
#define MAX_UNIT_TEMPLATES 60
#define MAX_BUILDING_TEMPLATES 100
#define MAX_BULLET_TEMPLATES 64
#define MAX_EXPLOSION_TEMPLATES 64
#define MAX_GRAPHICS_ELEMENTS 90
#define NAME_FIELD 50
#define DISPLAY_NAME_FIELD 450

/* Special kinds of unit template +0x2d (spec 2.1.1). */
enum SpecialKind {
    KIND_NONE = 0, KIND_HARVESTER = 1, KIND_CARRYALL = 2, KIND_ENGINEER = 3, KIND_SABOTEUR = 4,
    KIND_SANDWORM = 5, KIND_MCV = 6, KIND_DEVASTATOR = 7, KIND_FRIGATE = 8, KIND_ORNITHOPTER = 9,
    KIND_DEATH_HAND = 10, KIND_SARDAUKAR = 11, KIND_FREMEN = 12, KIND_FREMEN_NO_STEALTH = 13,
    KIND_THUMPER = 14, KIND_BIRD = 15, KIND_DEVIATOR = 16
};

typedef struct UnitTemplate {
    uint8_t house_mask;          /* +0x00 */
    uint8_t type_id;             /* +0x01 */
    uint8_t armour_class;        /* +0x02 */
    uint8_t body_turn_delay;     /* +0x03 */
    int32_t hit_points;          /* +0x04 */
    int32_t speed;               /* +0x08, UnitAtrb column 5 << 10 (pixels per tick, fraction in the low bits) */
    uint8_t primary_weapon;      /* +0x0c, 0xff none */
    uint8_t secondary_weapon;    /* +0x0d */
    uint8_t rate_of_fire;        /* +0x0e */
    uint8_t turret_turn_delay;   /* +0x0f */
    uint8_t sight_range;         /* +0x10 */
    uint8_t infantry;            /* +0x11 */
    int32_t body_element;        /* +0x14 */
    int32_t turret_element;      /* +0x18, -1 none */
    int32_t cost;                /* +0x1c */
    int32_t build_step;          /* +0x20 progress per tick */
    uint8_t tech_level;          /* +0x24 */
    uint8_t starport;            /* +0x25 */
    uint8_t has_turret;          /* +0x26 */
    uint8_t factory_level;       /* +0x27 required factory upgrade level */
    int32_t factory_type;        /* +0x28 building type id, -1 */
    uint8_t factory_house_mask;  /* +0x2c */
    uint8_t special_kind;        /* +0x2d */
    uint8_t death_explosion;     /* +0x2f, 255 none */
    int32_t second_dependency;   /* +0x30 */
    uint8_t crusher;             /* +0x35 */
    uint8_t selection_class;     /* +0x36 */
    uint8_t muzzle_distance;     /* +0x37 */
    uint32_t initial_flags;      /* +0x38 */
    uint8_t facing_frame[32];    /* +0x3c */
    int32_t selection_voice[9];  /* +0x5c [house*3 + variant] */
    int32_t confirm_voice[9];    /* +0x80 */
    int32_t voice_set;           /* +0xa4 */
    uint8_t muzzle_explosion;    /* +0xa8 */
    uint8_t movement_class;      /* +0xa9 */
    uint8_t multiplayer_only;    /* +0xaa */
    char type_name[NAME_FIELD];
    char display_name[DISPLAY_NAME_FIELD];
} UnitTemplate;

typedef struct BuildingTemplate {
    int32_t hit_points;          /* +0x00 */
    uint8_t house_mask;          /* +0x04 */
    uint8_t armour_class;        /* +0x05 */
    uint8_t turret_turn_delay;   /* +0x06 */
    uint8_t rate_of_fire;        /* +0x07 */
    int32_t screen_shake;        /* +0x08 */
    uint8_t primary_weapon;      /* +0x0c */
    uint8_t secondary_weapon;    /* +0x0d */
    uint8_t sight_range;         /* +0x0e */
    uint8_t is_turret;           /* +0x0f */
    uint8_t tech_level[4];       /* +0x10 per upgrade level */
    int32_t element;             /* +0x14 */
    int32_t turret_element;      /* +0x18 */
    int32_t cost[4];             /* +0x1c */
    int32_t build_step[4];       /* +0x2c */
    int32_t power;               /* +0x3c, negative = producer */
    int32_t prerequisite1;       /* +0x40 type id, -1 */
    uint8_t prerequisite1_houses;/* +0x44 */
    uint8_t prerequisite1_level; /* +0x45 */
    int32_t prerequisite2;       /* +0x48 */
    uint8_t prerequisite2_houses;/* +0x4c */
    uint8_t prerequisite2_level; /* +0x4d */
    uint8_t needs_power;         /* +0x4e: silent below 100 % power (0x47e428) */
    uint8_t death_explosion;     /* +0x4f */
    uint32_t footprint;          /* +0x50, bit row*4+col */
    uint32_t solid_mask;         /* +0x54 */
    uint32_t initial_flags;      /* +0x58 */
    uint8_t kind;                /* +0x5c */
    uint8_t sell_priority;       /* +0x5d */
    uint8_t selection_class;     /* +0x5f */
    int8_t exit_x, exit_y;       /* +0x60, +0x61 */
    int8_t exit2_x, exit2_y;     /* +0x62, +0x63 */
    uint8_t turret_facing_frame[32]; /* +0x64 */
    uint8_t activity_rate;       /* +0x85 */
    uint8_t height_px;           /* +0x86 */
    uint8_t width_px;            /* +0x87 */
    uint8_t type_id;             /* +0x88 */
    uint8_t buildup_body_frame;  /* +0x89 */
    uint8_t buildup_set;         /* +0x8a */
    uint8_t activity_set;        /* +0x8b */
    uint8_t muzzle_explosion;    /* +0x8c */
    char type_name[NAME_FIELD];
    char display_name[DISPLAY_NAME_FIELD];
} BuildingTemplate;

typedef struct BulletTemplate {
    int32_t speed;               /* +0x00 */
    int32_t damage;              /* +0x04 */
    uint32_t flags;              /* +0x08 */
    int32_t fire_sound;          /* +0x0c */
    uint8_t element;             /* +0x10 */
    int8_t hit_explosion;        /* +0x11, negative none */
    uint8_t trail_explosion;     /* +0x12 */
    uint8_t class_byte;          /* +0x13 (unused by the engine) */
    uint8_t anti_air;            /* +0x14 */
    uint8_t warhead;             /* +0x15 */
    int32_t range;               /* +0x18 pixels */
    char name[NAME_FIELD];
} BulletTemplate;

typedef struct ExplosionTemplate {
    uint8_t frame_mask;          /* +0x01 */
    int32_t sound;               /* +0x04, -1 none */
    char name[NAME_FIELD];
} ExplosionTemplate;

typedef struct Templates {
    UnitTemplate units[MAX_UNIT_TEMPLATES];
    BuildingTemplate buildings[MAX_BUILDING_TEMPLATES];
    BulletTemplate bullets[MAX_BULLET_TEMPLATES];
    ExplosionTemplate explosions[MAX_EXPLOSION_TEMPLATES];
    int unit_count;              /* block 8 */
    int building_count;          /* block 17 */
    int bullet_count;            /* block 14 */
    int explosion_count;         /* block 11 */
    int unit_element_count;      /* block 7 */
    int building_element_count;  /* block 15 */
    int bullet_element_count;    /* block 12 */
    int explosion_element_count; /* block 9 */
    int32_t unit_frames[MAX_GRAPHICS_ELEMENTS];      /* block 5: animation frames per unit element */
    int32_t unit_rotations[MAX_GRAPHICS_ELEMENTS];   /* block 6: rotations per unit element */
    int32_t explosion_frames[MAX_EXPLOSION_TEMPLATES];   /* block 10 */
    int32_t bullet_facing_frames[MAX_BULLET_TEMPLATES]; /* block 13 */
    int32_t building_element_images[120];            /* block 16 */
    uint8_t special_ids[86];                         /* block 24 */
    uint32_t explosion_default_flags[64];            /* block 25: i32 per explosion type (0x6de290, read as dwords at 0x43e8a6) */
    uint8_t building_activity_frames[100];           /* block 26 */
    uint8_t building_buildup_frames[100];            /* block 27 */
    char unit_type_names[MAX_UNIT_TEMPLATES][NAME_FIELD];        /* block 22 */
    char building_type_names[MAX_BUILDING_TEMPLATES][NAME_FIELD];/* block 23 */
    int unit_type_name_count;    /* block 29 */
    int building_type_name_count;/* block 28 */
} Templates;

bool templates_parse(const uint8_t *bytes, size_t size, Templates *out);
bool templates_load(const char *path, Templates *out);

/* Index of the named entry in a fixed-stride name table, or -1. */
int templates_find_unit_type(const Templates *templates, const char *type_name);
int templates_find_building_type(const Templates *templates, const char *type_name);
int templates_find_bullet(const Templates *templates, const char *name);
int templates_find_explosion(const Templates *templates, const char *name);

#endif
