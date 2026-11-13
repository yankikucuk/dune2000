#include "core/game_clock.h"

#include <string.h>

/* The shipped default of the game speed option (word 0x4ddcd0 in .data = 75,
   capped at 20 model ticks per second by 0x443920). */
#define DEFAULT_SPEED_PERCENT 75

/* 0x6b23a4 after the pacing reset 0x442ae0: the rate cap of 0x443920. */
#define DEFAULT_TICK_RATE_LIMIT 60

void game_clock_init(GameClock *clock)
{
    memset(clock, 0, sizeof *clock);
    clock->ticks_per_second_limit = DEFAULT_TICK_RATE_LIMIT;
    clock->speed_percent = DEFAULT_SPEED_PERCENT;
    clock->frame_rate = GAME_CLOCK_INITIAL_FRAME_RATE;
    game_clock_rebuild_schedule(clock);
}

int game_clock_speed_cap(int speed_percent)
{
    /* The bins of 0x443920 on the speed word 0x4ddcd0 (0x443946..0x443990). */
    if (speed_percent <= 7) return 8;
    if (speed_percent <= 23) return 10;
    if (speed_percent <= 39) return 12;
    if (speed_percent <= 59) return 15;
    if (speed_percent <= 78) return 20;
    if (speed_percent <= 94) return 25;
    return 0; /* no bin: the rate cap 0x6b23a4 itself (0x44399e) */
}

/* 0x443920. The arithmetic runs on the x87 stack in double precision (the
   C runtime's 53-bit precision control); the frame index is truncated
   (ftol 0x4acdb0). */
void game_clock_rebuild_schedule(GameClock *clock)
{
    double step = 0.0;
    clock->target_ticks_per_second = 0;
    if ((uint16_t)clock->ticks_per_second_limit != 0) {
        int bin = game_clock_speed_cap(clock->speed_percent);
        double cap = (double)(uint16_t)clock->ticks_per_second_limit;
        double rate = bin != 0 ? (double)bin : cap;
        if (!(rate <= cap)) rate = cap;                                   /* 0x4439ca */
        double ticks = rate - (double)clock->latency_slowdown;            /* fisub 0x6b23c4 */
        clock->target_ticks_per_second = (int)ticks;                      /* 0x4439d8 */
        if (clock->target_ticks_per_second < 0) clock->target_ticks_per_second = 0;
        if (ticks > 0.0) step = (double)(uint16_t)clock->frame_rate / ticks;  /* 0x443a07: frames per tick */
    }
    memset(clock->schedule, 0, sizeof clock->schedule);                   /* 0x443a2f */
    if (step <= 0.0) return;    /* 0x443a8f: no tick on any frame; the cycle position stays */
    if (step < 1.0) step = 1.0;                                           /* 0x443a56 */
    /* frame 0, then every frame trunc(k * step) below 100 (0x443a68..0x443a80) */
    double position = 0.0;
    int frame = 0;
    do {
        position += step;
        clock->schedule[frame] = 1;
        frame = (int)position;
    } while (frame < GAME_CLOCK_CYCLE_FRAMES);
    clock->cursor = 0;                                                    /* 0x443a86 */
}

/* 0x443aa0 walks the 100-frame pattern one frame per call and starts it
   again at frame 0 after the last; GameLoop (0x431826) then runs the tick
   only while fewer ticks than the limit ran in the current second. */
bool game_clock_should_tick(GameClock *clock)
{
    if (clock->forced) {
        clock->ticks_this_second++;
        return true;
    }
    bool tick = clock->schedule[clock->cursor] != 0;
    clock->cursor++;
    if (clock->cursor >= GAME_CLOCK_CYCLE_FRAMES) {
        clock->cursor = 0;
    }
    if (!tick || clock->ticks_this_second >= clock->target_ticks_per_second) {
        return false;
    }
    clock->ticks_this_second++;
    return true;
}

void game_clock_frame_drawn(GameClock *clock)
{
    clock->frames_this_second++;
}

/* 0x443880: a non-zero frame count that differs from word 0x4ddccc
   replaces it and rebuilds the pattern (jmp 0x443920). */
static void set_frame_rate(GameClock *clock, int frames)
{
    if ((uint16_t)frames == 0 || (uint16_t)frames == (uint16_t)clock->frame_rate) return;
    clock->frame_rate = (uint16_t)frames;
    game_clock_rebuild_schedule(clock);
}

void game_clock_second_elapsed(GameClock *clock)
{
    clock->measured_ticks_per_second = clock->ticks_this_second;    /* 0x49ff81 */
    clock->ticks_this_second = 0;                                   /* 0x49ff88 */
    set_frame_rate(clock, clock->frames_this_second);               /* 0x49ff8f */
    clock->frames_this_second = 0;                                  /* 0x49ff97 */
}
