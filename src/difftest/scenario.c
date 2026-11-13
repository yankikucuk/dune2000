/*
 * Copy of difftest/common/scenario.c of the differential test rig
 * (~/Developer/experiments/dune/difftest, owner decision 18); keep the two
 * identical so the original and the port read scenarios and dumps alike.
 *
 * Scenario file reader of the differential test rig (format: difftest/README.md,
 * "Scenario files"). Line oriented: `#` starts a comment, every other line is
 * a keyword followed by its values.
 */
#include "scenario.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Order kind names: the readings of engine-spec-v2 03-units/process-order.md
   and process-order-2.md; the numbers are what counts. */
static const struct {
    const char *name;
    int kind;
} ORDER_NAMES[] = {
    {"move", 0x13},           {"attack_unit", 0x14},      {"attack_building", 0x15},
    {"attack_tile", 0x16},    {"to_refinery", 0x17},      {"guard", 0x18},
    {"scatter", 0x19},        {"retreat", 0x1a},          {"ally", 0x1b},
    {"stop_units", 0x1c},     {"stop_buildings", 0x1d},   {"building_attack_unit", 0x1e},
    {"building_attack_building", 0x1f},                   {"primary", 0x20},
    {"repair_unit", 0x21},    {"toggle_repair", 0x22},    {"sell", 0x23},
    {"build_pick", 0x24},     {"build_cancel", 0x25},     {"place", 0x26},
    {"unit_pick", 0x27},      {"unit_cancel", 0x28},      {"starport_pick", 0x29},
    {"starport_unpick", 0x2a}, {"starport_purchase", 0x2b}, {"starport_cancel", 0x2c},
    {"upgrade_pick", 0x2d},   {"upgrade_cancel", 0x2e},   {"special_action", 0x2f},
    {"special_weapon", 0x30},
};

void scenario_defaults(Scenario *scenario)
{
    memset(scenario, 0, sizeof *scenario);
    strcpy(scenario->name, "unnamed");
    scenario->mode = SCENARIO_CAMPAIGN;
    strcpy(scenario->mission, "A1V1");
    strcpy(scenario->map, "2PLAY1");
    scenario->difficulty = 1;
    scenario->seed = 1;
    scenario->last_tick = 2000;
    scenario->player_house = 0;
    scenario->player_colour = 0;
    scenario->opponents = 1;
    scenario->credits = 4000;
    scenario->start_units = 6;
    scenario->tech_level = 7;
    scenario->crates = 0;
    scenario->worms = 0;
    scenario->depth = 16;
}

int scenario_order_kind(const char *name)
{
    for (size_t i = 0; i < sizeof ORDER_NAMES / sizeof ORDER_NAMES[0]; i++) {
        if (strcmp(ORDER_NAMES[i].name, name) == 0) return ORDER_NAMES[i].kind;
    }
    if (isdigit((unsigned char)name[0])) {
        long value = strtol(name, NULL, 0);
        if (value >= 0x13 && value <= 0x32) return (int)value;
    }
    return 0;
}

bool scenario_input_due(const ScenarioInput *input, uint32_t tick, uint32_t frame)
{
    return input->tick < tick || (input->tick == tick && input->frame <= frame);
}

bool scenario_dumps_at(const Scenario *scenario, uint32_t tick)
{
    for (int i = 0; i < scenario->dump_count; i++) {
        if (scenario->dump_ticks[i] == tick) return true;
    }
    return false;
}

/* Strip the comment and the trailing white space of a line in place. */
static void strip_line(char *line)
{
    char *hash = strchr(line, '#');
    if (hash != NULL) *hash = 0;
    size_t length = strlen(line);
    while (length > 0 && isspace((unsigned char)line[length - 1])) line[--length] = 0;
}

/* Copy a value into a fixed-size field, refusing values that do not fit. */
static bool copy_word(char *field, size_t field_size, const char *value)
{
    if (value == NULL || strlen(value) >= field_size) return false;
    strcpy(field, value);
    return true;
}

static bool parse_number(const char *text, long *value)
{
    if (text == NULL || *text == 0) return false;
    char *end = NULL;
    *value = strtol(text, &end, 0);
    return end != NULL && *end == 0;
}

