#include "platform/sdl_platform.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Platform {
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_AudioStream *audio;
    SDL_Texture *texture;
};

Platform *platform_create(const char *title, int scale)
{
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_AUDIO)) {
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
    /* the game draws its own cursor (MOUSE.R8); the system pointer would show twice */
    SDL_HideCursor();
    /* one presented frame per display refresh: the original flipped with DirectDraw at the
       monitor rate, and interface animations count frames (spec 4.8) */
    SDL_SetRenderVSync(platform->renderer, 1);
    SDL_StartTextInput(platform->window);
    return platform;
}

void platform_destroy(Platform *platform)
{
    if (platform->audio != NULL) SDL_DestroyAudioStream(platform->audio);
    if (platform == NULL) {
        return;
    }
    if (platform->texture != NULL) SDL_DestroyTexture(platform->texture);
    if (platform->renderer != NULL) SDL_DestroyRenderer(platform->renderer);
    if (platform->window != NULL) SDL_DestroyWindow(platform->window);
    free(platform);
    SDL_Quit();
}

/* The physical key of every GameKey (scancodes, so the layout does not
   matter, as with the original's virtual-key codes). */
static const SDL_Scancode KEY_SCANCODES[KEY_COUNT] = {
    [KEY_ESCAPE] = SDL_SCANCODE_ESCAPE, [KEY_HOME] = SDL_SCANCODE_HOME, [KEY_RETURN] = SDL_SCANCODE_RETURN,
    [KEY_SPACE] = SDL_SCANCODE_SPACE, [KEY_S] = SDL_SCANCODE_S, [KEY_A] = SDL_SCANCODE_A, [KEY_X] = SDL_SCANCODE_X,
    [KEY_P] = SDL_SCANCODE_P, [KEY_G] = SDL_SCANCODE_G, [KEY_R] = SDL_SCANCODE_R, [KEY_H] = SDL_SCANCODE_H,
    [KEY_E] = SDL_SCANCODE_E, [KEY_N] = SDL_SCANCODE_N, [KEY_T] = SDL_SCANCODE_T, [KEY_Y] = SDL_SCANCODE_Y,
    [KEY_F1] = SDL_SCANCODE_F1, [KEY_F2] = SDL_SCANCODE_F2, [KEY_F3] = SDL_SCANCODE_F3, [KEY_F4] = SDL_SCANCODE_F4,
    [KEY_F5] = SDL_SCANCODE_F5, [KEY_F6] = SDL_SCANCODE_F6, [KEY_F7] = SDL_SCANCODE_F7, [KEY_F8] = SDL_SCANCODE_F8,
    [KEY_F9] = SDL_SCANCODE_F9, [KEY_F10] = SDL_SCANCODE_F10, [KEY_F11] = SDL_SCANCODE_F11, [KEY_F12] = SDL_SCANCODE_F12,
    [KEY_DIGIT_0] = SDL_SCANCODE_0, [KEY_DIGIT_1] = SDL_SCANCODE_1, [KEY_DIGIT_2] = SDL_SCANCODE_2,
    [KEY_DIGIT_3] = SDL_SCANCODE_3, [KEY_DIGIT_4] = SDL_SCANCODE_4, [KEY_DIGIT_5] = SDL_SCANCODE_5,
    [KEY_DIGIT_6] = SDL_SCANCODE_6, [KEY_DIGIT_7] = SDL_SCANCODE_7, [KEY_DIGIT_8] = SDL_SCANCODE_8,
    [KEY_DIGIT_9] = SDL_SCANCODE_9, [KEY_BACKSPACE] = SDL_SCANCODE_BACKSPACE, [KEY_TAB] = SDL_SCANCODE_TAB,
    [KEY_DELETE] = SDL_SCANCODE_DELETE, [KEY_LEFT] = SDL_SCANCODE_LEFT, [KEY_RIGHT] = SDL_SCANCODE_RIGHT,
    [KEY_UP] = SDL_SCANCODE_UP, [KEY_DOWN] = SDL_SCANCODE_DOWN,
    [KEY_SHIFT] = SDL_SCANCODE_LSHIFT, [KEY_CONTROL] = SDL_SCANCODE_LCTRL, [KEY_ALT] = SDL_SCANCODE_LALT,
    [KEY_COMMAND] = SDL_SCANCODE_LGUI,
};

