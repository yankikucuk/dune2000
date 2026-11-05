/* SDL3 platform layer: window, input, presenting the 8-bit frame buffer. */
#ifndef DUNE2000_PLATFORM_SDL_PLATFORM_H
#define DUNE2000_PLATFORM_SDL_PLATFORM_H

#include "data/palette.h"
#include "render/framebuffer.h"

#include <stdbool.h>

typedef struct Platform Platform;

typedef struct InputState {
    bool quit;
    bool key_left, key_right, key_up, key_down;
    bool key_escape;
} InputState;

/* Create the window and the streaming texture; scale is the integer window scale. */
Platform *platform_create(const char *title, int scale);
void platform_destroy(Platform *platform);

/* Pump events into the input state. */
void platform_poll(Platform *platform, InputState *input);

/* Convert the frame buffer through the palette and present it. */
void platform_present(Platform *platform, const Framebuffer *buffer, const Palette *palette);

/* Milliseconds since start. */
unsigned platform_ticks_ms(void);

#endif