/* Parse "a,b,c" into a word list. */
static bool parse_list(const char *text, uint16_t *list, uint16_t *count)
{
    char copy[512];
    if (strlen(text) >= sizeof copy) return false;
    strcpy(copy, text);
    *count = 0;
    for (char *item = strtok(copy, ","); item != NULL; item = strtok(NULL, ",")) {
        long value;
        if (*count >= SCENARIO_MAX_LIST || !parse_number(item, &value)) return false;
        list[(*count)++] = (uint16_t)value;
    }
    return true;
}

/* `order <tick> <kind> key=value ...` */
static bool parse_order(char **words, int word_count, ScenarioOrder *order, const char **reason)
{
    long value;
    memset(order, 0, sizeof *order);
    order->target_slot = 0xffff;
    order->target_side = 0xff;
    if (word_count < 3 || !parse_number(words[1], &value) || value < 0) {
        *reason = "expected: order <tick> <kind> [key=value ...]";
        return false;
    }
    order->tick = (uint32_t)value;
    int kind = scenario_order_kind(words[2]);
    if (kind == 0) {
        *reason = "unknown order kind";
        return false;
    }
    order->kind = (uint8_t)kind;
    for (int i = 3; i < word_count; i++) {
        char *equals = strchr(words[i], '=');
        if (equals == NULL) {
            *reason = "order parameters are key=value";
            return false;
        }
        *equals = 0;
        const char *key = words[i];
        const char *text = equals + 1;
        if (strcmp(key, "list") == 0 || strcmp(key, "units") == 0 || strcmp(key, "slots") == 0) {
            if (!parse_list(text, order->list, &order->count)) {
                *reason = "bad list";
                return false;
            }
            continue;
        }
        if (strcmp(key, "target") == 0) {
            long side, slot;
            char copy[64];
            if (!copy_word(copy, sizeof copy, text) || strchr(copy, ':') == NULL) {
                *reason = "target is side:slot";
                return false;
            }
            char *colon = strchr(copy, ':');
            *colon = 0;
            if (!parse_number(copy, &side) || !parse_number(colon + 1, &slot)) {
                *reason = "target is side:slot";
                return false;
            }
            order->target_side = (uint8_t)side;
            order->target_slot = (uint16_t)slot;
            continue;
        }
        if (!parse_number(text, &value)) {
            *reason = "order parameter is not a number";
            return false;
        }
        if (strcmp(key, "side") == 0) order->side = (uint8_t)value;
        else if (strcmp(key, "x") == 0) order->x = (uint16_t)value;
        else if (strcmp(key, "y") == 0) order->y = (uint16_t)value;
        else if (strcmp(key, "bx") == 0) order->building_x = (uint8_t)value;
        else if (strcmp(key, "by") == 0) order->building_y = (uint8_t)value;
        else if (strcmp(key, "param") == 0) {
            order->list[0] = (uint16_t)value;
            order->count = 1;
        } else {
            *reason = "unknown order parameter";
            return false;
        }
    }
    return true;
}

/* Input event names: the window messages (ScenarioInputKind), and the
   shorthands that expand to two events, the second in the next frame. */
static const struct {
    const char *name;
    int first, second;          /* kinds; second -1 when there is none */
    bool takes_key;
} INPUT_NAMES[] = {
    {"mouse", INPUT_MOUSE_MOVE, -1, false},
    {"left_down", INPUT_LEFT_DOWN, -1, false},
    {"left_up", INPUT_LEFT_UP, -1, false},
    {"left_double", INPUT_LEFT_DOUBLE, -1, false},
    {"right_down", INPUT_RIGHT_DOWN, -1, false},
    {"right_up", INPUT_RIGHT_UP, -1, false},
    {"key_down", INPUT_KEY_DOWN, -1, true},
    {"key_up", INPUT_KEY_UP, -1, true},
    {"click", INPUT_LEFT_DOWN, INPUT_LEFT_UP, false},
    {"right_click", INPUT_RIGHT_DOWN, INPUT_RIGHT_UP, false},
    {"key", INPUT_KEY_DOWN, INPUT_KEY_UP, true},
};

