/* Frame / tick pacing (spec 6.2): a 100-entry schedule decides which
   frames of each second run a model tick. */
#ifndef DUNE2000_CORE_GAME_CLOCK_H
#define DUNE2000_CORE_GAME_CLOCK_H

#include <stdbool.h>
#include <stdint.h>

typedef struct GameClock {
    uint32_t game_ticks;        /* gGameTicks */
    int frames_per_second;      /* measured FPS of the last second */
    int ticks_per_second_limit; /* LMPS, 60 in the original */
    int speed_percent;          /* PCT option 0..100 */
    int latency_slowdown;       /* ticks subtracted from the rate by the network code */
    uint8_t schedule[100];      /* 1 = run a tick on this frame of the second */
    int cursor;
    int ticks_this_second;      /* word 0x6b239c: ticks run in the current second */
    int measured_ticks_per_second;  /* MTPS word 0x6b2398: ticks run in the last second */
    int target_ticks_per_second;    /* 0x6b23d0: also the cap on the ticks of one second */
} GameClock;

void game_clock_init(GameClock *clock);

/* Rebuild the schedule from the measured frame rate and the speed option
   (0x443920): cap by PCT, subtract the slowdown, spread the ticks evenly. */
void game_clock_rebuild_schedule(GameClock *clock);

/* Called once per frame; returns true when a model tick must run: the
   frame is marked in the schedule (0x443aa0) and fewer ticks than the
   target ran this second (0x431826). */
bool game_clock_should_tick(GameClock *clock);

/* Called once per second by the platform timer: stores the measured frame
   rate and tick rate (0x49ff81), resets the counters and rebuilds the
   schedule. */
void game_clock_second_elapsed(GameClock *clock, int frames_drawn);

/* Ticks per second allowed by the PCT option (spec 6.2). */
int game_clock_speed_cap(int speed_percent);

#endif
