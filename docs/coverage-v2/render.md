# Area 10, render: port against engine-spec-v2 (2026-11-13)

Every row of `engine-spec-v2/10-render/scope.tsv` (blitters, palettes and
colour tables, the world passes, fonts and text, shapes and lines, the
frame helpers and the particles), compared branch by branch with the
transcription: conditions, constants, call order, integer widths, x87
arithmetic, record fields. The overview files `draw-order.md`,
`blit-variants.md` and `surfaces.md` were read for the order and the
pixel formats.

Status words: **EXACT** (same branches, constants and order), **FIXED**
(differed; changed in this round), **MISSING->ADDED** (no counterpart
before; added), **DIFFERENT-kept** (differs on purpose; reason given and
recorded in `docs/KNOWN-DIFFERENCES.md`), **N/A-in-port** (DirectDraw or
Win32 glue, dead development paths, debug output, or work the loaders do
once at start-up in another form).

Two port-wide choices frame the table:

* **5-5-5 frame.** The port's 16-bit plane is 5-5-5, so every blitter takes
  the original's `gPixelFormat_794014 == 0xcaca` branch. Only
  `BlitTImageTint_41b910` and `BlitTImageLighten_41bdb0` look different on a
  5-6-5 display, and no shipped explosion uses them (KNOWN-DIFFERENCES,
  "awaiting decision — the 16-bit pixel format").
* **Faithful fatal checks are not reproduced.** The 'Invalid blit',
  'Sort list too large', 'Error with vehicle data' and similar checks end
  the original; the port draws nothing or drops the object. Recorded once
  in KNOWN-DIFFERENCES ("fatal checks of the renderer").

Line numbers refer to the state after the last commit of this round.
Port files: `src/render/image_blit.c` (new: the Image.cpp blitters),
`src/render/map_view.c` (world passes), `src/render/shade.c` (palette
block), `src/render/framebuffer.c` (interface primitives and the
present's shift), `src/interface/game_view.c` (hub order, selection marks,
placement, click puffs, banner, drag box), `src/data/palette.c`,
`src/data/font.c`, `src/interface/hud.c` (text, grey remap, credits, radar
fade), `src/core/particles.c`, `src/main.c` (palette set-up, present).

## Counts

| Status | Rows |
|---|---:|
| EXACT | 28 |
| FIXED | 44 |
| MISSING->ADDED | 3 |
| DIFFERENT-kept | 7 |
| N/A-in-port | 21 |
| **total** | **103** |

## The world passes

