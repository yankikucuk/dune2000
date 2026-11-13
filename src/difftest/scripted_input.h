/* Port side of the differential test rig's player input (round 4): a
   scenario's input events (difftest/scenario.h, ScenarioInput) become the
   InputState the platform layer would have filled from the same window
   messages, with the latch rules of the platform layer (platform_poll and
   its handlers, src/platform/sdl_platform.c), which follow the original's
   window procedure 0x49f930 (09-interface-ingame/input-state.md). */
#ifndef DUNE2000_DIFFTEST_SCRIPTED_INPUT_H
#define DUNE2000_DIFFTEST_SCRIPTED_INPUT_H

#include "difftest/scenario.h"
#include "platform/sdl_platform.h"

#include <stdint.h>

/* The start of a frame's message pump: the one-frame latches (presses,
   releases, double clicks, typed text) start empty, as platform_poll
   clears them. Positions and held state stay. */
void scripted_input_begin_frame(InputState *input);

/* One window message of the scenario into `input` (after
   scripted_input_begin_frame, before scripted_input_end_frame). */
void scripted_input_apply(InputState *input, const ScenarioInput *event);

/* The end of the pump: the pointer clamped to the screen and the held
   modifier and arrow flags derived from the key table, as platform_poll
   does after its events. */
void scripted_input_end_frame(InputState *input);

/* The GameKey of a Windows virtual-key code, KEY_NONE for a key the game
   does not read (key-table.md). */
GameKey scripted_input_key_of(uint8_t virtual_key);

#endif
