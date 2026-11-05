/* .UIB string tables (spec 11.1): text.uib, samples.uib, menus.uib, colours.uib. */
#ifndef DUNE2000_DATA_UIB_H
#define DUNE2000_DATA_UIB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct UibEntry {
    const char *key;
    const char *value;      /* NULL for colours.uib */
    uint32_t extra[2];      /* menus.uib flags, or the 4 colour bytes packed little-endian in extra[0] */
} UibEntry;

typedef enum UibKind { UIB_STRINGS, UIB_MENUS, UIB_COLOURS } UibKind;

typedef struct UibTable {
    uint8_t *bytes;         /* owned copy */
    UibEntry *entries;
    size_t count;
} UibTable;

bool uib_parse(const uint8_t *bytes, size_t size, UibKind kind, UibTable *out);
bool uib_load(const char *path, UibKind kind, UibTable *out);
void uib_free(UibTable *table);

/* Case-insensitive lookup of a key (lookup_text 0x475f90); -1 when missing. */
int uib_find_key_nocase(const UibTable *table, const char *key);
/* Case-sensitive lookup (lookup_sound 0x4760c0 returns 0 for a miss, here -1). */
int uib_find_key(const UibTable *table, const char *key);

#endif
