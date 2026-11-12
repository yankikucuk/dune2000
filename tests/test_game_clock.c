/* Tick schedule of spec 6.2: speed caps and tick distribution. */
#include "core/game_clock.h"
#include "test_support.h"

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
    clock.frames_per_second = 60;
    clock.speed_percent = 50;          /* cap 15 ticks per second */
    game_clock_rebuild_schedule(&clock);
    EXPECT(clock.target_ticks_per_second == 15);
    int ticks = 0;
    for (int frame = 0; frame < 60; frame++) {
        if (game_clock_should_tick(&clock)) ticks++;
    }
    /* step = 4 frames per tick: every fourth frame of the second */
    EXPECT(ticks == 15);
    /* 0x431826: no more than the target in one second, even when the
       100-entry schedule marks more frames */
    for (int frame = 60; frame < 100; frame++) EXPECT(!game_clock_should_tick(&clock));
    EXPECT(clock.ticks_this_second == 15);
    /* the second ends: MTPS keeps the count (0x49ff81) and the cap opens again */
    game_clock_second_elapsed(&clock, 60);
    EXPECT(clock.measured_ticks_per_second == 15 && clock.ticks_this_second == 0);
    EXPECT(game_clock_should_tick(&clock));

    clock.speed_percent = 100;
    game_clock_second_elapsed(&clock, 30);
    EXPECT(clock.target_ticks_per_second == 60);
    ticks = 0;
    for (int frame = 0; frame < 100; frame++) {
        if (game_clock_should_tick(&clock)) ticks++;
    }
    EXPECT(ticks == 60);    /* step clamps to one tick per frame, at most 60 a second */
    return 0;
}
