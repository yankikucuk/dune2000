#include "data/file_bytes.h"

#include <stdio.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <strings.h>
#endif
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

bool file_find_nocase(const char *directory, const char *name, char *out, size_t out_size)
{
    /* the exact name first: cheap and the common case */
    file_path_join(out, out_size, directory, name);
    FILE *probe = fopen(out, "rb");
    if (probe != NULL) {
        fclose(probe);
        return true;
    }
#ifdef _WIN32
    /* Windows file systems are case-insensitive already */
    (void)name;
    return false;
#else
    DIR *stream = opendir(directory);
    if (stream == NULL) return false;
    struct dirent *entry;
    bool found = false;
    while ((entry = readdir(stream)) != NULL) {
        if (strcasecmp(entry->d_name, name) == 0) {
            file_path_join(out, out_size, directory, entry->d_name);
            found = true;
            break;
        }
    }
    closedir(stream);
    return found;
#endif
}
