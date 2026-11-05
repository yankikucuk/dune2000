#include "core/trig.h"

#include <math.h>

void trig_init(TrigTables *tables)
{
    for (int radius = 0; radius < TRIG_RADIUS_COUNT; radius++) {
        double scaled_radius = (double)radius * 2048.0;
        for (int facing = 0; facing < FACING_COUNT; facing++) {
            double angle = (double)facing * 6.283185308 * 0.03125;   /* constants 0x4c6380, 0x4c6388 */
            tables->sine[facing][radius] = (int32_t)(sin(angle) * scaled_radius);
            tables->cosine[facing][radius] = (int32_t)(cos(angle) * scaled_radius);
        }
    }
}

/* Polynomial coefficients of 0x4863e0, 1.15 fixed point. */
static const int32_t ARCTAN_C0 = 10429;
static const int32_t ARCTAN_C1 = 109;
static const int32_t ARCTAN_C2 = 4290;
static const int32_t ARCTAN_C3 = 2246;
static const int32_t ARCTAN_C4 = 300;

static int32_t mul_1_15(int32_t a, int32_t b)
{
    return (int32_t)(((int64_t)a * b) >> 15);
}

int trig_angle(int dx, int dy)
{
    if (dx == 0 && dy == 0) {
        return 0;
    }
    int quadrant = 0;
    if (dx < 0) {
        quadrant |= 1;
        dx = -dx;
    }
    if (dy < 0) {
        quadrant |= 2;
        dy = -dy;
    }
    int32_t t = dx > dy ? (int32_t)(((int64_t)dy << 15) / dx) : (int32_t)(((int64_t)dx << 15) / dy);
    int32_t t2 = mul_1_15(t, t);
    int32_t t3 = mul_1_15(t2, t);
    int32_t t4 = mul_1_15(t3, t);
    int32_t t5 = mul_1_15(t4, t);
    int32_t value = mul_1_15(ARCTAN_C0, t) + mul_1_15(ARCTAN_C1, t2) - mul_1_15(ARCTAN_C2, t3)
                  + mul_1_15(ARCTAN_C3, t4) - mul_1_15(ARCTAN_C4, t5);
    if (dx > dy) {
        value = 0x4000 - value;
    }
    int angle = ((value >> 4) - 0x800) & 0xfff;
    switch (quadrant) {
    case 1: return 0xfff - angle;
    case 2: return (0x7ff - angle) & 0xfff;
    case 3: return (angle - 0x800) & 0xfff;
    default: return angle;
    }
}

int facing_towards(int x, int y, int tx, int ty)
{
    int angle = trig_angle(x - tx, ty - y) + 64;
    /* signed modulo 0x1000 then signed division by 128 (0x44653b..0x446555) */
    int wrapped = angle % 0x1000;
    if (wrapped < 0) {
        wrapped += 0x1000;
    }
    return wrapped >> 7;
}
