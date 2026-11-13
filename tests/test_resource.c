/* Builds a synthetic .R8 stream (spec 4.2) and checks the walker. */
#include "data/resource.h"
#include "test_support.h"

#include <string.h>

static size_t put_i32(uint8_t *out, int32_t value)
{
    out[0] = (uint8_t)value; out[1] = (uint8_t)(value >> 8);
    out[2] = (uint8_t)(value >> 16); out[3] = (uint8_t)(value >> 24);
    return 4;
}

static size_t put_entry(uint8_t *out, uint8_t flag, int width, int height, bool with_palette)
{
    size_t n = 0;
    out[n++] = flag;
    n += put_i32(out + n, width);
    n += put_i32(out + n, height);
    n += put_i32(out + n, 3);        /* hot spot x */
    n += put_i32(out + n, 4);        /* hot spot y */
    n += put_i32(out + n, 1);        /* pixels present */
    n += put_i32(out + n, with_palette ? 1 : 0);
    out[n++] = 8; out[n++] = (uint8_t)height; out[n++] = (uint8_t)width; out[n++] = 0;
    for (int i = 0; i < width * height; i++) {
        out[n++] = (uint8_t)(i + 1);
    }
    if (with_palette && flag == 1) {
        memset(out + n, 0, 8);
        out[n + 4] = 1;              /* the palette record's +0x4: colours follow */
        n += 8;
        for (int i = 0; i < 256; i++) {
            out[n++] = (uint8_t)i; out[n++] = 0;
        }
    }
    return n;
}

int main(void)
{
    uint8_t stream[2048];
    size_t size = 0;
    stream[size++] = 0;                                   /* empty slot */
    size += put_entry(stream + size, 1, 4, 2, true);      /* image with palette */
    size += put_entry(stream + size, 2, 2, 2, true);      /* reuses the palette */
    size += put_entry(stream + size, 2, 1, 1, false);     /* flag 2 without its palette flag: none (0x449630) */

    Resource resource;
    EXPECT(resource_parse(stream, size, &resource));
    EXPECT(resource.count == 4);
    EXPECT(resource.images[0].pixels == NULL);
    EXPECT(resource.images[1].width == 4 && resource.images[1].height == 2);
    EXPECT(resource.images[1].hot_spot_x == 3 && resource.images[1].hot_spot_y == 4);
    EXPECT(resource.images[1].pixels[0] == 1 && resource.images[1].pixels[7] == 8);
    EXPECT(resource.images[1].palette != NULL && resource.images[1].palette[5] == 5);
    EXPECT(resource.images[2].palette == resource.images[1].palette);
    EXPECT(resource.images[3].palette == NULL);
    resource_free(&resource);

    /* a flag-1 palette record whose +0x4 is 0 is 'Invalid palette' */
    uint8_t bad[1024];
    size_t bad_size = put_entry(bad, 1, 1, 1, true);
    bad[1 + 28 + 1 + 4] = 0;
    EXPECT(!resource_parse(bad, bad_size, &resource));

    /* A truncated stream must be rejected. */
    EXPECT(!resource_parse(stream, size - 1, &resource));
    return 0;
}
