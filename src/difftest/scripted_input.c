/* Scenario input events as the platform layer's InputState (see
   scripted_input.h). */
#include "difftest/scripted_input.h"

#include "render/framebuffer.h"

#include <string.h>

/* Windows virtual-key codes of the keys the game reads. */
enum {
    VK_BACK = 0x08, VK_TAB = 0x09, VK_RETURN = 0x0d, VK_SHIFT = 0x10, VK_CONTROL = 0x11, VK_MENU = 0x12,
    VK_ESCAPE = 0x1b, VK_SPACE = 0x20, VK_HOME = 0x24, VK_LEFT = 0x25, VK_UP = 0x26, VK_RIGHT = 0x27,
    VK_DOWN = 0x28, VK_DELETE = 0x2e, VK_F1 = 0x70
};

GameKey scripted_input_key_of(uint8_t virtual_key)
{
    if (virtual_key >= '0' && virtual_key <= '9') return (GameKey)(KEY_DIGIT_0 + (virtual_key - '0'));
    if (virtual_key >= VK_F1 && virtual_key < VK_F1 + 12) return (GameKey)(KEY_F1 + (virtual_key - VK_F1));
    switch (virtual_key) {
    case VK_BACK: return KEY_BACKSPACE;
    case VK_TAB: return KEY_TAB;
    case VK_RETURN: return KEY_RETURN;
    case VK_SHIFT: return KEY_SHIFT;
    case VK_CONTROL: return KEY_CONTROL;
    case VK_MENU: return KEY_ALT;
    case VK_ESCAPE: return KEY_ESCAPE;
    case VK_SPACE: return KEY_SPACE;
    case VK_HOME: return KEY_HOME;
    case VK_LEFT: return KEY_LEFT;
    case VK_UP: return KEY_UP;
    case VK_RIGHT: return KEY_RIGHT;
    case VK_DOWN: return KEY_DOWN;
    case VK_DELETE: return KEY_DELETE;
    case 'S': return KEY_S;
    case 'A': return KEY_A;
    case 'X': return KEY_X;
    case 'P': return KEY_P;
    case 'G': return KEY_G;
    case 'R': return KEY_R;
    case 'H': return KEY_H;
    case 'E': return KEY_E;
    case 'N': return KEY_N;
    case 'T': return KEY_T;
    case 'Y': return KEY_Y;
    default: return KEY_NONE;
    }
}

void scripted_input_begin_frame(InputState *input)
{
    for (int i = 0; i < KEY_COUNT; i++) input->pressed[i] = input->repeated[i] = false;
    input->left_pressed = input->left_released = false;
    input->right_pressed = input->right_released = false;
    input->left_double_clicked = input->right_double_clicked = false;
    input->text[0] = 0;
}

static int clamp_to(int value, int last)
{
    if (value < 0) return 0;
    return value > last ? last : value;
}

void scripted_input_apply(InputState *input, const ScenarioInput *event)
{
    int x = event->x, y = event->y;
    if (event->kind != INPUT_KEY_DOWN && event->kind != INPUT_KEY_UP) {
        /* the WM_MOUSEMOVE before every button message (0x49fc56, 0x49fc6e) */
        input->mouse_x = clamp_to(x, SCREEN_WIDTH - 1);
        input->mouse_y = clamp_to(y, SCREEN_HEIGHT - 1);
    }
    switch (event->kind) {
    case INPUT_LEFT_DOUBLE:
        input->left_double_clicked = true;
        /* fall through: the button-down code runs as well (0x49fcaf) */
    case INPUT_LEFT_DOWN:
        input->left_held = true;
        input->left_pressed = true;
        input->left_press_x = x;    /* from lParam, not clamped (0x49fcf5) */
        input->left_press_y = y;
        break;
    case INPUT_LEFT_UP:
        input->left_held = false;
        input->left_released = true;
        input->left_release_x = x;
        input->left_release_y = y;
        break;
    case INPUT_RIGHT_DOWN:
        input->right_held = true;
        input->right_pressed = true;
        break;
    case INPUT_RIGHT_UP:
        input->right_held = false;
        input->right_released = true;
        break;
    case INPUT_KEY_DOWN:
    case INPUT_KEY_UP: {
        GameKey key = scripted_input_key_of(event->key);
        if (key == KEY_NONE) break;
        bool down = event->kind == INPUT_KEY_DOWN;
        input->held[key] = down;
        if (down) input->pressed[key] = true;
        break;
    }
    default:
        break;
    }
}

void scripted_input_end_frame(InputState *input)
{
    input->key_left = input->held[KEY_LEFT];
    input->key_right = input->held[KEY_RIGHT];
    input->key_up = input->held[KEY_UP];
    input->key_down = input->held[KEY_DOWN];
    input->key_escape = input->held[KEY_ESCAPE];
    input->ctrl = input->held[KEY_CONTROL];
    input->shift = input->held[KEY_SHIFT];
    input->alt = input->held[KEY_ALT];
}
