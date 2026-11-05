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
   system). Writes the full path into out; false when nothing matches. */
bool file_find_nocase(const char *directory, const char *name, char *out, size_t out_size);

#endif
