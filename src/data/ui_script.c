#include "data/ui_script.h"

#include "data/file_bytes.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The record readers of LoadInterface (0x421210, uil-record-readers.md):
   how many fixed lines follow the header, and the end line with the
   length its strncmp compares (a length past the string's end makes the
   compare exact, NUL included). */
static const struct KeywordInfo {
    const char *name;
    int attributes;
    const char *end;
    size_t end_length;
} KEYWORDS[UI_KEYWORD_COUNT] = {
    {"BACKGROUND", 0, "END_BACKGROUND", 0xe}, {"TOGGLEBUTTON", 12, "END_TOGGLEBUTTON", 0xa},
    {"BUTTON", 11, "END_BUTTON", 0xa}, {"GROUPBOX", 5, "END_GROUPBOX", 0xc},
    {"LISTBOX_MULTI", 16, "END_LISTBOX", 0xb}, {"LISTBOXEMPTYSLOT", 16, "END_LISTBOX", 0xb},
    {"LISTBOX_CROPPED", 16, "END_LISTBOX", 0xb}, {"LISTBOX", 16, "END_LISTBOX", 0xb},
    {"CHECKBOX", 7, "END_CHECKBOX", 0xc}, {"MULTISTATEBOX", 6, "END_MULTISTATEBOX", 0x12},
    {"EDITBOXFOCUS", 5, "END_EDITBOX", 0xc}, {"EDITBOX", 5, "END_EDITBOX", 0xc},
    {"TEXTBOX_L_UL", 7, "END_TEXTBOX", 0xc}, {"TEXTBOX_R_UL", 7, "END_TEXTBOX", 0xc},
    {"TEXTBOX_UL", 7, "END_TEXTBOX", 0xc}, {"TEXTBOX_L", 7, "END_TEXTBOX", 0xc},
    {"TEXTBOX_R", 7, "END_TEXTBOX", 0xc}, {"TEXTBOX_C", 7, "END_TEXTBOX", 0xc}, {"TEXTBOX", 7, "END_TEXTBOX", 0xc},
    {"VALUEBAR_NOVAL", 11, "END_VALUEBAR", 0xc}, {"VALUEBAR", 11, "END_VALUEBAR", 0xc},
    {"ANIMATION", 3, "END_ANIMATION", 0xd}, {"MOVIE", 2, "END_MOVIE", 9},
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

/* ---- tokens (GetIntToken 0x475d50, GetToken 0x475da0) ---- */

static bool is_blank(char c)
{
    return c == ' ' || c == '\t';
}

/* Skip `n` words: a word ends at a blank, and the run of blanks after it
   is skipped. The original walks past the line's end when the line has
   fewer words; the port stops at the end. */
static const char *skip_words(const char *p, int n)
{
    while (n > 0 && *p) {
        if (!is_blank(*p)) {
            p++;
        } else {
            while (is_blank(*p)) p++;
            n--;
        }
    }
    return p;
}

void ui_token(const char *line, int n, char *out, size_t out_size)
{
    const char *p = skip_words(line, n);
    size_t length = 0;
    while (p[length] != 0 && !is_blank(p[length])) length++;
    if (length >= out_size) length = out_size - 1;
    memcpy(out, p, length);
    out[length] = 0;
}

int ui_int_token(const char *line, int n)
{
    const char *p = line;
    while (is_blank(*p)) p++;
    return atoi(skip_words(p, n));
}

/* The keyword of a header line, or -1: a case-sensitive prefix test on
   the raw line in table order, exactly like 0x421210 (strncmp 0x4ad260),
   so the header must start in column 0, an attribute line such as
   "ButtonUpColour" never starts a block and TEXTBOX_L_UL is tested before
   TEXTBOX_L. */
static int match_keyword(const char *line)
{
    for (int k = 0; k < UI_KEYWORD_COUNT; k++) {
        if (strncmp(line, KEYWORDS[k].name, strlen(KEYWORDS[k].name)) == 0) return k;
    }
    return -1;
}

static bool is_end_line(UiKeyword keyword, const char *line)
{
    return strncmp(line, KEYWORDS[keyword].end, KEYWORDS[keyword].end_length) == 0;
}

static void copy_line(char *out, const char *line)
{
    size_t length = strlen(line);
    if (length >= UI_SCRIPT_LINE_LENGTH) length = UI_SCRIPT_LINE_LENGTH - 1;
    memcpy(out, line, length);
    out[length] = 0;
}

/* ---- parser ---- */

/* One record (the readers 0x4216c0 .. 0x4240f0): the name is word 1 of
   the header, the fixed lines are taken whatever they hold, then every
   line up to the end line is a command line (CUIObject::AddCommand
   filters them). Returns the index of the line after the record. */
static int read_record(const LineList *lines, int i, UiKeyword keyword, UiBlock *block)
{
    memset(block, 0, sizeof *block);
    block->keyword = keyword;
    ui_token(lines->lines[i], 1, block->name, sizeof block->name);
    i++;
    for (int k = 0; k < KEYWORDS[keyword].attributes && i < lines->count; k++, i++) {
        copy_line(block->attributes[block->attribute_count++], lines->lines[i]);
    }
    while (i < lines->count) {
        const char *line = lines->lines[i++];
        if (is_end_line(keyword, line)) break;
        if (keyword == UI_KEYWORD_BACKGROUND) continue;      /* a background has no commands */
        if (block->command_count < UI_SCRIPT_MAX_LINES) copy_line(block->commands[block->command_count++], line);
    }
    return i;
}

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
        int keyword = match_keyword(lines.lines[i]);
        if (keyword < 0) {
            i++;        /* 0x421692: any other line is dropped */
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
        i = read_record(&lines, i, (UiKeyword)keyword, &out->blocks[out->count++]);
    }
    line_list_free(&lines);
    return true;
}

bool ui_script_load(const char *data_directory, const char *registry_file, UiScript *out)
{
    char name[256];
    snprintf(name, sizeof name, "%s", registry_file);
    size_t length = strlen(name);
    /* 0x421226: the binary build overwrites the last character of the
       name with 'l' (MainMenu.uid -> MainMenu.uil, LH1MIS.UIL -> LH1MIS.UIl) */
    if (length > 0) name[length - 1] = 'l';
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
