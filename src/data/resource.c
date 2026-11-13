#include "data/resource.h"
#include "data/file_bytes.h"

#include <stdlib.h>
#include <string.h>

static int32_t read_i32(const uint8_t *p)
{
    return (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}

/* Count entries first so that the image table can be allocated once. */
static bool walk(const uint8_t *bytes, size_t size, ResourceImage *images, size_t *count_out)
{
    size_t cursor = 0;
    size_t count = 0;
    const uint16_t *last_palette = NULL;
    while (cursor < size) {
        uint8_t flag = bytes[cursor++];
        ResourceImage image = {0};
        if (flag != 0) {
            if (cursor + 28 > size) {
                return false;
            }
            image.width = read_i32(bytes + cursor);
            image.height = read_i32(bytes + cursor + 4);
            image.hot_spot_x = read_i32(bytes + cursor + 8);
            image.hot_spot_y = read_i32(bytes + cursor + 12);
            int32_t has_pixels = read_i32(bytes + cursor + 16);
            int32_t has_palette = read_i32(bytes + cursor + 20);
            image.depth = bytes[cursor + 24];
            image.full_height = bytes[cursor + 25];
            image.full_width = bytes[cursor + 26];
            cursor += 28;
            if (has_pixels != 0) {
                size_t pixel_bytes = (size_t)image.width * (size_t)image.height * (image.depth == 16 ? 2 : 1);
                if (cursor + pixel_bytes > size) {
                    return false;
                }
                image.pixels = bytes + cursor;
                cursor += pixel_bytes;
            }
            /* SetTImageToResource 0x449630: only an image whose palette flag is
               set has a palette: flag 1 reads the 8-byte palette record and,
               when its +0x4 is non-zero, 256 colours (0x4496e4..0x4496ff);
               flag 2 takes the last flag-1 palette (0x449786); any other
               flag with a palette is 'Invalid flag' (it ends the program) */
            if (has_palette != 0 && flag == 1) {
                if (cursor + 8 > size) {
                    return false;
                }
                bool has_colours = read_i32(bytes + cursor + 4) != 0;
                if (!has_colours || cursor + 8 + 512 > size) {
                    return false;    /* 'Invalid palette' ends the program */
                }
                last_palette = (const uint16_t *)(const void *)(bytes + cursor + 8);
                cursor += 8 + 512;
            } else if (has_palette != 0 && flag != 2) {
                return false;
            }
            image.palette = has_palette != 0 ? last_palette : NULL;
        }
        if (images != NULL) {
            images[count] = image;
        }
        count++;
    }
    *count_out = count;
    return cursor == size;
}

bool resource_parse(const uint8_t *bytes, size_t size, Resource *out)
{
    memset(out, 0, sizeof *out);
    size_t count = 0;
    if (!walk(bytes, size, NULL, &count)) {
        return false;
    }
    out->bytes = malloc(size);
    if (out->bytes == NULL) {
        return false;
    }
    memcpy(out->bytes, bytes, size);
    out->size = size;
    out->images = calloc(count, sizeof *out->images);
    if (out->images == NULL) {
        free(out->bytes);
        memset(out, 0, sizeof *out);
        return false;
    }
    walk(out->bytes, size, out->images, &out->count);
    return true;
}

bool resource_load_file(const char *path, Resource *out)
{
    FileBytes file;
    if (!file_bytes_read(path, &file)) {
        return false;
    }
    bool ok = resource_parse(file.bytes, file.size, out);
    file_bytes_free(&file);
    return ok;
}

void resource_free(Resource *resource)
{
    free(resource->images);
    free(resource->bytes);
    memset(resource, 0, sizeof *resource);
}
