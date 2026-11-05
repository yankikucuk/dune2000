#include "data/uib.h"
#include "data/byte_reader.h"
#include "data/file_bytes.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static bool read_string(const uint8_t *bytes, size_t size, size_t *cursor, const char **out)
{
    if (*cursor + 2 > size) {
        return false;
    }
    uint16_t length = read_u16le(bytes + *cursor);
    *cursor += 2;
    if (length == 0 || *cursor + length > size || bytes[*cursor + length - 1] != 0) {
        return false;
    }
    *out = (const char *)(bytes + *cursor);
    *cursor += length;
    return true;
}

bool uib_parse(const uint8_t *bytes, size_t size, UibKind kind, UibTable *out)
{
    memset(out, 0, sizeof *out);
    if (size < 4) {
        return false;
    }
    out->bytes = malloc(size);
    if (out->bytes == NULL) {
        return false;
    }
    memcpy(out->bytes, bytes, size);
    uint32_t count = read_u32le(out->bytes);
    out->entries = calloc(count, sizeof *out->entries);
    if (out->entries == NULL) {
        uib_free(out);
        return false;
    }
    size_t cursor = 4;
    for (uint32_t i = 0; i < count; i++) {
        UibEntry *entry = &out->entries[i];
        if (!read_string(out->bytes, size, &cursor, &entry->key)) {
            uib_free(out);
            return false;
        }
        if (kind == UIB_COLOURS) {
            if (cursor + 4 > size) {
                uib_free(out);
                return false;
            }
            entry->extra[0] = read_u32le(out->bytes + cursor);
            cursor += 4;
        } else {
            if (!read_string(out->bytes, size, &cursor, &entry->value)) {
                uib_free(out);
                return false;
            }
            if (kind == UIB_MENUS) {
                if (cursor + 8 > size) {
                    uib_free(out);
                    return false;
                }
                entry->extra[0] = read_u32le(out->bytes + cursor);
                entry->extra[1] = read_u32le(out->bytes + cursor + 4);
                cursor += 8;
            }
        }
    }
    if (cursor != size) {
        uib_free(out);
        return false;
    }
    out->count = count;
    return true;
}

bool uib_load(const char *path, UibKind kind, UibTable *out)
{
    FileBytes file;
    if (!file_bytes_read(path, &file)) {
        return false;
    }
    bool ok = uib_parse(file.bytes, file.size, kind, out);
    file_bytes_free(&file);
    return ok;
}

void uib_free(UibTable *table)
{
    free(table->entries);
    free(table->bytes);
    memset(table, 0, sizeof *table);
}

static bool equal_nocase(const char *a, const char *b)
{
    while (*a != 0 && *b != 0) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return false;
        }
        a++;
        b++;
    }
    return *a == *b;
}

int uib_find_key_nocase(const UibTable *table, const char *key)
{
    for (size_t i = 0; i < table->count; i++) {
        if (equal_nocase(table->entries[i].key, key)) {
            return (int)i;
        }
    }
    return -1;
}

int uib_find_key(const UibTable *table, const char *key)
{
    for (size_t i = 0; i < table->count; i++) {
        if (strcmp(table->entries[i].key, key) == 0) {
            return (int)i;
        }
    }
    return -1;
}