| Address | Name | Port | Status | Notes |
|---|---|---|---|---|
| 0x40b5b0 | DrawTerrain | src/render/map_view.c:107 | FIXED | Tile through BlitTImageCopy, then the crater through BlitClipTImage with transparent and shadow (was transparent only) and the identity remap the pointer draw left. The cell walk, the signed remainder, the skip of shroud nibble 1, the wear test `> 0x10`, the checkerboard + 16, rock 0x8000 before sand 0x10000 and no crater on a cell with neither (0x40b768 `test eax, 0x10000; je 0x40b7dc`), the jitter by diagonal % 16 were exact. The original walks one column and row past the view without a map test; those cells land outside the clip, so the port's map test changes nothing visible. |
| 0x40b850 | DrawShroud | src/render/map_view.c:123 | FIXED | Shape 1 now clears the area to 0 (ClearBlitArea 0x4196a0; it copied the solid image). Edges through BlitShade with the image of the whole shroud byte; the frame's depth decides the resource. |
| 0x40f540 | BlitBuildingFoundation | src/render/map_view.c:294 | FIXED | Skips flag 0x100000; the damaged flat picture only when the building is not building up or selling; the house ramp is copied before the show test; the flat buildings' active animation is drawn here (0x40f740, divisor of template record `+0x8b`); grey flash with the shadow flag. |
| 0x40f850 | BlitBullets | src/render/map_view.c:765 | FIXED | Positions with the image offsets first; the sonic lens fills the bullet's own frame image (SetLensImage) and the image is then drawn like any bullet (shadow, then BlitTImageAdd or BlitClipTImage); the 8-bit remap is the last side's (BlitBullets sets none); no house ramp copy. |
| 0x40fa00 | DrawClickPuffs | src/interface/game_view.c:301 | FIXED | BlitShade on the EX_PUFF frame of the frame's depth with the new shade blitter (gSatSub reads). The frame step every third draw is `interface_advance_move_markers` (area 9). |
| 0x40fad0 | BlitExplosions | src/render/map_view.c:737 | FIXED | Flag 0x8 copies the house ramp into the image's palette before the 0x820 test; flags 0x40 / 0x80 now take BlitTImageTint / BlitTImageLighten (drawn plain before); flag order 0x2, 0x4, 0x10, 0x40, 0x80, 0x200 exact; the 8-bit remap per side. The off-by-one fatal checks are not reproduced. |
| 0x40fda0 | DrawBuildingPlacement | src/interface/game_view.c:263 | FIXED | Pointer above the view draws nothing; the footprint starts at map row 1 (0x40fe5e); cell pictures at the cell corner without image offset, BlitClipTImage with shadow. The fitness of a cell comes from `interface_placement_cells` (area 9), whose rules match pass 1 / pass 2 (0x13f8, 0x8000, near-base, row 0). |
| 0x4100b0 | DrawConcretePlacement | src/interface/game_view.c:263 | FIXED | As above; a concrete cell off the map is not drawn (0x4103ad). The grey / white choice equals the original's for every reachable cell (a good concrete cell never has concrete). |
| 0x410480 | DrawWorld | src/interface/game_view.c:346 | FIXED | Order: placement, infantry on vehicle cells, foundations, particles, BlitVehicles (crates, list, explosions 0, air 0, explosions 1, air 1), bullets, click puffs, shroud, banner. The air pass is now two passes per layer (below). The banner clip `{0, 0, 480, 380}` and centring were exact. Ending the placement mode on an empty queue is area 9's. |
| 0x410600 | BlitVehicles | src/render/map_view.c:610 (collection :366 / :412, nodes :471 / :523) | FIXED | Body frame 0 except walls and turrets (`+0x20`) and silos (`* 4500 / cap / 1500`, capped by the image count); a building without a body draws neither turret nor overlay; the damaged picture takes column `+0x20` and becomes the body the repair spanner and the box measure; the fading foreign turret shimmers at the body's offsets without recoil, its fade mask at its own offsets; recoil with the sine / cosine tables at radius 64; repair blink `((uint8_t)slot + ticks) & 0x20`; harvester EX_HARV frames go through the same flash / cloak path. The selection marks (0x411418 .. 0x411c56) are `game_view_draw_selection` (game_view.c:187), now with shadow-keyed blits and the patched palette. |
| 0x411da0 | BlitAirUnits | src/render/map_view.c:714 | FIXED | Pass 1 (layer 0 only) draws every side's shadows, carried units and cargo before pass 2 draws any aircraft (the port drew shadow and body unit by unit); carried units and the Death Hand are drawn plainly with no turret, flash or cloak; the cargo of flag 0x20000000 (`UNIT_SINGLE_DELIVERY`) 10 px lower, height `PIX(h) & 0xff`; group digit at the ground position. |
| 0x412260 | AddToDisplayList | src/render/map_view.c:348 | EXACT | Culling by 128 px against the view, insertion before the first key `>=`, skirt key - 32. A full list is fatal in the original and drops the object here. |
| 0x4124b0 | BuildLensTable | src/render/image_blit.c:415 | EXACT | Built for 16 pixels with the double -2/3 and truncation (53-bit precision as the Windows x87 default). |
| 0x412570 | SetLensImage | src/render/image_blit.c:440 | FIXED | Fills the lens image itself (it stays changed; when the square is off the frame the image keeps its last contents and is still drawn); both loops count to the width and walk the 16-wide table in order; same-depth pairs only. The port used to draw a private magnified copy. |
| 0x4126d0 | BlitInfantryOnVehicleCells | src/render/map_view.c:224 | FIXED | Its own pass: infantry template and not 0x200000; grey flash, plain, or own shimmer then the fade mask in the reversed order of this function; no foreign cloak shimmer, no turret; the selected unit's box through the hook with `counts_flash` false, so its flash never counts down (it did through the display-list path before, without a box). |
| 0x4457d0 | DrawParticles | src/render/map_view.c:553 | FIXED | Positions rounded to nearest (fistp; truncated before); `sx > 0`, unsigned `sy > top`; 8-bit tiles' colours through the lut in a 16-bit frame (port only). The colour is read from the tile at draw time: DIFFERENT-kept, see EmitSandDust. |

## Blitters (Image.cpp)

