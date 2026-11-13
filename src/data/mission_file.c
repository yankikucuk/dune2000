#include "data/mission_file.h"
#include "data/byte_reader.h"
#include "data/file_bytes.h"

#include <string.h>

enum {
    MIS_TECH = 0x00000, MIS_CASH = 0x00008, MIS_HOUSE = 0x00050, MIS_OPPONENT = 0x00058,
    MIS_DIPLOMACY = 0x0ee18, MIS_EVENTS = 0x0ee58, MIS_CONDITIONS = 0x10058, MIS_TILESET = 0x10598,
    MIS_ATTRIBUTES = 0x10660, MIS_EVENT_COUNT = 0x10728, MIS_CONDITION_COUNT = 0x10729, MIS_TIMER = 0x1072a
};

bool mission_parse(const uint8_t *bytes, size_t size, MissionFile *out)
{
    if (size < MISSION_FILE_SIZE) {
        return false;
    }
    memset(out, 0, sizeof *out);
    for (int s = 0; s < SIDE_COUNT; s++) {
        out->tech_level[s] = bytes[MIS_TECH + s];
        out->starting_cash[s] = read_i32le(bytes + MIS_CASH + s * 4);
        out->house[s] = bytes[MIS_HOUSE + s];
        memcpy(out->opponent[s], bytes + MIS_OPPONENT + s * OPPONENT_RECORD_SIZE, OPPONENT_RECORD_SIZE);
        memcpy(out->diplomacy[s], bytes + MIS_DIPLOMACY + s * SIDE_COUNT, SIDE_COUNT);
    }
    for (int e = 0; e < MAX_EVENTS; e++) {
        const uint8_t *r = bytes + MIS_EVENTS + e * 72;
        MissionEvent *event = &out->events[e];
        event->x = read_i32le(r);
        event->y = read_i32le(r + 4);
        event->value = read_i32le(r + 8);
        event->condition_count = r[0x0c];
        event->action = r[0x0d];
        event->unit_count = r[0x0e];
        event->side = r[0x0f];
        event->second_side = r[0x10];
        event->allegiance = r[0x11];
        event->deploy_action = r[0x12];
        memcpy(event->condition, r + 0x13, EVENT_CONDITION_SLOTS);
        memcpy(event->negate, r + 0x21, EVENT_CONDITION_SLOTS);
        memcpy(event->unit, r + 0x2f, EVENT_UNIT_SLOTS);
        event->message_id = read_i32le(r + 0x44);
    }
    for (int c = 0; c < MAX_CONDITIONS; c++) {
        const uint8_t *r = bytes + MIS_CONDITIONS + c * 28;
        MissionCondition *condition = &out->conditions[c];
        condition->timer = read_i32le(r);
        condition->timer_copy = read_i32le(r + 4);
        condition->value = read_i32le(r + 8);
        condition->x = read_i32le(r + 0x0c);
        condition->y = read_i32le(r + 0x10);
        condition->percentage = read_f32le(r + 0x14);
        condition->side = r[0x18];
        condition->type = r[0x19];
        condition->building = r[0x1a];
        condition->unit_or_operator = r[0x1b];
    }
    read_fixed_string(bytes + MIS_TILESET, 200, out->tileset, sizeof out->tileset);
    read_fixed_string(bytes + MIS_ATTRIBUTES, 200, out->attributes, sizeof out->attributes);
    out->event_count = bytes[MIS_EVENT_COUNT];
    out->condition_count = bytes[MIS_CONDITION_COUNT];
    out->timer = read_i32le(bytes + MIS_TIMER);
    return true;
}

bool mission_load(const char *path, MissionFile *out)
{
    FileBytes file;
    if (!file_bytes_read(path, &file)) {
        return false;
    }
    bool ok = mission_parse(file.bytes, file.size, out);
    file_bytes_free(&file);
    return ok;
}

int32_t opponent_i32(const MissionFile *m, int side, int offset)
{
    return read_i32le(&m->opponent[side][offset]);
}

float opponent_f32(const MissionFile *m, int side, int offset)
{
    return read_f32le(&m->opponent[side][offset]);
}

bool campaign_parse(const uint8_t *bytes, size_t size, CampaignRecord out[30])
{
    if (size != 30 * 260) {
        return false;
    }
    for (int i = 0; i < 30; i++) {
        const uint8_t *r = bytes + i * 260;
        CampaignRecord *c = &out[i];
        memset(c, 0, sizeof *c);
        c->region1 = r[0x00];
        c->region2 = r[0x01];
        read_fixed_string(r + 0x02, 5, c->stem1, sizeof c->stem1);
        read_fixed_string(r + 0x07, 5, c->stem2, sizeof c->stem2);
        c->direction1 = read_i32le(r + 0x0c);
        c->direction2 = read_i32le(r + 0x10);
        c->marker1_x = read_i32le(r + 0x14);
        c->marker1_y = read_i32le(r + 0x18);
        c->marker2_x = read_i32le(r + 0x1c);
        c->marker2_y = read_i32le(r + 0x20);
        memcpy(c->regions_atreides, r + 0x24, 3);
        memcpy(c->regions_harkonnen, r + 0x27, 3);
        memcpy(c->regions_ordos, r + 0x2a, 3);
        c->score_multiplier = read_f32le(r + 0x30);
        for (int h = 0; h < 3; h++) {
            c->voice_house[h] = read_i32le(r + 0x34 + h * 4);
            read_fixed_string(r + 0x40 + h * 60, 60, c->voice_sample[h], 60);
        }
        read_fixed_string(r + 0xf4, 12, c->music, sizeof c->music);
        c->enemy_house = read_i32le(r + 0x100);
    }
    return true;
}

bool campaign_load(const char *path, CampaignRecord out[30])
{
    FileBytes file;
    if (!file_bytes_read(path, &file)) {
        return false;
    }
    bool ok = campaign_parse(file.bytes, file.size, out);
    file_bytes_free(&file);
    return ok;
}
