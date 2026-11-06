/* The 640 x 400 software frame buffer (spec 4.7, 4.8). The original runs in
   8-bit (palette indexes) or 16-bit colour (the retail default); the buffer
   holds both planes and `true_colour` selects which one the blits write:
   8-bit sources become `lut[index]` in 16-bit mode, 16-bit sources (tiles,
   interface pictures) and paletted sprites only draw in 16-bit mode. Colours
   of the 16-bit plane are 5:5:5 (0RRRRRGGGGGBBBBB). */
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
    uint8_t pixels[SCREEN_WIDTH * SCREEN_HEIGHT];   /* 8-bit mode */
    uint16_t rgb[SCREEN_WIDTH * SCREEN_HEIGHT];     /* 16-bit mode */
    bool true_colour;
    uint16_t lut[256];                              /* the shown palette in 5:5:5, for 8-bit sources in 16-bit mode */
} Framebuffer;

/* 5:5:5 of 8-bit channels. */
static inline uint16_t rgb15(int red, int green, int blue)
{
    return (uint16_t)(((red >> 3) << 10) | ((green >> 3) << 5) | (blue >> 3));
}

/* Load `lut` from a palette (8-bit channels). */
struct Palette;
void framebuffer_set_palette(Framebuffer *buffer, const struct Palette *palette);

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

/* An 8-bit sprite through a remap (house colours) with the index-1 shadow:
   R[1] = HALF[dest] (BlitTImage 8 -> 8 with `shadow`). */
void framebuffer_blit_remap_shadow(Framebuffer *buffer, const ClipRect *clip, int x, int y,
                                   const uint8_t *pixels, int width, int height, const uint8_t remap[256],
                                   const uint8_t half[256]);

/* 16-bit sources (16-bit mode only): opaque, or skipping the magenta key
   (0x7c1f / 0xf81f) and pixels with bit 15 set (transparent menu pixels). */
void framebuffer_blit_rgb15(Framebuffer *buffer, const ClipRect *clip, int x, int y,
                            const uint16_t *pixels, int width, int height, bool transparent);

/* An 8-bit sprite with its own 5:5:5 palette (16-bit mode, BlitTImage 8 -> 16):
   index 0 transparent, index 1 halves the destination when `shadow`. */
void framebuffer_blit_paletted(Framebuffer *buffer, const ClipRect *clip, int x, int y,
                               const uint8_t *pixels, int width, int height, const uint16_t palette[256], bool shadow);

/* The same picture in grey: g = (R + G + B) / 3 + 3 on every channel (0x41a810). */
void framebuffer_blit_paletted_grey(Framebuffer *buffer, const ClipRect *clip, int x, int y,
                                    const uint8_t *pixels, int width, int height, const uint16_t palette[256]);

/* Copy a full-screen 16-bit picture's rectangle (the interface background UIBB.R16). */
void framebuffer_copy_rect15(Framebuffer *buffer, const uint16_t *source, int x, int y, int width, int height);

/* A picture from a .R8 / .R16 resource at (x, y) (its hot spot is the caller's
   business), whatever its depth: 16-bit pictures (16-bit mode only) skip the
   magenta key; 8-bit pictures with their own palette (DATA.R16, MOUSE.R16) use
   it in 16-bit mode, with `house` (16 colours, or NULL) in entries 240..255 and
   index 1 as the half-darkening shadow; other 8-bit pictures go through the
   shown palette, index 0 transparent. */
struct ResourceImage;
void framebuffer_blit_image(Framebuffer *buffer, const ClipRect *clip, const struct ResourceImage *image, int x, int y,
                            const uint16_t *house);

/* Write one pixel of the 8-bit palette in the current mode. */
void framebuffer_put(Framebuffer *buffer, int x, int y, uint8_t colour);

/* The sonic wave (bullet flag 0x800): the size x size square at (x, y)
   shows the frame under it magnified 1.5 times inside a circle (the
   offsets of 0x4124b0, the copy of SetLensImage 0x412570), drawn back as
   the bullet sprite would be. */
void framebuffer_blit_lens(Framebuffer *buffer, const ClipRect *clip, int x, int y, int size, const uint8_t half[256]);

/* The final copy's screen shake (0x417920): the whole frame moves by `rows`
   (positive down), the uncovered rows turn black. */
void framebuffer_shift_rows(Framebuffer *buffer, int rows);

/* Effect blits of explosions and bullets (spec 4.7); 8-bit sources only.
   Lighten (0x41b490): each source byte is a level, LIGHTEN[s][d] in 8-bit
   mode, a saturating add of s to every channel in 16-bit mode. */
void framebuffer_blit_lighten(Framebuffer *buffer, const ClipRect *clip, int x, int y,
                              const uint8_t *levels, int width, int height, const uint8_t lighten[32][256]);
/* Additive (0x41cb10): ADDITIVE[s][d], or the saturating channel sum with the source colour. */
void framebuffer_blit_additive(Framebuffer *buffer, const ClipRect *clip, const struct ResourceImage *image, int x, int y,
                               const uint8_t additive[256][256]);
/* 50 % blend (0x41c250) where the source is not 0: BLEND50[remap[s]][d], or the channel average. */
void framebuffer_blit_blend(Framebuffer *buffer, const ClipRect *clip, const struct ResourceImage *image, int x, int y,
                            const uint8_t blend[256][256], const uint8_t remap[256]);
/* Own cloaked units (0x41aee0) and foreign ones fading (0x41d530): where the
   sprite is not 0 the destination is darkened by the shade map's level at
   that sprite pixel minus `threshold` (0 for the own shimmer). */
void framebuffer_blit_stealth(Framebuffer *buffer, const ClipRect *clip, const struct ResourceImage *image, int x, int y,
                              const struct ResourceImage *shade_map, int threshold, const uint8_t darken[32][256]);
/* The sprite through a dissolve mask (0x41d010): pixel `s & mask`, 0 skipped,
   1 the half shadow, otherwise the house-remapped colour. */
void framebuffer_blit_masked(Framebuffer *buffer, const ClipRect *clip, const struct ResourceImage *image, int x, int y,
                             const struct ResourceImage *mask, const uint8_t remap[256], const uint8_t half[256],
                             const uint16_t *house);
/* The greyscale copy of a sprite (0x41a810): the flash of a unit or building just targeted. */
void framebuffer_blit_grey(Framebuffer *buffer, const ClipRect *clip, const struct ResourceImage *image, int x, int y,
                           const uint8_t grey[256]);
/* Ground shadow (0x41c7a0): half brightness wherever the source is not 0. */
void framebuffer_blit_shadow(Framebuffer *buffer, const ClipRect *clip, const struct ResourceImage *image, int x, int y,
                             const uint8_t half[256]);

#endif
