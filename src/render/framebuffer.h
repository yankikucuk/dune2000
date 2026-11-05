/* The 640 x 400 software frame buffer (spec 4.8). Pixels are 8-bit palette
   indexes like the original 8-bit path; the platform layer converts them
   to RGBA when presenting. */
#ifndef DUNE2000_RENDER_FRAMEBUFFER_H
#define DUNE2000_RENDER_FRAMEBUFFER_H

#include <stdbool.h>
#include <stdint.h>

#define SCREEN_WIDTH 640
#define SCREEN_HEIGHT 400

/* View geometry of the original interface (spec 4.8). */
#define VIEW_TOP 20
#define VIEW_WIDTH 480
#define VIEW_HEIGHT (SCREEN_HEIGHT - VIEW_TOP)
#define TILE_SIZE 32

typedef struct Framebuffer {
    uint8_t pixels[SCREEN_WIDTH * SCREEN_HEIGHT];
} Framebuffer;

typedef struct ClipRect {
    int left, top, right, bottom;   /* right and bottom are exclusive */
} ClipRect;

void framebuffer_clear(Framebuffer *buffer, uint8_t colour);

/* Opaque copy of an 8-bit image (no transparency), clipped to the rectangle
   (BlitTImageCopy 0x41a420). */
void framebuffer_blit_opaque(Framebuffer *buffer, const ClipRect *clip, int x, int y,
                             const uint8_t *pixels, int width, int height);

/* Copy with colour index 0 transparent, clipped (BlitClipTImage 0x4188a0 with
   the transparent flag only). */
void framebuffer_blit_transparent(Framebuffer *buffer, const ClipRect *clip, int x, int y,
                                  const uint8_t *pixels, int width, int height);

/* BlitTImageShade (0x419220, 8-bit path): every source byte is a shade
   level 0..31 and the destination becomes darken[level][destination]. */
void framebuffer_blit_shade(Framebuffer *buffer, const ClipRect *clip, int x, int y,
                            const uint8_t *levels, int width, int height, const uint8_t darken[32][256]);

/* Fill a rectangle with one colour, clipped. */
void framebuffer_fill(Framebuffer *buffer, const ClipRect *clip, int x, int y, int width, int height, uint8_t colour);

/* Horizontal / vertical lines of one colour, clipped (DrawLineClipTImage 0x418a20 subset). */
void framebuffer_hline(Framebuffer *buffer, const ClipRect *clip, int x, int y, int width, uint8_t colour);
void framebuffer_vline(Framebuffer *buffer, const ClipRect *clip, int x, int y, int height, uint8_t colour);

/* Copy a sub-rectangle of a 640 x 400 image (the interface background). */
void framebuffer_copy_rect(Framebuffer *buffer, const uint8_t *source, int x, int y, int width, int height);

/* Draw an 8-bit image with every non-zero source byte replaced by `colour`
   (monochrome glyphs and icons). */
void framebuffer_blit_mono(Framebuffer *buffer, const ClipRect *clip, int x, int y,
                           const uint8_t *pixels, int width, int height, uint8_t colour);

/* Draw an 8-bit image through a 256-entry remap table, index 0 transparent
   (shaded glyphs, greyed icons). */
void framebuffer_blit_remap(Framebuffer *buffer, const ClipRect *clip, int x, int y,
                            const uint8_t *pixels, int width, int height, const uint8_t remap[256]);

#endif
