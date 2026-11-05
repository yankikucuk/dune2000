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