static GameKey key_of(SDL_Scancode scancode)
{
    if (scancode == SDL_SCANCODE_UNKNOWN) return KEY_NONE;
    /* Windows reports both Enter keys as VK_RETURN and both keys of a
       modifier as one virtual key (VK_SHIFT, VK_CONTROL, VK_MENU) */
    switch (scancode) {
    case SDL_SCANCODE_KP_ENTER: return KEY_RETURN;
    case SDL_SCANCODE_RSHIFT: return KEY_SHIFT;
    case SDL_SCANCODE_RCTRL: return KEY_CONTROL;
    case SDL_SCANCODE_RALT: return KEY_ALT;
    case SDL_SCANCODE_RGUI: return KEY_COMMAND;
    default: break;
    }
    for (int key = 1; key < KEY_COUNT; key++) {
        if (KEY_SCANCODES[key] == scancode) return (GameKey)key;
    }
    return KEY_NONE;
}

/* A window point in the 640 x 400 screen. The pointer itself is clamped
   to the last column and row like WM_MOUSEMOVE (0x49fc56 / 0x49fc6e); the
   button positions are taken as they come (0x49fcf5). */
static void screen_point(Platform *platform, float window_x, float window_y, int *x, int *y)
{
    float logical_x, logical_y;
    SDL_RenderCoordinatesFromWindow(platform->renderer, window_x, window_y, &logical_x, &logical_y);
    *x = (int)logical_x;
    *y = (int)logical_y;
}

static int clamp_to(int value, int last)
{
    if (value < 0) return 0;
    return value > last ? last : value;
}

/* The key-down handler (0x49fa9e): every key-down event, the keyboard's
   repeats included, sets both tables; the key-up handler clears the held one. */
static void take_key(InputState *input, const SDL_KeyboardEvent *key_event, bool down)
{
    GameKey key = key_of(key_event->scancode);
    if (key == KEY_NONE) return;
    input->held[key] = down;
    if (down) input->pressed[key] = true;
    if (down && key_event->repeat) input->repeated[key] = true;    /* a WM_KEYDOWN auto-repeat */
}

static void take_button(Platform *platform, InputState *input, const SDL_MouseButtonEvent *button, bool down)
{
    /* every second click of a run is a double click, as Windows counts them */
    bool second_click = down && button->clicks >= 2 && button->clicks % 2 == 0;
    if (button->button == SDL_BUTTON_LEFT) {
        input->left_held = down;
        if (second_click) input->left_double_clicked = true;
        if (down) {
            input->left_pressed = true;
            screen_point(platform, button->x, button->y, &input->left_press_x, &input->left_press_y);
        } else {
            input->left_released = true;
            screen_point(platform, button->x, button->y, &input->left_release_x, &input->left_release_y);
        }
    } else if (button->button == SDL_BUTTON_RIGHT) {
        input->right_held = down;
        if (second_click) input->right_double_clicked = true;
        if (down) input->right_pressed = true; else input->right_released = true;
    }
}

void platform_poll(Platform *platform, InputState *input)
{
    SDL_Event event;
    /* the game takes every latch it reads in the frame it is set, so the
       latches start each frame empty */
    for (int i = 0; i < KEY_COUNT; i++) input->pressed[i] = input->repeated[i] = false;
    input->left_double_clicked = input->right_double_clicked = false;
    input->left_pressed = input->left_released = false;
    input->right_pressed = input->right_released = false;
    input->left_double_clicked = input->right_double_clicked = false;
    input->text[0] = 0;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT) {
            input->quit = true;
        } else if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) {
            take_key(input, &event.key, event.type == SDL_EVENT_KEY_DOWN);
        } else if (event.type == SDL_EVENT_TEXT_INPUT) {
            size_t length = strlen(input->text);
            snprintf(input->text + length, sizeof input->text - length, "%s", event.text.text);
        } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP) {
            take_button(platform, input, &event.button, event.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
        }
    }
    float mouse_x, mouse_y;
    SDL_GetMouseState(&mouse_x, &mouse_y);
    screen_point(platform, mouse_x, mouse_y, &input->mouse_x, &input->mouse_y);
    input->mouse_x = clamp_to(input->mouse_x, SCREEN_WIDTH - 1);
    input->mouse_y = clamp_to(input->mouse_y, SCREEN_HEIGHT - 1);
    input->key_left = input->held[KEY_LEFT];
    input->key_right = input->held[KEY_RIGHT];
    input->key_up = input->held[KEY_UP];
    input->key_down = input->held[KEY_DOWN];
    input->key_escape = input->held[KEY_ESCAPE];
    input->ctrl = input->held[KEY_CONTROL];
