#include "data/file_bytes.h"
#include "core/text.h"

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
#ifdef _WIN32
    /* Windows file systems are case-insensitive already; the attribute
       query finds folders too, which fopen cannot open */
    return GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES;
#else
    FILE *probe = fopen(out, "rb");
    if (probe != NULL) {
        fclose(probe);
        return true;
    }
    DIR *stream = opendir(directory);
    if (stream == NULL) return false;
    struct dirent *entry;
    bool found = false;
    while ((entry = readdir(stream)) != NULL) {
        if (text_compare_nocase(entry->d_name, name) == 0) {
            file_path_join(out, out_size, directory, entry->d_name);
            found = true;
            break;
        }
    }
    closedir(stream);
    return found;
#endif
}

static bool has_suffix(const char *name, const char *suffix)
{
    size_t length = strlen(name), suffix_length = strlen(suffix);
    return length > suffix_length && text_compare_nocase(name + length - suffix_length, suffix) == 0;
}

bool file_list_directory(const char *directory, const char *suffix, FileListVisitor visit, void *context)
{
#ifdef _WIN32
    char pattern[1100];
    file_path_join(pattern, sizeof pattern, directory, "*");
    WIN32_FIND_DATAA found;
    HANDLE search = FindFirstFileA(pattern, &found);
    if (search == INVALID_HANDLE_VALUE) return false;
    do {
        if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (has_suffix(found.cFileName, suffix) && !visit(found.cFileName, context)) break;
    } while (FindNextFileA(search, &found));
    FindClose(search);
    return true;
#else
    DIR *stream = opendir(directory);
    if (stream == NULL) return false;
    struct dirent *entry;
    while ((entry = readdir(stream)) != NULL) {
        if (has_suffix(entry->d_name, suffix) && !visit(entry->d_name, context)) break;
    }
    closedir(stream);
    return true;
#endif
}