/* Append one input event, keeping (tick, frame) order. */
static bool add_input(Scenario *scenario, const ScenarioInput *input, const char **reason)
{
    if (scenario->input_count >= SCENARIO_MAX_INPUTS) {
        *reason = "too many input events";
        return false;
    }
    if (scenario->input_count > 0) {
        const ScenarioInput *last = &scenario->inputs[scenario->input_count - 1];
        if (input->tick < last->tick || (input->tick == last->tick && input->frame < last->frame)) {
            *reason = "input events must be in (tick, frame) order";
            return false;
        }
    }
    scenario->inputs[scenario->input_count++] = *input;
    return true;
}

/* `input <tick>[+<frame>] <event> <x> <y>` or `input <tick>[+<frame>] <key event> <virtual key>` */
static bool parse_input(char **words, int word_count, Scenario *scenario, const char **reason)
{
    if (word_count < 3) {
        *reason = "expected: input <tick>[+<frame>] <event> ...";
        return false;
    }
    ScenarioInput input;
    memset(&input, 0, sizeof input);
    char when[32];
    if (!copy_word(when, sizeof when, words[1])) {
        *reason = "bad input tick";
        return false;
    }
    long value;
    char *plus = strchr(when, '+');
    if (plus != NULL) {
        *plus = 0;
        if (!parse_number(plus + 1, &value) || value < 0) {
            *reason = "bad input frame";
            return false;
        }
        input.frame = (uint32_t)value;
    }
    if (!parse_number(when, &value) || value < 0) {
        *reason = "bad input tick";
        return false;
    }
    input.tick = (uint32_t)value;
    for (size_t i = 0; i < sizeof INPUT_NAMES / sizeof INPUT_NAMES[0]; i++) {
        if (strcmp(INPUT_NAMES[i].name, words[2]) != 0) continue;
        if (INPUT_NAMES[i].takes_key) {
            if (word_count != 4 || !parse_number(words[3], &value) || value <= 0 || value > 0xff) {
                *reason = "a key event takes one virtual-key code (1 .. 0xff)";
                return false;
            }
            input.key = (uint8_t)value;
        } else {
            long x, y;
            if (word_count != 5 || !parse_number(words[3], &x) || !parse_number(words[4], &y) || x < 0 || y < 0 ||
                x > 0xffff || y > 0xffff) {
                *reason = "a mouse event takes x and y";
                return false;
            }
            input.x = (uint16_t)x;
            input.y = (uint16_t)y;
        }
        input.kind = (uint8_t)INPUT_NAMES[i].first;
        if (!add_input(scenario, &input, reason)) return false;
        if (INPUT_NAMES[i].second < 0) return true;
        input.kind = (uint8_t)INPUT_NAMES[i].second;
        input.frame++;
        return add_input(scenario, &input, reason);
    }
    *reason = "unknown input event";
    return false;
}

/* `dump every N` or `dump T1 T2 ...` */
static bool parse_dump(char **words, int word_count, Scenario *scenario, const char **reason)
{
    long value;
    if (word_count == 3 && strcmp(words[1], "every") == 0) {
        if (!parse_number(words[2], &value) || value <= 0) {
            *reason = "dump every <positive ticks>";
            return false;
        }
        for (uint32_t tick = (uint32_t)value; tick <= scenario->last_tick; tick += (uint32_t)value) {
            if (scenario->dump_count >= SCENARIO_MAX_DUMPS) {
                *reason = "too many dump ticks";
                return false;
            }
            scenario->dump_ticks[scenario->dump_count++] = tick;
        }
        return true;
    }
    for (int i = 1; i < word_count; i++) {
        if (!parse_number(words[i], &value) || value < 0) {
            *reason = "dump ticks are numbers";
            return false;
        }
        if (scenario->dump_count >= SCENARIO_MAX_DUMPS) {
            *reason = "too many dump ticks";
            return false;
        }
        scenario->dump_ticks[scenario->dump_count++] = (uint32_t)value;
    }
    return true;
}

/* One keyword line. `ticks` must come before `dump every`, which expands
   up to the last tick. */
