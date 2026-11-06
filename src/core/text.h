/* Bounded string copy shared by the core and the interface. */
#ifndef DUNE2000_CORE_TEXT_H
#define DUNE2000_CORE_TEXT_H

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

/** Copies `source` into `destination` of `size` bytes, always terminating
    it; a longer source is cut off. Returns false when it was cut. Used
    instead of snprintf("%s") where cutting is the intended behaviour, so
    compilers that warn about possible truncation stay quiet. */
static inline bool text_copy(char *destination, size_t size, const char *source)
{
    if (size == 0) return false;
    size_t length = strlen(source);
    bool fits = length < size;
    if (!fits) length = size - 1;
    memcpy(destination, source, length);
    destination[length] = '\0';
    return fits;
}

/** Compares two strings ignoring ASCII case, like strcasecmp (which MSVC
    lacks): negative, zero or positive. */
static inline int text_compare_nocase(const char *left, const char *right)
{
    for (;; left++, right++) {
        int a = (unsigned char)*left, b = (unsigned char)*right;
        if (a >= 'A' && a <= 'Z') a += 'a' - 'A';
        if (b >= 'A' && b <= 'Z') b += 'a' - 'A';
        if (a != b || a == 0) return a - b;
    }
}

#endif
