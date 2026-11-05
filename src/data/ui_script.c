#include "data/ui_script.h"

#include "data/file_bytes.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* How many attribute lines follow a block header (spec 11.2.2). */
static const struct KeywordInfo {
    const char *name;
    int attributes;
} KEYWORDS[UI_KEYWORD_COUNT] = {
    {"BACKGROUND", 0}, {"TOGGLEBUTTON", 12}, {"BUTTON", 11}, {"GROUPBOX", 5},
    {"LISTBOX_MULTI", 16}, {"LISTBOXEMPTYSLOT", 16}, {"LISTBOX_CROPPED", 16}, {"LISTBOX", 16},
    {"CHECKBOX", 7}, {"MULTISTATEBOX", 6}, {"EDITBOXFOCUS", 5}, {"EDITBOX", 5},
    {"TEXTBOX_L_UL", 7}, {"TEXTBOX_R_UL", 7}, {"TEXTBOX_UL", 7}, {"TEXTBOX_L", 7},
    {"TEXTBOX_R", 7}, {"TEXTBOX_C", 7}, {"TEXTBOX", 7}, {"VALUEBAR_NOVAL", 11}, {"VALUEBAR", 11},
    {"ANIMATION", 3}, {"MOVIE", 2},
};

const char *ui_keyword_name(UiKeyword keyword)
{
    return KEYWORDS[keyword].name;
}

/* ---- line access ---- */

typedef struct LineList {
    char **lines;
    int count;
} LineList;

static void line_list_free(LineList *list)
{
    for (int i = 0; i < list->count; i++) free(list->lines[i]);
    free(list->lines);
}

static bool line_list_push(LineList *list, const char *text, size_t length)
{
    char **grown = realloc(list->lines, sizeof *grown * (size_t)(list->count + 1));
    if (grown == NULL) return false;
    list->lines = grown;
    char *copy = malloc(length + 1);
    if (copy == NULL) return false;
    memcpy(copy, text, length);
    copy[length] = 0;
    list->lines[list->count++] = copy;
    return true;
}

/* ReadBinaryString (0x46a9d0): u32 count, then u16 length + bytes with a NUL. */
static bool split_binary(const uint8_t *bytes, size_t size, LineList *list)
{
    if (size < 4) return false;
    uint32_t count = bytes[0] | (bytes[1] << 8) | ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
    size_t offset = 4;
    for (uint32_t i = 0; i < count; i++) {
        if (offset + 2 > size) return false;
        size_t length = bytes[offset] | (bytes[offset + 1] << 8);
        offset += 2;
        if (offset + length > size) return false;
        size_t text_length = length;
        while (text_length > 0 && bytes[offset + text_length - 1] == 0) text_length--;
        if (!line_list_push(list, (const char *)bytes + offset, text_length)) return false;
        offset += length;
    }
    return true;
}

static bool split_text(const uint8_t *bytes, size_t size, LineList *list)
{
    size_t start = 0;
    for (size_t i = 0; i <= size; i++) {
        if (i == size || bytes[i] == '\n') {
            size_t end = i;
            if (end > start && bytes[end - 1] == '\r') end--;
            if (!line_list_push(list, (const char *)bytes + start, end - start)) return false;
            start = i + 1;
        }
    }
    return true;
}

/* A binary script starts with a small count and a plausible first length;
   a text script starts with printable characters. */
static bool looks_binary(const uint8_t *bytes, size_t size)
{
    if (size < 6) return false;
    for (int i = 0; i < 4; i++) {
        if (bytes[i] >= 0x20 && bytes[i] < 0x7f && i == 3) return false;
    }
    return bytes[2] == 0 && bytes[3] == 0;
}

/* ---- tokens ---- */

/* Strip a "//" comment and the surrounding blanks. */
static void clean_line(const char *source, char *out, size_t out_size)
{
    const char *comment = strstr(source, "//");
    size_t length = comment != NULL ? (size_t)(comment - source) : strlen(source);
    while (length > 0 && isspace((unsigned char)source[length - 1])) length--;
    size_t start = 0;
    while (start < length && isspace((unsigned char)source[start])) start++;
    size_t copy = length - start;
    if (copy >= out_size) copy = out_size - 1;
    memcpy(out, source + start, copy);
    out[copy] = 0;
}

