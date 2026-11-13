#include "data/font.h"
#include "data/file_bytes.h"

#include <stdlib.h>
#include <string.h>

#define FONT_RECORD_SIZE 0x408

static int32_t read_i32(const uint8_t *p)
{
    return (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}

bool font_parse(const uint8_t *bytes, size_t size, Font *out)
{
    memset(out, 0, sizeof *out);
    if (size < FONT_RECORD_SIZE) return false;
    uint8_t *copy = malloc(size);
    if (copy == NULL) return false;
    memcpy(copy, bytes, size);
    out->bytes = copy;
    out->space_advance = copy[1];
    out->first_character = copy[2];
    out->spacing = copy[3];
    out->line_height = copy[4];      /* the height byte; bytes 5..7 are padding (FontHeight 0x4162c0) */
    size_t cursor = FONT_RECORD_SIZE;
    for (int g = 0; g < FONT_GLYPH_COUNT; g++) {
        if (cursor + 8 > size) {
            font_free(out);
            return false;
        }
        Glyph *glyph = &out->glyphs[g];
        glyph->width = read_i32(copy + cursor);
        glyph->height = read_i32(copy + cursor + 4);
        cursor += 8;
        if (glyph->width > 0 && glyph->height > 0) {
            size_t pixel_bytes = (size_t)glyph->width * (size_t)glyph->height;
            if (cursor + pixel_bytes > size) {
                font_free(out);
                return false;
            }
            glyph->pixels = copy + cursor;
            cursor += pixel_bytes;
        }
    }
    if (cursor != size) {
        font_free(out);
        return false;
    }
    return true;
}

bool font_load(const char *fnt_path, const char *fpl_path, Font *out)
{
    FileBytes file;
    if (!file_bytes_read(fnt_path, &file)) return false;
    bool ok = font_parse(file.bytes, file.size, out);
    file_bytes_free(&file);
    if (!ok) return false;
    if (fpl_path != NULL && file_bytes_read(fpl_path, &file)) {
        if (file.size == 1024) {
            for (int i = 0; i < 256; i++) {
                out->palette_blue[i] = file.bytes[i * 4];
                out->palette_green[i] = file.bytes[i * 4 + 1];
                out->palette_red[i] = file.bytes[i * 4 + 2];
            }
            out->has_palette = true;
        }
        file_bytes_free(&file);
    }
    return true;
}

void font_free(Font *font)
{
    free(font->bytes);
    memset(font, 0, sizeof *font);
}

bool font_map_parse_file(const char *path, uint8_t out[256])
{
    FileBytes file;
    if (!file_bytes_read(path, &file)) return false;
    bool ok = file.size == 256;
    if (ok) memcpy(out, file.bytes, 256);
    file_bytes_free(&file);
    return ok;
}

const Glyph *font_glyph(const Font *font, const uint8_t map[256], unsigned char character)
{
    /* the glyph table is compacted: glyph n is the character first_character + n */
    int index = (int)map[character] - (int)font->first_character;
    if (index < 0 || index >= FONT_GLYPH_COUNT) return NULL;
    const Glyph *glyph = &font->glyphs[index];
    return glyph->pixels != NULL ? glyph : NULL;
}

int font_string_width(const Font *font, const uint8_t map[256], const char *text)
{
    int width = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        if (map[*p] == ' ') {    /* the mapped character decides (0x416102): many codes map to the space */
            width += font->space_advance;
            continue;
        }
        const Glyph *glyph = font_glyph(font, map, *p);
        width += (glyph != NULL ? glyph->width : 0) + font->spacing;
    }
    return width;
}
