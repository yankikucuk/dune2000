/* .R8 / .R16 resource streams (spec 4.2): a sequence of TImage entries. */
#ifndef DUNE2000_DATA_RESOURCE_H
#define DUNE2000_DATA_RESOURCE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* One image of a resource. Pixels are 8-bit indexes (depth 8) or 5:5:5 words (depth 16). */
typedef struct ResourceImage {
    int32_t width;
    int32_t height;
    int32_t hot_spot_x;   /* subtracted from the draw position by every sprite pass (spec 4.1) */
    int32_t hot_spot_y;
    uint8_t depth;        /* 4, 8 or 16 bits per pixel */
    const uint8_t *pixels;      /* NULL for an empty slot or a header without data */
    const uint16_t *palette;    /* 256 x 5:5:5 entries, shared with later flag-2 entries; NULL if none */
    uint8_t full_height;  /* TImage +0x19: low byte of the uncropped height (the building smoke, 0x483e05) */
    uint8_t full_width;   /* TImage +0x1a: low byte of the uncropped width */
} ResourceImage;

typedef struct Resource {
    uint8_t *bytes;         /* owned copy of the file */
    size_t size;
    ResourceImage *images;  /* one per entry, including empty slots (width 0) */
    size_t count;
} Resource;

/* Walk a resource stream. Returns false when an entry runs past the end of the data. */
bool resource_parse(const uint8_t *bytes, size_t size, Resource *out);

/* Load and parse a resource file. */
bool resource_load_file(const char *path, Resource *out);

void resource_free(Resource *resource);

#endif
