#include "data/palette.h"
#include "data/file_bytes.h"

#include <stdlib.h>

bool palette_parse(const uint8_t *bytes, size_t size, Palette *out)
{
    if (size != 768) {
        return false;
    }
    for (int i = 0; i < 256; i++) {
        /* The game shifts the 6-bit values left by two (spec 4.4). */
        out->red[i] = (uint8_t)(bytes[i * 3] << 2);
        out->green[i] = (uint8_t)(bytes[i * 3 + 1] << 2);
        out->blue[i] = (uint8_t)(bytes[i * 3 + 2] << 2);
    }
    return true;
}

bool palette_load_file(const char *path, Palette *out)
{
    FileBytes file;
    if (!file_bytes_read(path, &file)) {
        return false;
    }
    bool ok = palette_parse(file.bytes, file.size, out);
    file_bytes_free(&file);
    return ok;
}

uint8_t palette_nearest_in_range(const Palette *palette, int red, int green, int blue, int first, int limit)
{
    int best_index = first;     /* the start result is the first candidate (0x419dc6) */
    int best_distance = 0x8000000;
    for (int i = first; i < limit; i++) {
        int dr = red - (palette->red[i] >> 2);
        int dg = green - (palette->green[i] >> 2);
        int db = blue - (palette->blue[i] >> 2);
        int distance = dr * dr + dg * dg + db * db;
        if (distance < best_distance) {
            best_distance = distance;
            best_index = i;
        }
    }
    return (uint8_t)best_index;
}

uint8_t palette_nearest_index(const Palette *palette, int red, int green, int blue)
{
    return palette_nearest_in_range(palette, red, green, blue, 2, 256);
}

void palette_apply_house_colours(Palette *out, const Palette *base, const uint16_t colours[8][16])
{
    *out = *base;
    for (int colour = 0; colour < 8; colour++) {
        for (int i = 0; i < 16; i++) {
            uint16_t value = colours[colour][i];
            int index = 128 + colour * 16 + i;
            /* SetupSideColours 0x44ad60..0x44ad8f, 5-6-5 branch: red and
               blue are the 5-bit channels doubled into 6 bits; green is
               (green6 >> 1) doubled, and green6 came from GetColourTables'
               conversion `((d & 0xffc0) << 1) | (d & 0x1f)` (0x44ae76),
               which dropped the 5-bit green's lowest bit. The port's
               palette holds the 6-bit levels shifted left by two. */
            int green = (value >> 5) & 0x1e;
            out->red[index] = (uint8_t)(((value >> 10) & 31) << 3);
            out->green[index] = (uint8_t)(green << 3);
            out->blue[index] = (uint8_t)((value & 31) << 3);
        }
    }
}
