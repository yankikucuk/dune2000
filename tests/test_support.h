/* Minimal assertion helper shared by the tests. */
#ifndef DUNE2000_TEST_SUPPORT_H
#define DUNE2000_TEST_SUPPORT_H

#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <unistd.h>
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

/* Directory the tests write their fixtures into. tests/CMakeLists.txt sets
   it to a folder in the build tree, so running a test binary from any
   working directory (the repository root included) never leaves files in
   the source tree. */
#ifndef DUNE2000_TEST_OUTPUT_DIR
#define DUNE2000_TEST_OUTPUT_DIR "test-output"
#endif

/* Creates the fixture directory and makes it the working directory, so the
   relative fixture paths of a test resolve inside it. Called first in the
   main function of every test that writes files. */
static inline void test_enter_output_directory(void)
{
    test_make_directory(DUNE2000_TEST_OUTPUT_DIR);
#ifdef _WIN32
    int failed = _chdir(DUNE2000_TEST_OUTPUT_DIR);
#else
    int failed = chdir(DUNE2000_TEST_OUTPUT_DIR);
#endif
    if (failed != 0) {
        fprintf(stderr, "cannot enter the test output directory %s\n", DUNE2000_TEST_OUTPUT_DIR);
        exit(1);
    }
}

#endif
