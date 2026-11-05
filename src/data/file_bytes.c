#include "data/file_bytes.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool file_bytes_read(const char *path, FileBytes *out)
{
    out->bytes = NULL;
    out->size = 0;
    FILE *stream = fopen(path, "rb");
    if (stream == NULL) {
        return false;
    }
    if (fseek(stream, 0, SEEK_END) != 0) {
        fclose(stream);
        return false;
    }
    long length = ftell(stream);
    if (length < 0) {
        fclose(stream);
        return false;
    }
    rewind(stream);
    uint8_t *buffer = malloc((size_t)length + 1);
    if (buffer == NULL) {
        fclose(stream);
        return false;
    }
    size_t read = fread(buffer, 1, (size_t)length, stream);
    fclose(stream);
    if (read != (size_t)length) {
        free(buffer);
        return false;
    }
    buffer[length] = 0;
    out->bytes = buffer;
    out->size = (size_t)length;
    return true;
}

void file_bytes_free(FileBytes *file)
{
    free(file->bytes);
    file->bytes = NULL;
    file->size = 0;
}

void file_path_join(char *out, size_t out_size, const char *directory, const char *name)
{
    size_t directory_length = strlen(directory);
    bool needs_separator = directory_length > 0 && directory[directory_length - 1] != '/' &&
                           directory[directory_length - 1] != '\\';
    snprintf(out, out_size, "%s%s%s", directory, needs_separator ? "/" : "", name);
}
