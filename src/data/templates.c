#include "data/templates.h"
#include "data/byte_reader.h"
#include "data/file_bytes.h"

#include <string.h>

/* Block offsets of spec 2.1. */
enum {
    BLOCK_UNITS = 0x00000, BLOCK_BUILDINGS = 0x03c00, BLOCK_BULLETS = 0x0a4b0, BLOCK_EXPLOSIONS = 0x0abb0,
    BLOCK_UNIT_FRAMES = 0x0adb0, BLOCK_UNIT_ROTATIONS = 0x0af18, BLOCK_UNIT_ELEMENT_COUNT = 0x0b080,
    BLOCK_UNIT_COUNT = 0x0b084, BLOCK_EXPLOSION_ELEMENT_COUNT = 0x0b085, BLOCK_EXPLOSION_FRAMES = 0x0b089,
    BLOCK_EXPLOSION_COUNT = 0x0b189, BLOCK_BULLET_ELEMENT_COUNT = 0x0b18a, BLOCK_BULLET_FACINGS = 0x0b18e,
    BLOCK_BULLET_COUNT = 0x0b28e, BLOCK_BUILDING_ELEMENT_COUNT = 0x0b28f, BLOCK_BUILDING_IMAGES = 0x0b293,
    BLOCK_BUILDING_COUNT = 0x0b473, BLOCK_BUILDING_NAMES = 0x0b474, BLOCK_BULLET_NAMES = 0x1643c,
    BLOCK_EXPLOSION_NAMES = 0x170bc, BLOCK_UNIT_NAMES = 0x17d3c, BLOCK_UNIT_TYPES = 0x1e6b4,
    BLOCK_BUILDING_TYPES = 0x1f26c, BLOCK_SPECIAL_IDS = 0x205f4, BLOCK_EXPLOSION_FLAGS = 0x2064a,
    BLOCK_ACTIVITY_FRAMES = 0x2074a, BLOCK_BUILDUP_FRAMES = 0x207ae, BLOCK_BUILDING_TYPE_COUNT = 0x20812,
    BLOCK_UNIT_TYPE_COUNT = 0x20813
};

static void decode_unit(const uint8_t *r, UnitTemplate *u)
{
    u->house_mask = r[0x00];
    u->type_id = r[0x01];
    u->armour_class = r[0x02];
    u->body_turn_delay = r[0x03];
    u->hit_points = read_i32le(r + 0x04);
    u->speed = read_i32le(r + 0x08);
    u->primary_weapon = r[0x0c];
    u->secondary_weapon = r[0x0d];
    u->rate_of_fire = r[0x0e];
    u->turret_turn_delay = r[0x0f];
    u->sight_range = r[0x10];
    u->infantry = r[0x11];
    u->body_element = read_i32le(r + 0x14);
    u->turret_element = read_i32le(r + 0x18);
    u->cost = read_i32le(r + 0x1c);
    u->build_step = read_i32le(r + 0x20);
    u->tech_level = r[0x24];
    u->starport = r[0x25];
    u->has_turret = r[0x26];
    u->factory_level = r[0x27];
    u->factory_type = read_i32le(r + 0x28);
    u->factory_house_mask = r[0x2c];
    u->special_kind = r[0x2d];
    u->death_explosion = r[0x2f];
    u->second_dependency = read_i32le(r + 0x30);
    u->crusher = r[0x35];
    u->selection_class = r[0x36];
    u->muzzle_distance = r[0x37];
    u->initial_flags = read_u32le(r + 0x38);
    memcpy(u->facing_frame, r + 0x3c, 32);
    for (int i = 0; i < 9; i++) {
        u->selection_voice[i] = read_i32le(r + 0x5c + i * 4);
        u->confirm_voice[i] = read_i32le(r + 0x80 + i * 4);
    }
    u->voice_set = read_i32le(r + 0xa4);
    u->muzzle_explosion = r[0xa8];
    u->movement_class = r[0xa9];
    u->multiplayer_only = r[0xaa];
}

