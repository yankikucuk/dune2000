#include "data/game_tables.h"
#include "data/byte_reader.h"

#include <string.h>

bool armour_parse(const uint8_t *bytes, size_t size, ArmourTable *out)
{
    if (size != 2702) {
        return false;
    }
    memset(out, 0, sizeof *out);
    for (int w = 0; w < 30; w++) {
        const uint8_t *record = bytes + w * 20;
        memcpy(out->percent[w], record, 12);
        out->radius[w] = read_i32le(record + 0x0c);
        out->infantry_death[w] = record[0x10];
        read_fixed_string(bytes + 600 + w * 50, 50, out->warhead_name[w], 50);
    }
    for (int c = 0; c < 12; c++) {
        read_fixed_string(bytes + 2100 + c * 50, 50, out->class_name[c], 50);
    }
    out->warhead_count = bytes[2700];
    out->class_count = bytes[2701];
    return true;
}

bool speed_parse(const uint8_t *bytes, size_t size, SpeedTable *out)
{
    if (size != 384) {
        return false;
    }
    for (int type = 0; type < 8; type++) {
        for (int cls = 0; cls < 4; cls++) {
            out->factor[type][cls] = read_f32le(bytes + (type * 4 + cls) * 4);
        }
    }
    for (int cls = 0; cls < 8; cls++) {
        read_fixed_string(bytes + 128 + cls * 32, 32, out->class_name[cls], 32);
    }
    return true;
}

bool vars_parse(const uint8_t *bytes, size_t size, GameVars *out)
{
    if (size != 80) {
        return false;
    }
    out->harvest_unload_delay = read_i32le(bytes + 0x00);
    out->harvest_blob_value = read_i32le(bytes + 0x04);
    out->harvest_load_spice_delay = read_i32le(bytes + 0x08);
    out->starport_update_delay = read_i32le(bytes + 0x0c);
    out->starport_stock_increase_delay = read_i32le(bytes + 0x10);
    out->starport_stock_increase_prob = read_i32le(bytes + 0x14);
    out->starport_cost_variation_percent = read_i32le(bytes + 0x18);
    out->starport_frigate_delay = read_i32le(bytes + 0x1c);
    out->refinery_explosion_offset_x = read_i32le(bytes + 0x20);
    out->refinery_explosion_offset_y = read_i32le(bytes + 0x24);
    out->harvester_drive_distance = read_i32le(bytes + 0x28);
    out->repair_drive_distance = read_i32le(bytes + 0x2c);
    out->building_repair_value = read_i32le(bytes + 0x30);
    out->unit_repair_value = read_i32le(bytes + 0x34);
    out->single_player_delay = read_i32le(bytes + 0x38);
    out->number_of_fremen = bytes[0x3c];
    out->sandworm_appetite = bytes[0x3d];
    out->sandworm_initial_sleep = bytes[0x3e];
    out->sandworm_fed_sleep = bytes[0x3f];
    out->sandworm_shot_sleep = bytes[0x40];
    out->number_of_crates = bytes[0x41];
    out->crates_per_player = bytes[0x42];
    out->devastator_explode_delay = bytes[0x43];
    out->ignore_distance = read_i32le(bytes + 0x44);
    out->crate_cash = read_i32le(bytes + 0x48);
    out->show_warnings = bytes[0x4c];
    out->death_hand_accuracy = bytes[0x4d];
    return true;
}

bool tile_data_parse(const uint8_t *bytes, size_t size, TileData *out)
{
    if (size != 4000) {
        return false;
    }
    for (int i = 0; i < 1000; i++) {
        out->entry[i] = read_u32le(bytes + i * 4);
    }
    return true;
}

bool smoke_parse(const uint8_t *bytes, size_t size, SmokeEmitters out[100])
{
    if (size != 3300) {
        return false;
    }
    for (int b = 0; b < 100; b++) {
        const uint8_t *record = bytes + b * 33;
        out[b].count = record[0] > 8 ? 8 : record[0];
        for (int i = 0; i < 8; i++) {
            out[b].x[i] = (int8_t)record[1 + i];
            out[b].y[i] = (int8_t)record[9 + i];
            out[b].explosion[i] = record[0x11 + i];
            out[b].period[i] = record[0x19 + i];
        }
    }
    return true;
}

bool techpos_parse(const uint8_t *bytes, size_t size, StartingUnit out[10][10])
{
    if (size != 500) {
        return false;
    }
    for (int level = 0; level < 10; level++) {
        for (int entry = 0; entry < 10; entry++) {
            const uint8_t *record = bytes + (level * 10 + entry) * 5;
            memcpy(out[level][entry].template_by_house, record, 3);
            out[level][entry].dx = (int8_t)record[3];
            out[level][entry].dy = (int8_t)record[4];
        }
    }
    return true;
}

bool colours_parse(const uint8_t *bytes, size_t size, uint16_t out[8][16])
{
    if (size != 256) {
        return false;
    }
    for (int row = 0; row < 8; row++) {
        for (int shade = 0; shade < 16; shade++) {
            out[row][shade] = read_u16le(bytes + (row * 16 + shade) * 2);
        }
    }
    return true;
}

bool font_map_parse(const uint8_t *bytes, size_t size, uint8_t out[256])
{
    if (size != 256) {
        return false;
    }
    memcpy(out, bytes, 256);
    return true;
}

bool circles_parse(const uint8_t *bytes, size_t size, CircleBitmaps *out)
{
    if (size != 680) {
        return false;
    }
    memcpy(out->pixels, bytes, 680);
    int offset = 0;
    for (int r = 0; r < 8; r++) {
        out->offset[r] = offset;
        offset += (2 * r + 1) * (2 * r + 1);
    }
    return true;
}
