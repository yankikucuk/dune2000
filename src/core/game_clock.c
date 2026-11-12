#include "core/game_clock.h"

#include <string.h>

/* The shipped default of the game speed option (word 0x4ddcd0 in .data = 75,
   capped at 20 model ticks per second by 0x443920). */
#define DEFAULT_SPEED_PERCENT 75

void game_clock_init(GameClock *clock)
{
    memset(clock, 0, sizeof *clock);
    clock->frames_per_second = 60;
    clock->ticks_per_second_limit = 60;
    clock->speed_percent = DEFAULT_SPEED_PERCENT;
    game_clock_rebuild_schedule(clock);
}

int game_clock_speed_cap(int speed_percent)
{
    /* Thresholds of 0x443920 (spec 6.2). */
    if (speed_percent <= 7) return 8;
    if (speed_percent <= 23) return 10;
    if (speed_percent <= 39) return 12;
    if (speed_percent <= 59) return 15;
    if (speed_percent <= 78) return 20;
    if (speed_percent <= 94) return 25;
    return 0; /* no cap */
}

void game_clock_rebuild_schedule(GameClock *clock)
{
    int cap = game_clock_speed_cap(clock->speed_percent);
    int rate = clock->ticks_per_second_limit;
    if (cap != 0 && cap < rate) {
        rate = cap;
    }
    rate -= clock->latency_slowdown;
    if (rate < 0) {
        rate = 0;
    }
    clock->target_ticks_per_second = rate;
    memset(clock->schedule, 0, sizeof clock->schedule);
    clock->cursor = 0;
    if (rate <= 0) {
        return;
    }
    /* step = max(1, FPS / rate) frames per tick; mark every step-th frame. */
    double step = (double)clock->frames_per_second / (double)rate;
    if (step < 1.0) {
        step = 1.0;
    }
    for (double accumulated = 0.0; accumulated < 100.0; accumulated += step) {
        clock->schedule[(int)accumulated] = 1;
    }
}

bool game_clock_should_tick(GameClock *clock)
{
    bool tick = clock->schedule[clock->cursor] != 0;
    clock->cursor++;
    if (clock->cursor >= 100) {
        clock->cursor = 0;
    }
    /* 0x431826: no more ticks this second once the target is reached */
    if (tick && clock->ticks_this_second >= clock->target_ticks_per_second) tick = false;
    if (tick) {
        clock->ticks_this_second++;
    }
    return tick;
}

void game_clock_second_elapsed(GameClock *clock, int frames_drawn)
{
    clock->frames_per_second = frames_drawn > 0 ? frames_drawn : 1;
    clock->ticks_this_second = 0;
    game_clock_rebuild_schedule(clock);
}