static void decode_building(const uint8_t *r, BuildingTemplate *b)
{
    b->hit_points = read_i32le(r + 0x00);
    b->house_mask = r[0x04];
    b->armour_class = r[0x05];
    b->turret_turn_delay = r[0x06];
    b->rate_of_fire = r[0x07];
    b->screen_shake = read_i32le(r + 0x08);
    b->primary_weapon = r[0x0c];
    b->secondary_weapon = r[0x0d];
    b->sight_range = r[0x0e];
    b->is_turret = r[0x0f];
    memcpy(b->tech_level, r + 0x10, 4);
    b->element = read_i32le(r + 0x14);
    b->turret_element = read_i32le(r + 0x18);
    for (int i = 0; i < 4; i++) {
        b->cost[i] = read_i32le(r + 0x1c + i * 4);
        b->build_step[i] = read_i32le(r + 0x2c + i * 4);
    }
    b->power = read_i32le(r + 0x3c);
    b->prerequisite1 = read_i32le(r + 0x40);
    b->prerequisite1_houses = r[0x44];
    b->prerequisite1_level = r[0x45];
    b->prerequisite2 = read_i32le(r + 0x48);
    b->prerequisite2_houses = r[0x4c];
    b->prerequisite2_level = r[0x4d];
    b->fires_without_power = r[0x4e];
    b->death_explosion = r[0x4f];
    b->footprint = read_u32le(r + 0x50);
    b->solid_mask = read_u32le(r + 0x54);
    b->initial_flags = read_u32le(r + 0x58);
    b->kind = r[0x5c];
    b->sell_priority = r[0x5d];
    b->selection_class = r[0x5f];
    b->exit_x = (int8_t)r[0x60];
    b->exit_y = (int8_t)r[0x61];
    b->exit2_x = (int8_t)r[0x62];
    b->exit2_y = (int8_t)r[0x63];
    memcpy(b->turret_facing_frame, r + 0x64, 32);
    b->activity_rate = r[0x85];
    b->height_px = r[0x86];
    b->width_px = r[0x87];
    b->type_id = r[0x88];
    b->buildup_body_frame = r[0x89];
    b->buildup_set = r[0x8a];
    b->activity_set = r[0x8b];
    b->muzzle_explosion = r[0x8c];
}

static void decode_bullet(const uint8_t *r, BulletTemplate *b)
{
    b->speed = read_i32le(r + 0x00);
    b->damage = read_i32le(r + 0x04);
    b->flags = read_u32le(r + 0x08);
    b->fire_sound = read_i32le(r + 0x0c);
    b->element = r[0x10];
    b->hit_explosion = (int8_t)r[0x11];
    b->trail_explosion = r[0x12];
    b->class_byte = r[0x13];
    b->anti_air = r[0x14];
    b->warhead = r[0x15];
    b->range = read_i32le(r + 0x18);
}