static bool starts_with_nocase(const char *text, const char *prefix)
{
    for (; *prefix; text++, prefix++) {
        if (toupper((unsigned char)*text) != toupper((unsigned char)*prefix)) return false;
    }
    return true;
}

/* The keyword of a header line, or -1: a case-sensitive prefix test in
   table order, exactly like 0x421210 (strncmp 0x4ad260), so an attribute
   line such as "ButtonUpColour" never starts a block and the order
   TEXTBOX_L_UL before TEXTBOX_L matters. */
static int match_keyword(const char *line)
{
    for (int k = 0; k < UI_KEYWORD_COUNT; k++) {
        if (strncmp(line, KEYWORDS[k].name, strlen(KEYWORDS[k].name)) == 0) return k;
    }
    return -1;
}

static bool is_end_line(const char *line)
{
    return starts_with_nocase(line, "END_");
}

/* ---- parser ---- */

bool ui_script_parse(const uint8_t *bytes, size_t size, UiScript *out)
{
    memset(out, 0, sizeof *out);
    LineList lines = {0};
    bool split = looks_binary(bytes, size) ? split_binary(bytes, size, &lines) : split_text(bytes, size, &lines);
    if (!split) {
        line_list_free(&lines);
        return false;
    }
    int capacity = 0;
    int i = 0;
    while (i < lines.count) {
        char line[UI_SCRIPT_LINE_LENGTH];
        clean_line(lines.lines[i], line, sizeof line);
        int keyword = match_keyword(line);
        if (keyword < 0) {
            i++;        /* unknown or stray line: skipped, like 0x421210 */
            continue;
        }
        if (out->count == capacity) {
            capacity = capacity == 0 ? 16 : capacity * 2;
            UiBlock *grown = realloc(out->blocks, sizeof *grown * (size_t)capacity);
            if (grown == NULL) {
                line_list_free(&lines);
                ui_script_free(out);
                return false;
            }
            out->blocks = grown;
        }
        UiBlock *block = &out->blocks[out->count++];
        memset(block, 0, sizeof *block);
        block->keyword = (UiKeyword)keyword;
        const char *rest = line + strlen(KEYWORDS[keyword].name);
        while (*rest && isspace((unsigned char)*rest)) rest++;
        snprintf(block->name, sizeof block->name, "%s", rest);
        /* "BUTTON name 0": the trailing token is ignored */
        char *space = strchr(block->name, ' ');
        if (space != NULL) *space = 0;
        i++;
        int wanted = KEYWORDS[keyword].attributes;
        while (i < lines.count && block->attribute_count < wanted) {
            clean_line(lines.lines[i], block->attributes[block->attribute_count], UI_SCRIPT_LINE_LENGTH);
            i++;
            if (is_end_line(block->attributes[block->attribute_count])) break;
            block->attribute_count++;
        }
        while (i < lines.count) {
            clean_line(lines.lines[i], line, sizeof line);
            i++;
            if (is_end_line(line)) break;
            if (line[0] == 0 || line[0] == '/') continue;   /* AddCommand ignores comments and blanks */
            if (block->command_count < UI_SCRIPT_MAX_COMMANDS) {
                snprintf(block->commands[block->command_count++], UI_SCRIPT_LINE_LENGTH, "%s", line);
            }
        }
    }
    line_list_free(&lines);
    return true;
}

bool ui_script_load(const char *data_directory, const char *registry_file, UiScript *out)
{
    char name[256];
    snprintf(name, sizeof name, "%s", registry_file);
    size_t length = strlen(name);
    /* 0x421245 overwrites the last character of the ".uid" name with 'l' */
    if (length > 0 && (name[length - 1] == 'd' || name[length - 1] == 'D')) name[length - 1] = 'l';
    if (strchr(name, '.') == NULL) snprintf(name + length, sizeof name - length, ".uil");
    char directory[1024], path[1024];
    file_path_join(directory, sizeof directory, data_directory, "UI_DATA");
    if (!file_find_nocase(directory, name, path, sizeof path)) return false;
    FileBytes file;
    if (!file_bytes_read(path, &file)) return false;
    bool ok = ui_script_parse(file.bytes, file.size, out);
    file_bytes_free(&file);
    return ok;
}

void ui_script_free(UiScript *script)
{
    free(script->blocks);
    script->blocks = NULL;
    script->count = 0;
}
