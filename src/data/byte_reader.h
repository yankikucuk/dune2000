/* Little-endian field readers shared by the binary table loaders. */
#ifndef DUNE2000_DATA_BYTE_READER_H
#define DUNE2000_DATA_BYTE_READER_H

#include <stdint.h>
#include <string.h>

static inline uint16_t read_u16le(const uint8_t *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

static inline uint32_t read_u32le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline int32_t read_i32le(const uint8_t *p)
{
    return (int32_t)read_u32le(p);
}

static inline float read_f32le(const uint8_t *p)
{
    uint32_t bits = read_u32le(p);
    float value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

/* Copy a fixed-size NUL-padded string field into out (always terminated). */
static inline void read_fixed_string(const uint8_t *p, size_t field_size, char *out, size_t out_size)
{
    size_t n = 0;
    while (n < field_size && n + 1 < out_size && p[n] != 0) {
        out[n] = (char)p[n];
        n++;
    }
    out[n] = 0;
}

#endif
