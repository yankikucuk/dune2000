/* Minimal assertion helper shared by the tests. */
#ifndef DUNE2000_TEST_SUPPORT_H
#define DUNE2000_TEST_SUPPORT_H

#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#endif

#define EXPECT(condition)                                                              \
    do {                                                                               \
        if (!(condition)) {                                                            \
            fprintf(stderr, "%s:%d: expectation failed: %s\n", __FILE__, __LINE__, #condition); \
            exit(1);                                                                   \
        }                                                                              \
    } while (0)

/* Creates a directory for a test fixture (POSIX mkdir or the Windows CRT's
   _mkdir); an existing directory is fine. */
static inline void test_make_directory(const char *path)
{
#ifdef _WIN32
    _mkdir(path);
#else
    mkdir(path, 0755);
#endif
}

#endif
