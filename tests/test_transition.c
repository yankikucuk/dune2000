/* Page transitions (0x45a9e0 and its effects): the blend levels, the
   checkerboard darkening and reveal, and the step counts of each mode. */
#include "interface/menu_transition.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

#define PIXELS (SCREEN_WIDTH * SCREEN_HEIGHT)
#define WHITE 0x7fff
#define GREY 0x3def        /* 31 * 16 / 32 = 15 in every channel */

static uint16_t *frame_of(uint16_t colour)
{
    uint16_t *frame = malloc(sizeof *frame * PIXELS);
    EXPECT(frame != NULL);
    for (int i = 0; i < PIXELS; i++) frame[i] = colour;
    return frame;
}

/* Run steps 12 ms apart until the transition ends; returns the count of steps that kept it running. */
static int run(MenuTransition *transition)
{
    unsigned now = 1000;
    int steps = 0;
    while (transition_step(transition, now, true)) {
        steps++;
        now += TRANSITION_STEP_MS;
        EXPECT(steps < 100);
    }
    return steps;
}

int main(void)
{
    const ClipRect screen = {0, 0, SCREEN_WIDTH, SCREEN_HEIGHT};
    uint16_t *black = frame_of(0), *white = frame_of(WHITE), *out = frame_of(0);

    /* 0x45acc0: level 16 is half way, level 0 the old frame */
    transition_blend(out, black, white, &screen, 16);
    EXPECT(out[0] == GREY && out[PIXELS - 1] == GREY);
    transition_blend(out, black, white, &screen, 0);
    EXPECT(out[0] == 0);

    /* 0x45af20: every other pixel halved, the phase moving with the counter */
    memcpy(out, white, sizeof *out * PIXELS);
    transition_darken(out, &screen, 0);
    EXPECT(out[0] == WHITE && out[1] == 0x3def && out[SCREEN_WIDTH] == 0x3def && out[SCREEN_WIDTH + 1] == WHITE);
    transition_darken(out, &screen, 1);
    EXPECT(out[0] == 0x3def && out[1] == 0x3def);

    /* 0x45b090: shift (10 - counter) / 2 on the other phase */
    memcpy(out, black, sizeof *out * PIXELS);
    transition_reveal(out, white, &screen, 8);    /* shift 1 */
    EXPECT(out[1] == 0x3def && out[0] == 0);
    transition_reveal(out, white, &screen, 9);    /* shift 0 */
    EXPECT(out[0] == WHITE);

    /* the blend: eight steps (levels 0..28), then the new frame */
    MenuTransition transition;
    memset(&transition, 0, sizeof transition);
    transition_arm(&transition, TRANSITION_BLEND, true, &screen);
    EXPECT(transition_capture(&transition, black, white, true));
    EXPECT(run(&transition) == 8 && !transition.active && transition.shown[0] == WHITE);

    /* an entering fade: ten darkening steps, ten reveal steps, then the new frame */
    transition_arm(&transition, TRANSITION_FADE, true, &screen);
    EXPECT(transition_capture(&transition, white, white, true));
    EXPECT(run(&transition) == 19 && transition.shown[0] == WHITE);

    /* steps closer than 12 ms wait */
    transition_arm(&transition, TRANSITION_FADE, true, &screen);
    EXPECT(transition_capture(&transition, white, black, true));
    EXPECT(transition_step(&transition, 1000, true) && transition.counter == 1);
    EXPECT(transition_step(&transition, 1005, true) && transition.counter == 1);

    /* SKIP pages and pages over the game have no effect */
    transition_arm(&transition, TRANSITION_NONE, true, &screen);
    EXPECT(!transition_capture(&transition, black, white, true));
    EXPECT(!transition_step(&transition, 2000, true) && !transition.active);
    transition_arm(&transition, TRANSITION_BLEND, true, &screen);
    EXPECT(!transition_capture(&transition, black, white, false) && !transition.active);

    transition_free(&transition);
    free(black);
    free(white);
    free(out);
    printf("transition ok\n");
    return 0;
}