bool templates_parse(const uint8_t *bytes, size_t size, Templates *out)
{
    if (size != TEMPLATES_FILE_SIZE) {
        return false;
    }
    memset(out, 0, sizeof *out);
    for (int i = 0; i < MAX_UNIT_TEMPLATES; i++) {
        decode_unit(bytes + BLOCK_UNITS + i * 256, &out->units[i]);
        read_fixed_string(bytes + BLOCK_UNIT_NAMES + i * DISPLAY_NAME_FIELD, DISPLAY_NAME_FIELD,
                          out->units[i].display_name, DISPLAY_NAME_FIELD);
        read_fixed_string(bytes + BLOCK_UNIT_TYPES + i * NAME_FIELD, NAME_FIELD, out->unit_type_names[i], NAME_FIELD);
    }
    for (int i = 0; i < MAX_BUILDING_TEMPLATES; i++) {
        decode_building(bytes + BLOCK_BUILDINGS + i * 268, &out->buildings[i]);
        read_fixed_string(bytes + BLOCK_BUILDING_NAMES + i * DISPLAY_NAME_FIELD, DISPLAY_NAME_FIELD,
                          out->buildings[i].display_name, DISPLAY_NAME_FIELD);
        read_fixed_string(bytes + BLOCK_BUILDING_TYPES + i * NAME_FIELD, NAME_FIELD,
                          out->building_type_names[i], NAME_FIELD);
    }
    for (int i = 0; i < MAX_BULLET_TEMPLATES; i++) {
        decode_bullet(bytes + BLOCK_BULLETS + i * 28, &out->bullets[i]);
        read_fixed_string(bytes + BLOCK_BULLET_NAMES + i * NAME_FIELD, NAME_FIELD, out->bullets[i].name, NAME_FIELD);
        out->bullet_facing_frames[i] = read_i32le(bytes + BLOCK_BULLET_FACINGS + i * 4);
    }
    for (int i = 0; i < MAX_EXPLOSION_TEMPLATES; i++) {
        out->explosions[i].frame_mask = bytes[BLOCK_EXPLOSIONS + i * 8 + 1];
        out->explosions[i].sound = read_i32le(bytes + BLOCK_EXPLOSIONS + i * 8 + 4);
        read_fixed_string(bytes + BLOCK_EXPLOSION_NAMES + i * NAME_FIELD, NAME_FIELD, out->explosions[i].name, NAME_FIELD);
        out->explosion_frames[i] = read_i32le(bytes + BLOCK_EXPLOSION_FRAMES + i * 4);
    }
    for (int i = 0; i < MAX_GRAPHICS_ELEMENTS; i++) {
        out->unit_frames[i] = read_i32le(bytes + BLOCK_UNIT_FRAMES + i * 4);
        out->unit_rotations[i] = read_i32le(bytes + BLOCK_UNIT_ROTATIONS + i * 4);
    }
    for (int i = 0; i < 120; i++) {
        out->building_element_images[i] = read_i32le(bytes + BLOCK_BUILDING_IMAGES + i * 4);
    }
    out->unit_element_count = read_i32le(bytes + BLOCK_UNIT_ELEMENT_COUNT);
    out->unit_count = bytes[BLOCK_UNIT_COUNT];
    out->explosion_element_count = read_i32le(bytes + BLOCK_EXPLOSION_ELEMENT_COUNT);
    out->explosion_count = bytes[BLOCK_EXPLOSION_COUNT];
    out->bullet_element_count = read_i32le(bytes + BLOCK_BULLET_ELEMENT_COUNT);
    out->bullet_count = bytes[BLOCK_BULLET_COUNT];
    out->building_element_count = read_i32le(bytes + BLOCK_BUILDING_ELEMENT_COUNT);
    out->building_count = bytes[BLOCK_BUILDING_COUNT];
    memcpy(out->special_ids, bytes + BLOCK_SPECIAL_IDS, sizeof out->special_ids);
    for (int i = 0; i < 64; i++) {
        out->explosion_default_flags[i] = read_u32le(bytes + BLOCK_EXPLOSION_FLAGS + i * 4);
    }
    memcpy(out->building_activity_frames, bytes + BLOCK_ACTIVITY_FRAMES, sizeof out->building_activity_frames);
    memcpy(out->building_buildup_frames, bytes + BLOCK_BUILDUP_FRAMES, sizeof out->building_buildup_frames);
    out->building_type_name_count = bytes[BLOCK_BUILDING_TYPE_COUNT];
    out->unit_type_name_count = bytes[BLOCK_UNIT_TYPE_COUNT];
    for (int i = 0; i < MAX_UNIT_TEMPLATES; i++) {
        int type = out->units[i].type_id;
        if (type < out->unit_type_name_count) {
            memcpy(out->units[i].type_name, out->unit_type_names[type], NAME_FIELD);
        }
    }
    for (int i = 0; i < MAX_BUILDING_TEMPLATES; i++) {
        int type = out->buildings[i].type_id;
        if (type < out->building_type_name_count) {
            memcpy(out->buildings[i].type_name, out->building_type_names[type], NAME_FIELD);
        }
    }
    return true;
}

bool templates_load(const char *path, Templates *out)
{
    FileBytes file;
    if (!file_bytes_read(path, &file)) {
        return false;
    }
    bool ok = templates_parse(file.bytes, file.size, out);
    file_bytes_free(&file);
    return ok;
}

static int find_name(const char *table, int stride, int count, const char *name)
{
    for (int i = 0; i < count; i++) {
        if (strcmp(table + i * stride, name) == 0) {
            return i;
        }
    }
    return -1;
}

int templates_find_unit_type(const Templates *t, const char *name)
{
    return find_name(&t->unit_type_names[0][0], NAME_FIELD, t->unit_type_name_count, name);
}

int templates_find_building_type(const Templates *t, const char *name)
{
    return find_name(&t->building_type_names[0][0], NAME_FIELD, t->building_type_name_count, name);
}

int templates_find_bullet(const Templates *t, const char *name)
{
    for (int i = 0; i < t->bullet_count; i++) {
        if (strcmp(t->bullets[i].name, name) == 0) return i;
    }
    return -1;
}

int templates_find_explosion(const Templates *t, const char *name)
{
    for (int i = 0; i < t->explosion_count; i++) {
        if (strcmp(t->explosions[i].name, name) == 0) return i;
    }
    return -1;
}