#ifdef __APPLE__
    /* macOS reserves Control + digits and Control + arrows for Mission
       Control, and Control + click is the context click; Command plays the
       part of the original's Ctrl key there (group assignment, forced
       attack, view bookmarks). Control keeps working where macOS lets it. */
    input->ctrl = input->ctrl || input->held[KEY_COMMAND];
#endif
    input->shift = input->held[KEY_SHIFT];
    input->alt = input->held[KEY_ALT];
}

void platform_pump_events(Platform *platform)
{
    (void)platform;
    SDL_PumpEvents();
}

void platform_clear_input(InputState *input)
{
    for (int i = 0; i < KEY_COUNT; i++) {
        input->pressed[i] = false;
        input->repeated[i] = false;
        input->held[i] = false;
    }
    input->left_double_clicked = input->right_double_clicked = false;
    input->right_held = input->right_pressed = input->right_released = false;
    input->left_held = input->left_pressed = input->left_released = false;
    input->key_left = input->key_right = input->key_up = input->key_down = input->key_escape = false;
    input->ctrl = input->shift = input->alt = false;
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

void platform_sleep_ms(unsigned milliseconds)
{
    SDL_Delay(milliseconds);
}

void platform_present_rgb15(Platform *platform, const uint16_t *pixels, int width, int height)
{
    void *target;
    int pitch;
    if (!SDL_LockTexture(platform->texture, NULL, &target, &pitch)) return;
    int left = (SCREEN_WIDTH - width) / 2, top = (SCREEN_HEIGHT - height) / 2;
    for (int y = 0; y < SCREEN_HEIGHT; y++) {
        uint8_t *row = (uint8_t *)target + y * pitch;
        for (int x = 0; x < SCREEN_WIDTH; x++) {
            int sx = x - left, sy = y - top;
            uint16_t value = (sx >= 0 && sy >= 0 && sx < width && sy < height) ? pixels[sy * width + sx] : 0;
            int red = (value >> 10) & 31, green = (value >> 5) & 31, blue = value & 31;
            row[x * 4] = (uint8_t)((red << 3) | (red >> 2));
            row[x * 4 + 1] = (uint8_t)((green << 3) | (green >> 2));
            row[x * 4 + 2] = (uint8_t)((blue << 3) | (blue >> 2));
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

bool platform_audio_open(Platform *platform)
{
    SDL_AudioSpec spec = {SDL_AUDIO_S16, 2, 22050};
    platform->audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
    if (platform->audio == NULL) return false;
    SDL_ResumeAudioStreamDevice(platform->audio);
    return true;
}

int platform_audio_queued_frames(Platform *platform)
{
    if (platform->audio == NULL) return 0;
    return SDL_GetAudioStreamQueued(platform->audio) / 4;
}

void platform_audio_push(Platform *platform, const int16_t *stereo_frames, int frames)
{
    if (platform->audio == NULL) return;
    SDL_PutAudioStreamData(platform->audio, stereo_frames, frames * 4);
}

void platform_base_path(char *out, size_t out_size)
{
    const char *base = SDL_GetBasePath();
    snprintf(out, out_size, "%s", base != NULL ? base : "./");
}

void platform_pref_path(char *out, size_t out_size)
{
    char *pref = SDL_GetPrefPath("", "Dune 2000");
    snprintf(out, out_size, "%s", pref != NULL ? pref : "./");
    SDL_free(pref);
}
