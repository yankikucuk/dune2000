/* Frame / tick pacing (engine-spec-v2 01-foundations/entry-and-tick.md,
   "Tick pacing"): a 100-frame pattern decides on which frames a model
   tick may run, and a one-second counter limits the ticks per second. The
   pattern counts frames, not time, so the tick rate follows the frame
   rate below the limit, as in the original. */
#ifndef DUNE2000_CORE_GAME_CLOCK_H
#define DUNE2000_CORE_GAME_CLOCK_H

#include <stdbool.h>
#include <stdint.h>

/* Word 0x4ddccc, set to 100 by the pacing reset 0x442ae0. */
#define GAME_CLOCK_CYCLE_FRAMES 100

typedef struct GameClock {
    uint32_t game_ticks;        /* gGameTicks */
    int ticks_per_second_limit; /* word 0x6b23a4, 60 after 0x442ae0 */
    int speed_percent;          /* the speed option, word 0x4ddcd0 */
    int latency_slowdown;       /* 0x6b23c4: ticks subtracted from the rate by the network code */
    uint8_t schedule[GAME_CLOCK_CYCLE_FRAMES];  /* 0x6b2130: 1 = a tick may run on this frame */
    int cursor;                 /* word 0x6b23a8: the frame of the pattern */
    int ticks_this_second;      /* word 0x6b239c: ticks run in the current second */
    int measured_ticks_per_second;  /* MTPS word 0x6b2398: ticks run in the last second */
    int target_ticks_per_second;    /* 0x6b23d0: the cap on the ticks of one second */
} GameClock;

void game_clock_init(GameClock *clock);

/* 0x443920: the tick limit from the speed option (capped by
   ticks_per_second_limit, less the network slowdown) and the pattern
   marking frame 0 and every frame trunc(k * 100 / limit) below 100. Runs
   at the mission start (SetModelLatency 0x42ef6d) and on a speed change. */
void game_clock_rebuild_schedule(GameClock *clock);

/* Called once per frame; returns true when a model tick must run: the
   frame is marked in the pattern (0x443aa0) and fewer ticks than the
   limit ran this second (0x431826). */
bool game_clock_should_tick(GameClock *clock);

/* Called once per second by the platform timer (the WM_TIMER case of the
   window procedure, 0x49ff81): stores the ticks of the second as MTPS and
   restarts the count. The pattern is left as it is. */
void game_clock_second_elapsed(GameClock *clock);

/* The rate bin of the speed option in 0x443920, 0 when the option is above
   the last bin (the limit applies). */
int game_clock_speed_cap(int speed_percent);

#endif
