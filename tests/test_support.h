/* Minimal assertion helper shared by the tests. */
#ifndef DUNE2000_TEST_SUPPORT_H
#define DUNE2000_TEST_SUPPORT_H

#include <stdio.h>
#include <stdlib.h>

#define EXPECT(condition)                                                              \
    do {                                                                               \
        if (!(condition)) {                                                            \
            fprintf(stderr, "%s:%d: expectation failed: %s\n", __FILE__, __LINE__, #condition); \
            exit(1);                                                                   \
        }                                                                              \
    } while (0)

#endif
