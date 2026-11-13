#include "data/ui_image.h"

#include "data/file_bytes.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- palette matching ---- */

void palette_matcher_init(PaletteMatcher *matcher, const Palette *palette)
{
    matcher->palette = palette;
    matcher->lookup = calloc(32768, 1);
}

void palette_matcher_free(PaletteMatcher *matcher)
{
    free(matcher->lookup);
    matcher->lookup = NULL;
}

uint8_t palette_matcher_index(PaletteMatcher *matcher, int red, int green, int blue)
{
    int key = ((red >> 3) << 10) | ((green >> 3) << 5) | (blue >> 3);
    if (matcher->lookup != NULL && matcher->lookup[key] != 0) return matcher->lookup[key];
    /* the palette holds 8-bit channels (file values << 2); compare on the 5-bit grid */
    int best = 1;
    long best_distance = -1;
    for (int i = 1; i < 256; i++) {
        long dr = (matcher->palette->red[i] >> 3) - (red >> 3);
        long dg = (matcher->palette->green[i] >> 3) - (green >> 3);
        long db = (matcher->palette->blue[i] >> 3) - (blue >> 3);
        long distance = dr * dr + dg * dg + db * db;
        if (best_distance < 0 || distance < best_distance) {
            best_distance = distance;
            best = i;
        }
    }
    if (matcher->lookup != NULL) matcher->lookup[key] = (uint8_t)best;
    return (uint8_t)best;
}

/* ---- decoders ---- */

