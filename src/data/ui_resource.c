#include "data/ui_resource.h"
#include "data/file_bytes.h"

#include <stdlib.h>
#include <string.h>

static int32_t read_i32(const uint8_t *p)
{
    return (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}

/* One TImage entry of the stream (spec 4.2); false when it runs past the end. */
static bool read_entry(const uint8_t *bytes, size_t size, size_t *cursor, ResourceImage *image)
{
    memset(image, 0, sizeof *image);
    if (*cursor >= size) return false;
    uint8_t flag = bytes[(*cursor)++];
    if (flag == 0) return true;
    if (*cursor + 28 > size) return false;
    const uint8_t *header = bytes + *cursor;
    image->width = read_i32(header);
    image->height = read_i32(header + 4);
    image->hot_spot_x = read_i32(header + 8);
    image->hot_spot_y = read_i32(header + 12);
    int32_t has_pixels = read_i32(header + 16);
    int32_t has_palette = read_i32(header + 20);
    image->depth = header[24];
    *cursor += 28;
    if (has_pixels) {
        size_t pixel_bytes = (size_t)image->width * (size_t)image->height * (image->depth == 16 ? 2 : 1);
        if (*cursor + pixel_bytes > size) return false;
        image->pixels = bytes + *cursor;
        *cursor += pixel_bytes;
    }
    if (has_palette && flag == 1) {
        if (*cursor + 8 + 512 > size) return false;
        image->palette = (const uint16_t *)(const void *)(bytes + *cursor + 8);
        *cursor += 8 + 512;
    }
    return true;
}

static bool walk(const uint8_t *bytes, size_t size, UiResource *out)
{
    size_t cursor = 0;
    for (int g = 0; g < UI_BUTTON_COUNT; g++) {
        if (cursor + 8 > size) return false;
        UiButtonImages *button = &out->buttons[g];
        button->x = read_i32(bytes + cursor);
        button->y = read_i32(bytes + cursor + 4);
        cursor += 8;
        if (!read_entry(bytes, size, &cursor, &button->up)) return false;
        if (!read_entry(bytes, size, &cursor, &button->down)) return false;
        if (!read_entry(bytes, size, &cursor, &button->highlight)) return false;
    }
    for (int i = 0; i < UI_SINGLE_COUNT; i++) {
        if (!read_entry(bytes, size, &cursor, &out->singles[i])) return false;
    }
    return cursor == size;
}

bool ui_resource_parse(const uint8_t *bytes, size_t size, UiResource *out)
{
    memset(out, 0, sizeof *out);
    uint8_t *copy = malloc(size);
    if (copy == NULL) return false;
    memcpy(copy, bytes, size);
    if (!walk(copy, size, out)) {
        free(copy);
        memset(out, 0, sizeof *out);
        return false;
    }
    out->bytes = copy;
    return true;
}

bool ui_resource_load(const char *path, UiResource *out)
{
    FileBytes file;
    if (!file_bytes_read(path, &file)) return false;
    bool ok = ui_resource_parse(file.bytes, file.size, out);
    file_bytes_free(&file);
    return ok;
}

void ui_resource_free(UiResource *resource)
{
    free(resource->bytes);
    memset(resource, 0, sizeof *resource);
}