| Address | Name | Port | Status | Notes |
|---|---|---|---|---|
| 0x417920 | BlitToScreen | src/main.c:1486, src/render/framebuffer.c:246 | EXACT | The shake moves the frame by whole rows, positive down with black rows on top, negative up with black rows at the bottom. Locking, pitch padding, the 480-line centring `g_794168` and its doubled-padding quirk are DirectDraw glue. |
| 0x417be0 | BlitTImage | src/render/image_blit.c:97 (world), src/render/framebuffer.c (interface) | FIXED | The world's draws (transparent and shadow) are `image_blit_keyed`: 8 -> 16 index 0 keeps, 1 halves `(d >> 1) & 0x7def`, else the palette word; 16 -> 16 keys 0xf81f and the low-byte shadow of 0x001f; 8 -> 8 HALF and the remap. The scratch writes into palette / remap entries 0 and 1 are not modelled (only transparent-only blits of the sidebar read them; KNOWN-DIFFERENCES). 4-bit images do not occur in the shipped data. |
| 0x417dd3 | (loop head inside BlitTImage) | - | N/A-in-port | Not a function. |
| 0x418241 | (loop head inside BlitTImage) | - | N/A-in-port | Not a function. |
| 0x4182e8 | (loop head inside BlitTImage) | - | N/A-in-port | Not a function. |
| 0x4182ef | (instruction inside BlitTImage) | - | N/A-in-port | Not a function. |
| 0x418720 | BlitClipToImages | src/render/framebuffer.c | DIFFERENT-kept | Used by the pointer and tool tip save / restore and the sidebar icons; the port redraws those areas instead of saving them (area 9). |
| 0x4188a0 | BlitClipTImage | src/render/image_blit.c:16 | FIXED | The clip prologue with its quirk (an image cut on both sides loses the left cut twice) is `image_blit_clip`, used by every clipped blitter. |
| 0x41a420 | BlitTImageCopy | src/render/image_blit.c:127 | FIXED | Through the shared prologue; 8 -> 16 is 'Not implemented' in the original, the port shows an 8-bit tile set through the lut. |
| 0x41a810 | BlitTImageGrey | src/render/image_blit.c:155, src/render/framebuffer.c:206 (sidebar) | FIXED | `(b + g + r) / 6 + 3` (was / 3, clamped); flag 1: index 0 skipped, index 1 the grey of the halved frame; flag 0 writes index 0 too; 8-bit with the flag keeps the frame for index 0 (0x41adea writes the grey map's entry 0). |
| 0x41aee0 | BlitTImageSubtract | src/render/image_blit.c:194 | FIXED | 16-bit subtracts the whole amount byte (masked to 31 before) with no level-1 rule; 8-bit level 1 for mask byte 1, levels above 31 read on into the brighten tables. |
| 0x41b490 | BlitTImageBrighten | src/render/image_blit.c:246 | FIXED | Whole source byte (masked to 31 before); 8-bit BRIGHTEN through the block. |
| 0x41b910 | BlitTImageTint | src/render/image_blit.c:252 | MISSING->ADDED | 5-5-5 branch: all channels up; 8-bit BRIGHTEN. |
| 0x41bdb0 | BlitTImageLighten | src/render/image_blit.c:258 | MISSING->ADDED | 5-5-5 branch: red and blue down, green up; 8-bit BRIGHTEN. |
| 0x41c250 | BlitTImageBlend | src/render/image_blit.c:264 | FIXED | 8-bit draws every pixel, index 0 as BLEND[d][d] (remap[0] = d); 16-bit channel averages where the source is not 0. |
| 0x41c7a0 | BlitTImageShadow | src/render/image_blit.c:287 | FIXED | 8-bit darken row 8 (was HALF). |
| 0x41cae0 | SharePalette | src/data/resource.c | N/A-in-port | Reference counting; the resource walker shares the palette pointer of flag-2 entries. |
| 0x41cb10 | BlitTImageAdd | src/render/image_blit.c:303 | EXACT | Saturating channel sums with palette colour 0 included; 8-bit ADD[s][d]. Now through the shared prologue. |
| 0x41d010 | BlitTImageMasked | src/render/image_blit.c:324 | FIXED | 8-bit draws `remap[s]` (not `s & mask`) where the mask byte is not 0; 16-bit index `mask & s`. |
| 0x41d530 | BlitTImageCloak | src/render/image_blit.c:348 | FIXED | Level `mask > t ? mask - t : 0`; the level-1 rule for source index 1 only in 8-bit. |
| 0x4191f0 | BlitShade | src/render/image_blit.c:373 | EXACT | Pass-through. |
| 0x419220 | BlitTImageShade | src/render/image_blit.c:373 | FIXED | Sign-extended level read from gSatSub by row and column; 8-bit DARKEN through the block (levels above 31 read on); shared prologue. |
| 0x4196a0 | ClearBlitArea | src/render/image_blit.c:397 | MISSING->ADDED | Zeros over the clipped area. |
| 0x418ec0 | CropTImage | - | N/A-in-port | Load-time cropping of BMP sheets in the development path and of the select / stealth pictures (0x44b370 ..); the port reads them from DATA.R8 / R16 already cut (area 12). |
| 0x418990 | ClearTImage | src/render/framebuffer.c (framebuffer_clear) | EXACT | Fill with one colour; the 16-bit low-byte-doubled quirk only applies to colour values the callers never pass (0). |

## Lines and shapes

| Address | Name | Port | Status | Notes |
|---|---|---|---|---|
| 0x418a20 | DrawLineClipTImage | src/interface/game_view.c:75 | EXACT | Horizontal and vertical lines with both ends, clamped to the clip; the port has no slanted callers. |
| 0x418e40 | DrawRectClipTImage | src/interface/game_view.c:333 | EXACT | Top, bottom, left, right. |
| 0x415260 | DrawRectFrame | src/interface/menu.c `menu_rect_frame`, src/interface/hud.c (0x415260 boxes) | FIXED | Left, bottom, right, top in one colour; the colour is `0x00RRGGBB`: the ColourToPixel16 word in 16-bit, the nearest of entries 2..255 of the shown palette in 8-bit (`menu_pen`, `HudPen`); the menus passed palette indexes shown through the palette before. |
| 0x415310 | FillRect | src/interface/menu.c `fill_pen`, src/interface/tooltip.c `fill_pen` | FIXED | As above: exact word / nearest entry 2..255; nothing for a width or height of 0 or less (the 8-bit path's run-away count on a negative width is not reproduced: no caller passes one). |
| 0x415570 | DrawHLine | src/interface/menu.c `menu_hline` | FIXED | As above (text box underline, edit box cursor). |
| 0x415640 | DrawVLine | src/interface/menu.c `menu_bevel_box`, `menu_rect_frame` | FIXED | As above. |
| 0x4156f0 | DrawBevelBoxText | src/interface/menu.c | FIXED | Text centred with the font's first glyph height; box and text in the exact colours (were palette indexes). |
| 0x415780 | DrawBevelBox | src/interface/tooltip.c, src/interface/menu.c | FIXED | Fill, then left light, bottom dark, right dark, top light; every colour drawn, row 0 (Transparent) as black (the menus skipped it before). |
| 0x416290 | CenterRectInImage | src/interface/menu.c | EXACT | Signed centring, area 8. |

## Fonts and text

| Address | Name | Port | Status | Notes |
|---|---|---|---|---|
| 0x4152e0 | ResetFontPalettes | - | N/A-in-port | Handle bookkeeping; the port keeps the one 'FontCol' ramp in `HudAssets`. |
| 0x415810 | LoadFont | src/data/font.c:14 | FIXED | Retail path: the 0x408-byte record and 256 glyph records; the height is byte 4 (read as a dword before; bytes 5..7 are 0 in the shipped files). The .bmp cutting path is dead in retail. |
| 0x415c50 | FreeAllFonts | src/data/font.c:74 | N/A-in-port | Memory release. |
| 0x415c90 | FreeFont | src/data/font.c:74 | N/A-in-port | Memory release. |
| 0x415cf0 | InitFonts | - | N/A-in-port | Memory set-up. |
| 0x415d20 | DrawString | src/interface/hud.c:37 | FIXED | The mapped character decides the space; a glyph ending at or past the right edge or past the bottom is skipped whole. Colours: every caller passes the `0x00RRGGBB` form as a pen (exact word in 16-bit, nearest of entries 2..255 in 8-bit): area 9 through `hud_pen`, area 8 through `menu_pen`. |
| 0x415e70 | DrawStringRight | src/interface/hud.c (score panel) | EXACT | `right - TextWidth`. |
| 0x415eb0 | DrawStringRamp | src/interface/hud.c:57 | FIXED | The 'FontCol' ramp g_50f2dc: entries 0..15 of FONTCOL.FPL (black outline, red ink), 16-bit words exact; the port drew the white row 240..255. |
| 0x415f90 | DrawStringBlend | src/interface/credits_page.c | EXACT | 16-bit `(old * (32 - L) + c * L) / 32` per channel, 8-bit plain index; area 8's credits page. |
| 0x4160d0 | TextWidth | src/data/font.c:99 | FIXED | Mapped space test (the raw byte before). |
| 0x416170 | DrawStringCentered | src/interface/hud.c, src/interface/tooltip.c, src/interface/credits_page.c | DIFFERENT-kept | Callers centre with a signed half; the original's logical shift (`shr`) sends a text wider than its box far right. No shipped text is wider than its box. |
| 0x4161d0 | DrawStringCenteredRamp | src/interface/hud.c (Ready / Hold) | EXACT | Area 9 draws the pulsing ramp g_510134. |
| 0x416230 | DrawStringCenteredBlend | src/interface/credits_page.c | FIXED | Area 8; the blend colour is the exact word of 'White' (was the palette entry's lookup). |
| 0x4162c0 | FontHeight | src/data/font.h (line_height) | EXACT | Byte 4. |
| 0x4162e0 | LoadFontPalette | src/main.c:486 | FIXED | Entries 0..15 of the .fpl, 8-bit nearest of entries 2..255, 16-bit ColourToPixel16. |
| 0x4164d0 | FindFreeFontPalette | - | N/A-in-port | Handle bookkeeping. |
| 0x416500 | FreeFontPalettes | - | N/A-in-port | Memory release. |
| 0x416540 | GetFontPalette | src/interface/hud.h (font_colour_remap / ramp16) | EXACT | |
| 0x416570 | LoadCharMap | src/data/game_data.c (bin/FONT.BIN) | EXACT | 256 bytes as they are. |
| 0x419f90 | BlitFontChar | src/interface/hud.c:28 | FIXED | Whole-glyph skip at the right / bottom edge (`>=` on the right); the port clips left / top per pixel instead of writing outside the frame. |
| 0x41a0a0 | BlitFontCharRamp | src/interface/hud.c:57 | FIXED | `ramp[0] = d` (pixel 0 keeps the frame), `ramp[v]` otherwise; same edge rule. |
| 0x41a1b0 | BlitFontCharBlend | src/interface/credits_page.c | EXACT | No clipping in the original; area 8. |

## Palettes and colour tables

| Address | Name | Port | Status | Notes |
|---|---|---|---|---|
| 0x453920 | DoPaletteStuff | src/main.c:486, src/render/shade.c:108 / :119 | FIXED | PALETTE.RES is loaded as the 0x24100-byte block (the table views are one union); the builders now match the shipped file byte for byte (test `shade_data`). House remap tables `(colour + 8) << 4`. |
| 0x453b00 | LoadGamePalette | src/data/palette.c:20 | EXACT | bin\Palette.bin, 6-bit values (kept shifted left by two). |
| 0x4a06c0 | SetPalette | src/render/shade.c:90, src/interface/hud.c:177 | FIXED | The grey map: `(uint8_t)((R + G + B) / 6) >> 2`, plus 3 (was / 3 in both copies). DirectDraw palette creation is glue. |
| 0x419d90 | NearestColour | src/data/palette.c:31 | FIXED | Start result is the first candidate (was 0); the table builders search 2..255 (was 0..239). |
| 0x4199f0 | MakeHalfTable | src/render/shade.c:21 | FIXED | Candidates 2..255. |
| 0x419a40 | MakeDarkenTables | src/render/shade.c:30 | FIXED | Candidates 2..255; row 0 identity. |
| 0x419b00 | MakeBrightenTables | src/render/shade.c:45 | FIXED | Row 0 identity (was matched); byte additions. |
| 0x419bf0 | MakeBlendTable | src/render/shade.c:60 | FIXED | Candidates 2..255. |
| 0x419ca0 | MakeAddTable | src/render/shade.c:76 | FIXED | Candidates 2..255. |
| 0x419ea0 | RemapBMPToPalette | - | N/A-in-port | Only for BMPs loaded at run time (area 8's backgrounds); not used by the world. |
| 0x4174f0 | ColourToPixel16 | src/render/framebuffer.h (rgb15) | EXACT | 5-5-5 packing of the top five bits. |
| 0x432aa0 | BuildInterfaceColours | src/interface/game_view.c (line_colour), src/interface/hud.c | FIXED | The health-bar and drag-box colours match against the patched game palette (gPalette_794170) as the original does (the unpatched PALETTE.BIN before). The radar's two colours in hud.c still use the unpatched one (KNOWN-DIFFERENCES, open). |

## Image records

| Address | Name | Port | Status | Notes |
|---|---|---|---|---|
| 0x4170b0 | CreateTImage | src/data/resource.c | N/A-in-port | Allocation; images are views of the owned resource file. |
| 0x417240 | CreateTImagePalette | src/data/resource.c | N/A-in-port | As above. |
| 0x417280 | FreeTImage | src/data/resource.c | N/A-in-port | As above. |
| 0x4172f0 | CreateTImageWithTGA | - | N/A-in-port | No .tga in retail. |
| 0x417550 | CreateSurfaceWithBMP | src/data/ui_image.c | N/A-in-port | Area 8 / 12 loader. |

## Frame helpers and particles

| Address | Name | Port | Status | Notes |
|---|---|---|---|---|
| 0x40ccc0 | DrawNumber | src/interface/hud.c:307 | EXACT | Blank leading zeros, last place always a digit, 9 999 999 cap. The original takes the value unsigned; credits are never negative. |
| 0x40d200 | ColourFadeIn | src/interface/hud.c:681 | EXACT | Per-channel `(c * L + d * (64 - L)) / 64`; 8-bit plain blit. |
| 0x42e500 | UpdateScreenShake | src/core/world.c:416 | EXACT | Count down, offset `rand % 5 - 2` while above 0, 0 on the last tick; called at 0x431936. |
| 0x4302e0 | ExpireClickPuffs | src/interface/interface.c (interface_init) | EXACT | Every puff starts expired. |
| 0x430300 | PresentMenuFrame | src/main.c | DIFFERENT-kept | The port shifts only the game frames; the original's menu frame present also passes the shake offset, which is 0 except for a page opened while a building's shake runs (KNOWN-DIFFERENCES). |
| 0x434320 | ClearSurfaces | - | N/A-in-port | DirectDraw surfaces. |
| 0x4456c0 | ResetParticles | src/core/world.c (world_start) | EXACT | The world record starts zeroed. |
| 0x4456e0 | AddParticle | src/core/particles.c:9 | FIXED | Life kept to 16 bits; first free record while fewer than 4 096 live. |
| 0x445750 | FreeParticle | src/core/particles.c:46 | EXACT | |
| 0x445770 | UpdateParticles | src/core/particles.c:46 | EXACT | Release when the life is 0, else move and count down. |
| 0x4458d0 | ScalePixel16 | src/render/map_view.c:553 | FIXED | 5-5-5 channels times the float 0.85 at x87 precision, truncated (float arithmetic before). |
| 0x4459b0 | EmitSandDust | src/core/particles.c:22 | FIXED | The second particle stands still (it had the first one's speed); speeds `(double)(r % 200) * 0.001` stored as floats; draws dx, dy, vx, vy, life, life. The colour is resolved at draw time from the stored tile and pixel: DIFFERENT-kept (core free of display data; equal unless the tile under the worm changes within 80 ticks). |
| 0x40b220 | static initializer | - | N/A-in-port | Area 13 (movies). |
| 0x40b230 | gColourRed16 copy | - | N/A-in-port | Area 13; no effect. |

## Visual check

Frames dumped with the new binary and with a build of the previous
commit (`--dump`, `--dump-ticks`, `--dump-battle`, `--dump-select`, both
depths) of A3, A5, A7, A9, H4, H6, H8, O3, O4, O6, O8 and O9 differ only
where this round changed the rules: the mission clock (A5, O6) is now red
with a black outline, and in 8-bit a few pixels of blend explosions and
bullet shadows (H4, H8, O8). Terrain, shroud, buildings, units, boxes and
the sidebar are pixel-identical in the sampled frames. The original under
Wine was not used in this round: the menus have to be driven by hand to
reach a mission.

## Errata for engine-spec-v2

1. `blit-variants-1.md`, BlitTImageGrey 0x41a810, 8-bit flag loop: the
   instruction at 0x41adec is `mov byte ptr [0x510300], dl`, a write of
   the grey map's **entry 0**, not entry 1. So with the flag, index 0
   keeps the frame pixel and index 1 is drawn as `gGreyMap_510300[1]`. The
   prose ("in the 8-bit path it writes the target byte into
   gGreyMap_510300[1], so index 1 leaves the background unchanged (no
   shadow in 8-bit)"), the code block and the table rows in
   `blit-variants-1.md` and `blit-variants.md` ("flag: entry 1 = d") are
   wrong; `palettes.md` ("stores the destination pixel into
   gGreyMap_510300[0]") is right.

## What remains

Nothing of the scope is left uncompared. Open items for other areas and
the decisions are in `docs/KNOWN-DIFFERENCES.md` (render section).