static bool parse_line(char **words, int word_count, Scenario *scenario, const char **reason)
{
    const char *key = words[0];
    long value;
    if (strcmp(key, "order") == 0) {
        if (scenario->order_count >= SCENARIO_MAX_ORDERS) {
            *reason = "too many orders";
            return false;
        }
        if (!parse_order(words, word_count, &scenario->orders[scenario->order_count], reason)) return false;
        if (scenario->order_count > 0 &&
            scenario->orders[scenario->order_count].tick < scenario->orders[scenario->order_count - 1].tick) {
            *reason = "orders must be in tick order";
            return false;
        }
        scenario->order_count++;
        return true;
    }
    if (strcmp(key, "dump") == 0) return parse_dump(words, word_count, scenario, reason);
    if (strcmp(key, "input") == 0) return parse_input(words, word_count, scenario, reason);
    if (word_count != 2) {
        *reason = "expected: keyword value";
        return false;
    }
    const char *text = words[1];
    if (strcmp(key, "name") == 0) return copy_word(scenario->name, sizeof scenario->name, text) || (*reason = "name too long", false);
    if (strcmp(key, "mode") == 0) {
        if (strcmp(text, "campaign") == 0) scenario->mode = SCENARIO_CAMPAIGN;
        else if (strcmp(text, "skirmish") == 0) scenario->mode = SCENARIO_SKIRMISH;
        else {
            *reason = "mode is campaign or skirmish";
            return false;
        }
        return true;
    }
    if (strcmp(key, "mission") == 0) return copy_word(scenario->mission, sizeof scenario->mission, text) || (*reason = "mission too long", false);
    if (strcmp(key, "map") == 0) return copy_word(scenario->map, sizeof scenario->map, text) || (*reason = "map too long", false);
    if (!parse_number(text, &value)) {
        *reason = "value is not a number";
        return false;
    }
    if (strcmp(key, "difficulty") == 0) scenario->difficulty = (int)value;
    else if (strcmp(key, "seed") == 0) scenario->seed = (uint32_t)value;
    else if (strcmp(key, "ticks") == 0) scenario->last_tick = (uint32_t)value;
    else if (strcmp(key, "house") == 0) scenario->player_house = (int)value;
    else if (strcmp(key, "colour") == 0) scenario->player_colour = (int)value;
    else if (strcmp(key, "opponents") == 0) scenario->opponents = (int)value;
    else if (strcmp(key, "credits") == 0) scenario->credits = (int)value;
    else if (strcmp(key, "units") == 0) scenario->start_units = (int)value;
    else if (strcmp(key, "techlevel") == 0) scenario->tech_level = (int)value;
    else if (strcmp(key, "crates") == 0) scenario->crates = (int)value;
    else if (strcmp(key, "worms") == 0) scenario->worms = (int)value;
    else if (strcmp(key, "depth") == 0) {
        if (value != 8 && value != 16) {
            *reason = "depth is 8 or 16";
            return false;
        }
        scenario->depth = (int)value;
    } else {
        *reason = "unknown keyword";
        return false;
    }
    return true;
}

bool scenario_load(const char *path, Scenario *scenario, char *error, int error_size)
{
    scenario_defaults(scenario);
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        snprintf(error, (size_t)error_size, "%s: cannot open", path);
        return false;
    }
    char line[1024];
    int line_number = 0;
    bool ok = true;
    while (ok && fgets(line, sizeof line, file) != NULL) {
        line_number++;
        strip_line(line);
        char *words[SCENARIO_MAX_WORDS];
        int word_count = 0;
        bool too_many = false;
        for (char *word = strtok(line, " \t\r\n"); word != NULL; word = strtok(NULL, " \t\r\n")) {
            if (word_count == SCENARIO_MAX_WORDS) {
                too_many = true;    /* an error, not a silently shortened line */
                break;
            }
            words[word_count++] = word;
        }
        if (word_count == 0) continue;
        const char *reason = "too many words on the line (split a long dump list)";
        if (too_many || !parse_line(words, word_count, scenario, &reason)) {
            snprintf(error, (size_t)error_size, "%s:%d: %s", path, line_number, reason);
            ok = false;
        }
    }
    fclose(file);
    return ok;
}
