/* The blitters of Image.cpp that the world draws use (engine-spec-v2
   10-render: blit-copy.md, blit-variants-1.md, blit-variants-2.md,
   image-convert.md, world-frame.md). Each takes the frame, a clip rectangle
   in frame pixels (right and bottom exclusive), the frame position of the
   source image's top-left pixel (callers subtract the image offsets) and a
   source image of a .R8 / .R16 resource.

   The 16-bit frame of the port is 5-5-5 (`gPixelFormat_794014 == 0xcaca`):
   every routine takes the original's 5-5-5 branch. The 8-bit frame reads
   the tables of the palette block (`ShadeTables`).

   Shared faithful quirk: all of them clip with the prologue of
   BlitClipTImage (0x4188a0): the right / bottom cut is computed from the
   already clipped left / top position, so an image cut on both sides is
   drawn `clip.left - x` columns (`clip.top - y` rows) short. */
#ifndef DUNE2000_RENDER_IMAGE_BLIT_H
#define DUNE2000_RENDER_IMAGE_BLIT_H

#include "data/resource.h"
#include "render/framebuffer.h"
#include "render/shade.h"

#include <stdbool.h>
#include <stdint.h>

/* The part of a source image a clipped blit copies (the local `rFrom`
   and the moved target position of every clipped blitter). */
typedef struct BlitSpan {
    int to_x, to_y;           /* frame position of the first copied pixel */
    int left, top;            /* source position of that pixel */
    int width, height;        /* copied size, after the quirky right / bottom cut */
} BlitSpan;

/* The clip prologue (0x4188c9 .. 0x41895a, inlined in every effect
   blitter). False when nothing is copied: the image lies outside, or the
   cut leaves no column or row. A negative size (an image wider than the
   clip and cut on both sides by more than the clip width) would be a fatal
   'Invalid blit' or a run-away loop in the original; it draws nothing here. */
bool image_blit_clip(const ClipRect *clip, int x, int y, int width, int height, BlitSpan *span);

/* Copy a side's 16-entry house colour ramp (gHouseColourRamps_77f788 +
   colour * 32) over palette entries 240..255 of an 8-bit image with a
   palette (0x40f65c, 0x40fc46, 0x410cdb, 0x411eb4, 0x412165, 0x41283c).
   Faithful quirk: the palette is the image's shared palette record, so
   the colours stay there for every later draw of an image that shares it
   until the next copy. */
void image_blit_set_house_ramp(const ResourceImage *image, const uint16_t ramp[16]);

/* BlitClipTImage (0x4188a0) with transparent and shadow set, the ordinary
   world draw. 8-bit source on the 16-bit frame: index 0 keeps the frame,
   index 1 halves it ((d >> 1) & 0x7def), any other index is the image's
   palette word. 16-bit source: 0xf81f keeps the frame, 0x001f writes the
   low-byte shadow (faithful quirk: the high byte becomes 0), any other word
   is copied. 8-bit frame: 0 keeps, 1 is HALF[d], any other index goes
   through `remap` (the current gRemap_79416c; NULL is the identity). */
void image_blit_keyed(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *image,
                      const uint8_t *remap, const ShadeTables *shade);

/* What entry 1 of an 8-bit remap table holds now (NULL: the identity
   table 0x6de160): the last shadow pixel an 8 -> 8 keyed or masked blit
   wrote through that table, else the table's own entry. */
uint8_t image_blit_remap_entry1(const uint8_t *remap);

/* BlitClipToImages (0x418720) with transparency and no shadow, 8 -> 8,
   clipped to the screen: index 0 keeps the frame, index 1 draws the
   table's scratch entry 1 (faithful quirk: whatever the last shadow left
   there), any other index goes through `remap` (NULL: the identity). */
void image_blit_transparent_remap(Framebuffer *buffer, int x, int y, const ResourceImage *image, const uint8_t *remap);

/* BlitTImageCopy (0x41a420): opaque rows, 16 -> 16 and 8 -> 8 (the tiles). */
void image_blit_copy(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *image);

/* BlitTImageGrey (0x41a810): the dark greyscale copy of a flashing object.
   16-bit: grey = (b + g + r) / 6 + 3 of the palette colour in all three
   channels; with `shadow_index1` index 0 is skipped and index 1 is the
   grey of the halved frame pixel, without it every pixel is written.
   8-bit: gGreyMap_510300[s]; with `shadow_index1` index 0 keeps the frame
   pixel (the map's entry 0 is set to it first, 0x41adea). */
