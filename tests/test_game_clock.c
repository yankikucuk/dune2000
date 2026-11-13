/* Tick pacing of 0x443920 / 0x443aa0 / GameLoop 0x431826: the speed bins,
   the 100-frame pattern and the one-second limit. */
#include "core/game_clock.h"
#include "test_support.h"

static int count_marked(const GameClock *clock)
{
    int marked = 0;
    for (int frame = 0; frame < GAME_CLOCK_CYCLE_FRAMES; frame++) marked += clock->schedule[frame];
    return marked;
}

int main(void)
{
    EXPECT(game_clock_speed_cap(0) == 8);
    EXPECT(game_clock_speed_cap(23) == 10);
    EXPECT(game_clock_speed_cap(40) == 15);
    EXPECT(game_clock_speed_cap(78) == 20);
    EXPECT(game_clock_speed_cap(94) == 25);
    EXPECT(game_clock_speed_cap(100) == 0);

    GameClock clock;
    game_clock_init(&clock);
    clock.speed_percent = 50;          /* bin 15 ticks */
    game_clock_rebuild_schedule(&clock);
    EXPECT(clock.target_ticks_per_second == 15);
    /* step 100 / 15 frames, summed in double: frames 0, 6, 13, 20, 26, 33, 40, 46, 53, 59, 66, 73, 80, 86, 93 */
    EXPECT(count_marked(&clock) == 15);
    EXPECT(clock.schedule[0] && clock.schedule[6] && clock.schedule[13] && clock.schedule[59] && !clock.schedule[60]);
    /* the pattern counts frames, not time: 60 frames run 10 ticks */
    int ticks = 0;
    for (int frame = 0; frame < 60; frame++) {
        if (game_clock_should_tick(&clock)) ticks++;
    }
    EXPECT(ticks == 10 && clock.ticks_this_second == 10);
    /* the second ends: MTPS keeps the count (0x49ff81); the pattern goes on
       where it was */
    game_clock_second_elapsed(&clock);
    EXPECT(clock.measured_ticks_per_second == 10 && clock.ticks_this_second == 0);
    EXPECT(clock.cursor == 60 && !game_clock_should_tick(&clock));

    /* above the last bin: the limit 60, step 100 / 60, 60 frames of 100,
       and no more than 60 ticks in one second (0x431826) */
    clock.speed_percent = 100;
    game_clock_rebuild_schedule(&clock);
    EXPECT(clock.target_ticks_per_second == 60 && count_marked(&clock) == 60 && clock.cursor == 0);
    clock.ticks_this_second = 59;
    EXPECT(game_clock_should_tick(&clock));
    EXPECT(!game_clock_should_tick(&clock));
    EXPECT(clock.cursor == 2);

    /* a network slowdown of the whole rate leaves no tick at all */
    clock.speed_percent = 75;
    clock.latency_slowdown = 20;
    game_clock_rebuild_schedule(&clock);
    EXPECT(clock.target_ticks_per_second == 0 && count_marked(&clock) == 0);

    /* the measured frame rate (word 0x4ddccc via 0x443880): after a second
       of 60 drawn frames the default speed 75 (bin 20) marks every third
       frame, so 60 frames run the full 20 ticks */
    game_clock_init(&clock);
    EXPECT(clock.frame_rate == GAME_CLOCK_INITIAL_FRAME_RATE);
    for (int frame = 0; frame < 60; frame++) game_clock_frame_drawn(&clock);
    game_clock_second_elapsed(&clock);
    EXPECT(clock.frame_rate == 60 && clock.frames_this_second == 0 && clock.cursor == 0);
    EXPECT(clock.target_ticks_per_second == 20 && count_marked(&clock) == 34);
    ticks = 0;
    for (int frame = 0; frame < 60; frame++) {
        if (game_clock_should_tick(&clock)) ticks++;
    }
    EXPECT(ticks == 20);
    /* a second with no counted frame, or the same count, keeps the pattern */
    clock.cursor = 7;
    game_clock_second_elapsed(&clock);
    EXPECT(clock.frame_rate == 60 && clock.cursor == 7);
    for (int frame = 0; frame < 60; frame++) game_clock_frame_drawn(&clock);
    game_clock_second_elapsed(&clock);
    EXPECT(clock.cursor == 7);
    return 0;
}
