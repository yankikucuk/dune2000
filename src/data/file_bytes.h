/* Whole-file reader shared by every data loader. */
#ifndef DUNE2000_DATA_FILE_BYTES_H
#define DUNE2000_DATA_FILE_BYTES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct FileBytes {
    uint8_t *bytes;
    size_t size;
} FileBytes;

/* Read a whole file into memory. Returns false and leaves *out zeroed on failure. */
bool file_bytes_read(const char *path, FileBytes *out);

/* Release the buffer of a FileBytes. Safe on a zeroed struct. */
void file_bytes_free(FileBytes *file);

/* Join a directory and a file name with the platform separator into out (NUL terminated). */
void file_path_join(char *out, size_t out_size, const char *directory, const char *name);

/* Find a file in a directory ignoring the case of its name (the shipped
   Data tree mixes cases and the original ran on a case-insensitive file
   system). The name may be a file or a folder. Writes the full path
   into out; false when nothing matches. */
bool file_find_nocase(const char *directory, const char *name, char *out, size_t out_size);

/* Called once per listed file with its bare name; return false to stop. */
typedef bool (*FileListVisitor)(const char *name, void *context);

/* Calls `visit` for every file of `directory` whose name ends with
   `suffix` (ASCII case ignored, e.g. ".map"), in the order the file system
   returns them (FindFirstFile on Windows, readdir elsewhere). Returns
   false when the directory cannot be opened. */
bool file_list_directory(const char *directory, const char *suffix, FileListVisitor visit, void *context);

#endif
