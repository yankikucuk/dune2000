/* SDL3 platform layer: window, input, presenting the 8-bit frame buffer. */
#ifndef DUNE2000_PLATFORM_SDL_PLATFORM_H
#define DUNE2000_PLATFORM_SDL_PLATFORM_H

#include "data/palette.h"
#include "render/framebuffer.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct Platform Platform;

/* Keys the game reacts to (engine-spec-v2/09-interface-ingame/key-table.md),
   reported both as presses (the original's gKeyPressed_794020, set by every
   WM_KEYDOWN including the keyboard's repeats) and as held state
   (gKeyHeld_793b08, set by WM_KEYDOWN and cleared by WM_KEYUP). The
   modifiers are keys of their own as in the virtual-key tables (VK_SHIFT
   0x10, VK_CONTROL 0x11, VK_MENU 0x12). */
typedef enum GameKey {
    KEY_NONE = 0, KEY_ESCAPE, KEY_HOME, KEY_RETURN, KEY_SPACE, KEY_S, KEY_A, KEY_X, KEY_P, KEY_G, KEY_R, KEY_H, KEY_E, KEY_N, KEY_T, KEY_Y,
    KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6, KEY_F7, KEY_F8, KEY_F9, KEY_F10, KEY_F11, KEY_F12,
    KEY_DIGIT_0, KEY_DIGIT_1, KEY_DIGIT_2, KEY_DIGIT_3, KEY_DIGIT_4, KEY_DIGIT_5, KEY_DIGIT_6, KEY_DIGIT_7,
    KEY_DIGIT_8, KEY_DIGIT_9, KEY_BACKSPACE, KEY_TAB, KEY_DELETE, KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN,
    KEY_SHIFT, KEY_CONTROL, KEY_ALT, KEY_COMMAND, KEY_COUNT
} GameKey;

typedef struct InputState {
    bool quit;
    bool key_left, key_right, key_up, key_down;   /* held */
    bool key_escape;
    bool ctrl, shift, alt;                        /* held; on macOS Command counts as Ctrl */
    bool pressed[KEY_COUNT];                      /* went down (or repeated) this frame */
    bool repeated[KEY_COUNT];                     /* the keyboard's auto-repeat sent it again this frame (WM_KEYDOWN repeats) */
    bool held[KEY_COUNT];                         /* down: set by a key-down event, cleared by its key-up (0x49fa9e, 0x49fb65) */
    int mouse_x, mouse_y;                         /* in 640 x 400 screen pixels, clamped to 639 x 399 (0x49fc56) */
    bool left_held, left_pressed, left_released;
    bool right_held, right_pressed, right_released;
    int left_press_x, left_press_y;               /* where the left button went down (gLeftPressX_794128 / Y) */
    int left_release_x, left_release_y;           /* where it came up (gLeftReleaseX_794018 / Y) */
    /* the press was the second of a double click: the window class has
       CS_DBLCLKS (0x4a0373), so Windows sends WM_LBUTTONDBLCLK /
       WM_RBUTTONDBLCLK for it instead of a button-down message; the
       pressed flags above are set as well */
    bool left_double_clicked, right_double_clicked;
    char text[32];                                /* printable characters typed this frame (menus) */
} InputState;

/* Create the window and the streaming texture; scale is the integer window scale. */
Platform *platform_create(const char *title, int scale);
void platform_destroy(Platform *platform);

/* Pump events into the input state. */
void platform_poll(Platform *platform, InputState *input);

/* Let the system deliver the window's events without reading them: they
   stay queued for the next platform_poll. Used inside the original's
   busy-wait holds, which pump no messages, so the window stays alive
   while its input waits for the hold to end, as Windows queues it. */
void platform_pump_events(Platform *platform);

/* ClearInputState (0x42a420): forgets every key (pressed and held) and
   every mouse-button latch; positions are kept. Events still queued are
   read by the next poll and set their latches again, as the original's
   message drain after the clear does. */
void platform_clear_input(InputState *input);

/* Convert the frame buffer through the palette and present it. */
void platform_present(Platform *platform, const Framebuffer *buffer, const Palette *palette);

/* Present a full-colour picture (a movie frame): 15-bit pixels 0RRRRRGGGGGBBBBB,
   width x height at most the screen size, centred. */
void platform_present_rgb15(Platform *platform, const uint16_t *pixels, int width, int height);

/* Open the 22,050 Hz stereo 16-bit output; false when no device exists (the game stays silent). */
bool platform_audio_open(Platform *platform);

/* Frames of audio still queued; the caller keeps about a tenth of a second buffered. */
int platform_audio_queued_frames(Platform *platform);
void platform_audio_push(Platform *platform, const int16_t *stereo_frames, int frames);

/* The directory of the application's resources (Contents/Resources inside a
   bundle, the executable's directory otherwise) and the per-user writable
   directory for saved games; both end with a separator. */
void platform_base_path(char *out, size_t out_size);
void platform_pref_path(char *out, size_t out_size);

/* Sleep the calling thread (frame pacing). */
void platform_sleep_ms(unsigned milliseconds);

/* Milliseconds since start. */
unsigned platform_ticks_ms(void);

#endif
