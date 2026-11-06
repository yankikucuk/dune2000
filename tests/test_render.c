/* Software renderer pieces that need no game data (spec 4.7). */
#include "render/framebuffer.h"
#include "test_support.h"

#include <stdlib.h>

/* The sonic wave's lens magnifies 1.5 times inside its circle: three pixels
   right of the centre shows what lies two pixels right of it, and a corner
   outside the circle keeps its own pixel. */
static void test_lens(void)
{
    Framebuffer *buffer = calloc(1, sizeof *buffer);
    for (int y = 0; y < SCREEN_HEIGHT; y++) {
        for (int x = 0; x < SCREEN_WIDTH; x++) buffer->pixels[y * SCREEN_WIDTH + x] = (uint8_t)(2 + (x & 0x7f));
    }
    uint8_t half[256];
    for (int i = 0; i < 256; i++) half[i] = (uint8_t)i;
    const ClipRect clip = {0, 0, SCREEN_WIDTH, SCREEN_HEIGHT};
    framebuffer_blit_lens(buffer, &clip, 100, 100, 16, half);
    EXPECT(buffer->pixels[108 * SCREEN_WIDTH + 108] == 2 + 108);              /* the centre */
    EXPECT(buffer->pixels[108 * SCREEN_WIDTH + 111] == 2 + 110);              /* +3 reads +2 */
    EXPECT(buffer->pixels[108 * SCREEN_WIDTH + 105] == 2 + 106);              /* -3 reads -2 */
    EXPECT(buffer->pixels[100 * SCREEN_WIDTH + 100] == 2 + 100);              /* corner: itself */
    free(buffer);
}

int main(void)
{
    test_lens();
    return 0;
}