void image_blit_grey(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *image,
                     bool shadow_index1, const ShadeTables *shade);

/* BlitTImageSubtract (0x41aee0): where `mask` is not 0 the frame is
   darkened by the `amount` image's byte at the same source position (its
   own row stride): 16-bit each channel max(c - a, 0); 8-bit
   DARKEN[a][d], level 1 for mask byte 1. */
void image_blit_subtract(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *mask,
                         const ResourceImage *amount, const ShadeTables *shade);

/* BlitTImageBrighten (0x41b490): every pixel, 16-bit each channel
   min(c + s, 31); 8-bit BRIGHTEN[s][d]. */
void image_blit_brighten(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *image,
                         const ShadeTables *shade);

/* BlitTImageTint (0x41b910): on a 5-5-5 frame all three channels go up as
   in the brighten (faithful quirk; 5-6-5 would give a red glow); 8-bit
   BRIGHTEN[s][d]. */
void image_blit_tint(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *image,
                     const ShadeTables *shade);

/* BlitTImageLighten (0x41bdb0): 5-5-5 red and blue max(c - s, 0), green
   min(g + s, 31); 8-bit BRIGHTEN[s][d]. */
void image_blit_lighten(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *image,
                        const ShadeTables *shade);

/* BlitTImageBlend (0x41c250): 16-bit, where the source is not 0, each
   channel the average of frame and palette colour; 8-bit every pixel
   BLEND[remap[s]][d] with remap[0] = d (index 0 blends the frame pixel
   with itself). */
void image_blit_blend(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *image,
                      const uint8_t *remap, const ShadeTables *shade);

/* BlitTImageShadow (0x41c7a0): where the source is not 0, 16-bit halves
   the frame pixel; 8-bit DARKEN[8][d]. */
void image_blit_shadow(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *image,
                       const ShadeTables *shade);

/* BlitTImageAdd (0x41cb10): every pixel, 16-bit each channel
   min(d + c, 31) with the palette colour (index 0 included); 8-bit
   ADD[s][d]. */
void image_blit_add(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *image,
                    const ShadeTables *shade);

/* BlitTImageMasked (0x41d010), the cloak dissolve. 16-bit: index
   `mask & s`, 0 keeps the frame, 1 halves it, any other the palette word.
   8-bit: where the mask byte is not 0, index `s` (not masked): 0 keeps, 1
   is HALF[d], any other remap[s]. The mask is read at the source position
   with its own row stride. */
void image_blit_masked(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *image,
                       const ResourceImage *mask, const uint8_t *remap, const ShadeTables *shade);

/* BlitTImageCloak (0x41d530), the shimmer of a foreign unit while it
   cloaks: where the source is not 0, level = mask > threshold ? mask -
   threshold : 0; 16-bit each channel max(c - level, 0); 8-bit
   DARKEN[level][d], level 1 for source index 1. */
void image_blit_cloak(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *image,
                      const ResourceImage *mask, uint8_t threshold, const ShadeTables *shade);

/* BlitTImageShade (0x419220, through BlitShade 0x4191f0): each mask byte
   darkens the frame pixel under it, 16-bit each channel
   gSatSub[c][(int8_t)s] = max(c - s, 0), 8-bit DARKEN[s][d]. */
void image_blit_shade(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *mask,
                      const ShadeTables *shade);

/* ClearBlitArea (0x4196a0): writes 0 over the clipped area the image would
   cover (black in 16-bit, palette index 0 in 8-bit); the solid shroud. */
void image_blit_clear_area(Framebuffer *buffer, const ClipRect *clip, int x, int y, const ResourceImage *image);

/* SetLensImage (0x412570) through the table BuildLensTable (0x4124b0)
   builds for 16 pixels: fills the lens image (the sonic bullet's own frame
   image, at most 16 x 16, rewritten in place) with the frame pixels around
   (x, y), 1.5 times magnified inside the circle. It returns without a
   change when the square of the lens width at (x, y) is not wholly on the
   frame, so the image keeps its last contents (faithful). Both loops count
   to the width and read the 16-wide table in order. 16-bit lens on the
   16-bit frame, 8-bit on the 8-bit frame; any other pair is the fatal
   'invalid operation' of the original and does nothing here. */
void image_blit_fill_lens(int x, int y, const ResourceImage *lens, const Framebuffer *buffer);

#endif
