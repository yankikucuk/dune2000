#include "platform/sdl_platform.h"

#include <SDL3/SDL.h>
#include <stdlib.h>

struct Platform {
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture *texture;
};

Platform *platform_create(const char *title, int scale)
{
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return NULL;
    }
    Platform *platform = calloc(1, sizeof *platform);
    if (platform == NULL) {
        return NULL;
    }
    if (!SDL_CreateWindowAndRenderer(title, SCREEN_WIDTH * scale, SCREEN_HEIGHT * scale, 0,
                                     &platform->window, &platform->renderer)) {
        SDL_Log("window creation failed: %s", SDL_GetError());
        free(platform);
        return NULL;
    }
    /* The whole game draws at 640 x 400; SDL scales the texture to the window. */
    SDL_SetRenderLogicalPresentation(platform->renderer, SCREEN_WIDTH, SCREEN_HEIGHT,
                                     SDL_LOGICAL_PRESENTATION_INTEGER_SCALE);
    platform->texture = SDL_CreateTexture(platform->renderer, SDL_PIXELFORMAT_RGBA32,
                                          SDL_TEXTUREACCESS_STREAMING, SCREEN_WIDTH, SCREEN_HEIGHT);
    if (platform->texture == NULL) {
        SDL_Log("texture creation failed: %s", SDL_GetError());
        platform_destroy(platform);
        return NULL;
    }
    SDL_SetTextureScaleMode(platform->texture, SDL_SCALEMODE_NEAREST);
    return platform;
}

void platform_destroy(Platform *platform)
{
    if (platform == NULL) {
        return;
    }
    if (platform->texture != NULL) SDL_DestroyTexture(platform->texture);
    if (platform->renderer != NULL) SDL_DestroyRenderer(platform->renderer);
    if (platform->window != NULL) SDL_DestroyWindow(platform->window);
    free(platform);
    SDL_Quit();
}

void platform_poll(Platform *platform, InputState *input)
{
    (void)platform;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT) {
            input->quit = true;
        }
    }
    const bool *keys = SDL_GetKeyboardState(NULL);
    input->key_left = keys[SDL_SCANCODE_LEFT];
    input->key_right = keys[SDL_SCANCODE_RIGHT];
    input->key_up = keys[SDL_SCANCODE_UP];
    input->key_down = keys[SDL_SCANCODE_DOWN];
    input->key_escape = keys[SDL_SCANCODE_ESCAPE];
}

void platform_present(Platform *platform, const Framebuffer *buffer, const Palette *palette)
{
    void *pixels;
    int pitch;
    if (!SDL_LockTexture(platform->texture, NULL, &pixels, &pitch)) {
        return;
    }
    for (int y = 0; y < SCREEN_HEIGHT; y++) {
        uint8_t *row = (uint8_t *)pixels + y * pitch;
        const uint8_t *source = &buffer->pixels[y * SCREEN_WIDTH];
        for (int x = 0; x < SCREEN_WIDTH; x++) {
            uint8_t index = source[x];
            row[x * 4] = palette->red[index];
            row[x * 4 + 1] = palette->green[index];
            row[x * 4 + 2] = palette->blue[index];
            row[x * 4 + 3] = 255;
        }
    }
    SDL_UnlockTexture(platform->texture);
    SDL_RenderClear(platform->renderer);
    SDL_RenderTexture(platform->renderer, platform->texture, NULL, NULL);
    SDL_RenderPresent(platform->renderer);
}

unsigned platform_ticks_ms(void)
{
    return (unsigned)SDL_GetTicks();
}