static uint32_t read_u32(const uint8_t *p) { return p[0] | (p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint16_t read_u16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

static bool is_key_colour(int red, int green, int blue)
{
    return red >= 248 && green < 8 && blue >= 248;
}

/* Store one source pixel; the magenta key (and the TGA key 0x7c1f) is transparent. */
static void put_rgba(uint8_t *rgba, size_t index, int red, int green, int blue, bool transparent)
{
    rgba[index * 4] = (uint8_t)red;
    rgba[index * 4 + 1] = (uint8_t)green;
    rgba[index * 4 + 2] = (uint8_t)blue;
    rgba[index * 4 + 3] = transparent ? 0 : 255;
}

static bool allocate(UiImage *out, int width, int height)
{
    out->width = width;
    out->height = height;
    out->rgba = malloc((size_t)width * (size_t)height * 4);
    out->pixels = malloc((size_t)width * (size_t)height);
    out->rgb15 = malloc((size_t)width * (size_t)height * sizeof *out->rgb15);
    return out->rgba != NULL && out->pixels != NULL && out->rgb15 != NULL;
}

static bool parse_bmp(const uint8_t *bytes, size_t size, UiImage *out)
{
    if (size < 54) return false;
    uint32_t pixel_offset = read_u32(bytes + 10);
    uint32_t header_size = read_u32(bytes + 14);
    int32_t width = (int32_t)read_u32(bytes + 18);
    int32_t height = (int32_t)read_u32(bytes + 22);
    uint16_t bits = read_u16(bytes + 28);
    uint32_t compression = read_u32(bytes + 30);
    uint32_t colours = read_u32(bytes + 46);
    if (bits != 8 || compression != 0 || width <= 0 || height == 0) return false;
    bool bottom_up = height > 0;
    int rows = height > 0 ? height : -height;
    if (colours == 0 || colours > 256) colours = 256;
    const uint8_t *table = bytes + 14 + header_size;
    if ((size_t)(table - bytes) + colours * 4 > size) return false;
    size_t stride = ((size_t)width + 3) & ~(size_t)3;
    if (pixel_offset + stride * (size_t)rows > size) return false;
    if (!allocate(out, width, rows)) return false;
    out->indices = malloc((size_t)width * (size_t)rows);
    if (out->indices == NULL) return false;
    for (int y = 0; y < rows; y++) {
        const uint8_t *row = bytes + pixel_offset + stride * (size_t)(bottom_up ? rows - 1 - y : y);
        for (int x = 0; x < width; x++) {
            out->indices[(size_t)y * (size_t)width + (size_t)x] = row[x];
            const uint8_t *entry = table + (size_t)row[x] * 4;
            int blue = entry[0], green = entry[1], red = entry[2];
            put_rgba(out->rgba, (size_t)y * (size_t)width + (size_t)x, red, green, blue, is_key_colour(red, green, blue));
        }
    }
    return true;
}

static bool parse_tga(const uint8_t *bytes, size_t size, UiImage *out)
{
    if (size < 18) return false;
    int id_length = bytes[0];
    int colour_map_type = bytes[1];
    int image_type = bytes[2];
    int map_first = read_u16(bytes + 3), map_length = read_u16(bytes + 5), map_bits = bytes[7];
    int width = read_u16(bytes + 12), height = read_u16(bytes + 14);
    int bits = bytes[16];
    bool top_down = (bytes[17] & 0x20) != 0;
    if (width <= 0 || height <= 0) return false;
    size_t offset = 18 + (size_t)id_length;
    uint8_t map_rgb[256][3] = {{0}};
    bool map_key[256] = {false};
    if (colour_map_type == 1) {
        int entry_bytes = (map_bits + 7) / 8;
        if (offset + (size_t)map_length * (size_t)entry_bytes > size) return false;
        for (int i = 0; i < map_length && map_first + i < 256; i++) {
            const uint8_t *entry = bytes + offset + (size_t)i * (size_t)entry_bytes;
            int red, green, blue;
            if (entry_bytes == 2) {
                uint16_t v = read_u16(entry);
                red = ((v >> 10) & 31) << 3; green = ((v >> 5) & 31) << 3; blue = (v & 31) << 3;
            } else {
                blue = entry[0]; green = entry[1]; red = entry[2];
            }
            map_rgb[map_first + i][0] = (uint8_t)red;
            map_rgb[map_first + i][1] = (uint8_t)green;
            map_rgb[map_first + i][2] = (uint8_t)blue;
            map_key[map_first + i] = is_key_colour(red, green, blue);
        }
        offset += (size_t)map_length * (size_t)entry_bytes;
    }
    int bytes_per_pixel = (bits + 7) / 8;
    if (image_type != 2 && image_type != 1) return false;
    if (offset + (size_t)width * (size_t)height * (size_t)bytes_per_pixel > size) return false;
    if (!allocate(out, width, height)) return false;
    for (int y = 0; y < height; y++) {
        const uint8_t *row = bytes + offset + (size_t)(top_down ? y : height - 1 - y) * (size_t)width * (size_t)bytes_per_pixel;
        for (int x = 0; x < width; x++) {
            const uint8_t *p = row + (size_t)x * (size_t)bytes_per_pixel;
            size_t index = (size_t)y * (size_t)width + (size_t)x;
            if (image_type == 1) {
                put_rgba(out->rgba, index, map_rgb[p[0]][0], map_rgb[p[0]][1], map_rgb[p[0]][2], map_key[p[0]]);
            } else if (bytes_per_pixel == 2) {
                /* 1-5-5-5 with the magenta key 0x7c1f; channels widened with their top bits */
                uint16_t v = read_u16(p);
                int red = (v >> 10) & 31, green = (v >> 5) & 31, blue = v & 31;
                put_rgba(out->rgba, index, (red << 3) | (red >> 2), (green << 3) | (green >> 2), (blue << 3) | (blue >> 2),
                         (v & 0x7fff) == 0x7c1f);
            } else {
                put_rgba(out->rgba, index, p[2], p[1], p[0], is_key_colour(p[2], p[1], p[0]));
            }
        }
    }
    return true;
}

void ui_image_requantize(UiImage *image, PaletteMatcher *matcher)
{
    if (image->rgba == NULL || image->pixels == NULL) return;
    size_t count = (size_t)image->width * (size_t)image->height;
    for (size_t i = 0; i < count; i++) {
        const uint8_t *p = image->rgba + i * 4;
        image->pixels[i] = p[3] == 0 ? 0 : palette_matcher_index(matcher, p[0], p[1], p[2]);
    }
}

bool ui_image_parse(const uint8_t *bytes, size_t size, PaletteMatcher *matcher, UiImage *out)
{
    memset(out, 0, sizeof *out);
    bool ok = (size >= 2 && bytes[0] == 'B' && bytes[1] == 'M') ? parse_bmp(bytes, size, out) : parse_tga(bytes, size, out);
    if (!ok) {
        ui_image_free(out);
        return false;
    }
    size_t count = (size_t)out->width * (size_t)out->height;
    for (size_t i = 0; i < count; i++) {
        const uint8_t *c = out->rgba + i * 4;
        out->rgb15[i] = c[3] == 0 ? 0x8000 : (uint16_t)(((c[0] >> 3) << 10) | ((c[1] >> 3) << 5) | (c[2] >> 3));
    }
    ui_image_requantize(out, matcher);
    return true;
}

bool ui_image_load_file(const char *data_directory, const char *name, const char *suffix, PaletteMatcher *matcher,
                        UiImage *out)
{
    memset(out, 0, sizeof *out);
    char gfx_directory[1024];
    file_path_join(gfx_directory, sizeof gfx_directory, data_directory, "UI_GFX");
    const char *slash = strrchr(name, '/');
    char directory[1024];
    const char *base = name;
    if (slash != NULL) {
        char sub[256];
        snprintf(sub, sizeof sub, "%.*s", (int)(slash - name), name);
        file_path_join(directory, sizeof directory, gfx_directory, sub);
        base = slash + 1;
    } else {
        snprintf(directory, sizeof directory, "%s", gfx_directory);
    }
    char wanted[256], found[1024];
    snprintf(wanted, sizeof wanted, "%s%s", base, suffix);
    if (!file_find_nocase(directory, wanted, found, sizeof found)) return false;
    FileBytes file;
    if (!file_bytes_read(found, &file)) return false;
    bool ok = ui_image_parse(file.bytes, file.size, matcher, out);
    file_bytes_free(&file);
    return ok;
}

bool ui_image_load(const char *data_directory, const char *name, PaletteMatcher *matcher, UiImage *out)
{
    memset(out, 0, sizeof *out);
    char gfx_directory[1024];
    file_path_join(gfx_directory, sizeof gfx_directory, data_directory, "UI_GFX");
    /* the name may carry a sub-directory ("Regions/A1") */
    const char *slash = strrchr(name, '/');
    char directory[1024];
    const char *base = name;
    if (slash != NULL) {
        char sub[256];
        snprintf(sub, sizeof sub, "%.*s", (int)(slash - name), name);
        file_path_join(directory, sizeof directory, gfx_directory, sub);
        base = slash + 1;
    } else {
        snprintf(directory, sizeof directory, "%s", gfx_directory);
    }
    /* the 16-bit pictures are what the retail build shows (the menus run in 16-bit
       mode); the 8-bit copies and the development title "-8.bmp" are fallbacks */
    static const char *const suffixes[] = {".tga", ".bmp", "-8.bmp"};
    for (size_t i = 0; i < sizeof suffixes / sizeof suffixes[0]; i++) {
        char wanted[256], found[1024];
        snprintf(wanted, sizeof wanted, "%s%s", base, suffixes[i]);
        if (!file_find_nocase(directory, wanted, found, sizeof found)) continue;
        FileBytes file;
        if (!file_bytes_read(found, &file)) continue;
        bool ok = ui_image_parse(file.bytes, file.size, matcher, out);
        file_bytes_free(&file);
        if (ok) return true;
    }
    return false;
}

void ui_image_free(UiImage *image)
{
    free(image->pixels);
    free(image->rgba);
    free(image->rgb15);
    free(image->indices);
    image->indices = NULL;
    image->rgba = NULL;
    image->rgb15 = NULL;
    image->pixels = NULL;
    image->width = image->height = 0;
}
