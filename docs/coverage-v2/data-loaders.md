# Coverage v2: data loaders (area 12)

Comparison of the port with `engine-spec-v2/12-data-loaders/`
(`file-helpers.md`, `bmp-tga.md`, `load-graphics.md`, `template-fields.md`,
`rules-and-unit-lists.md`, `map-and-tile-data.md`, `armour-speed-smoke.md`,
`resource-stream.md`, `ui-graphics.md`, `colours.md`, `mouse-and-tiles.md`,
`resource-release.md`, `saved-games.md`), 2026-11-13. One row per function
of the area's `scope.tsv` (47). Status words as in `audio.md`. Fatal
errors of the original (Error_412d70 / FileError_412f10 end the program)
become a refused load in the port (`game_data_load` reports the file and
the program does not start); KNOWN-DIFFERENCES "fatal paths of the data
loaders".

The port reads every retail table once at start-up (`src/data/game_data.c`
`game_data_load`) instead of at program start (vars, Colours, MOUSE) and
at every mission start (Templates.bin, the four bin readers, DATA.R*,
Techpos, UI_ENG). The files do not change and the port never writes the
tables, so the values are the same; the 96 random draws LoadGraphics makes
at every mission start are made by `world_init` (`src/core/world.c:43`) in
the original order (64 spice-pattern bytes `rand & 3`, then 16 pairs of
crater jitter `rand % 12 - 12`, x before y).

## Summary

| Status | Functions |
|--------|----------:|
| EXACT | 16 |
| FIXED | 3 |
| MISSING->ADDED | 0 |
| DIFFERENT-kept | 12 |
| N/A-in-port | 16 |
| **Total** | **47** |

Fixed: the crater images of the DATA walk went to the two crater columns
alternately; the binary fills column 0 with 32 images, then column 1 with
the next 32 (`0x44993b..0x449965`), so every crater the port drew was the
wrong picture. The construction and active-animation rows were walked for
100 templates instead of the template count byte (same images with the
shipped file). SPEED.BIN's class names are eight names of 0x20 bytes (the
port read four of 0x40, so name 1 was "Wheeled"). The image-stream reader
gives a palette only to an image whose palette flag is set and requires
the palette record's `+0x4`.

## File layer

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x413340 | LoadResourcePaths | `src/main.c` (options: `--data`, `--missions`, `--music`, `--movies`, environment, candidate directories) | DIFFERENT-kept | The port has no installer and no `resource.cfg`; it finds the five directories itself (KNOWN-DIFFERENCES "resource.cfg"). The quirks of a short or missing `resource.cfg` do not arise. |
| 0x4134c0 | ResFopen | `src/data/file_bytes.c` `file_find_nocase`, `file_bytes_read` | DIFFERENT-kept | Prefix + name opened ignoring case (the original ran on a case-insensitive file system). The movie directory's CD gate (with its bare-name probe quirk) has no counterpart. |
| 0x4135b0 | ResFclose | - | N/A-in-port | C runtime wrapper; the port reads whole files. |
| 0x4135d0 | ResFread | - | N/A-in-port | Same; the music streamer models its reads (`src/audio/audio.c` `music_read`). |
| 0x4135f0 | ResFwrite | - | N/A-in-port | Only the saved-game writer and the dead "wb" writers. |
| 0x413610 | ResFseek | - | N/A-in-port | |
| 0x413630 | ResFgets | - | N/A-in-port | |
| 0x413650 | GetNextLine | - | N/A-in-port | Used by the text forms only (never run in retail). |
| 0x4136d0 | static initializer | - | N/A-in-port | C runtime start-up. |
| 0x4136e0 | static object construction | - | N/A-in-port | |
| 0x4136f0 | static object constructor | - | N/A-in-port | |

## BMP and TGA

The menu images go through `src/data/ui_image.c` (`ui_image_load`), which
area 8's LoadMenuImage uses; it decodes the pixels itself where the
original's CreateTImageWithTGA / CreateSurfaceWithBMP (area 10) do.

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x416780 | LoadTGA | `src/data/ui_image.c` `parse_tga` | EXACT | 16-bit 5-5-5 pixels right after the 18-byte header, bottom-up; the ID, colour map, image type and descriptor are ignored as in the original. Another depth ends the original ('Pixel Depth %d not supported', only `Regions/O7TEST.TGA`, which no page names); the port refuses the image and goes on (owner decision 21). The port's 24-bit, colour-mapped and top-down decoding was removed on 2026-11-13 (owner decision 24). |
| 0x416930 | GetTGASize | `src/data/ui_image.c` `parse_tga` | EXACT | Width and height words at 0x0c / 0x0e. |
| 0x4169d0 | GetPaletteFromBMP | `src/data/ui_image.c` `parse_bmp` | DIFFERENT-kept | The `count` quads after the 54-byte header. Entries past a short table: the original keeps the caller's stack bytes, the port reads the bytes after the table; none of the 15 shipped files with a short table uses such an index (checked 2026-11-13; KNOWN-DIFFERENCES, awaiting decision). |
| 0x416bc0 | BMPColourCount | `src/data/ui_image.c` `parse_bmp` | EXACT | biClrUsed, else 256 for the 8-bit files (the port accepts only 8-bit files, as every live caller passes depth 8). |
| 0x416c00 | GetBMPData | `src/data/ui_image.c` `parse_bmp` | EXACT | 'BM', width, height, bit count. |
| 0x416d00 | LoadBMP | `src/data/ui_image.c` `parse_bmp` | EXACT | Seek to bfOffBits, rows bottom-up; widths are multiples of 4 in every shipped file, so the original's missing row padding is the same. A negative (top-down) height, which the original does not handle (none ship), is refused (owner decisions 22 and 24, 2026-11-13). |

## Saved games

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x4295e0 | SaveGame | `src/core/save_game.c` | DIFFERENT-kept | The port's own format (ADR 0002, KNOWN-DIFFERENCES). |
| 0x4299c0 | LoadGame | `src/core/save_game.c`, `src/main.c` `load_from_slot` | DIFFERENT-kept | ADR 0002; the music step (`StopMusicIfOn` / PlayMusicFile of the saved track) is `start_mission_music(.., true)` with the current track (audio.md).; from the in-game menu (0x45da51) the radar area, the buttons' drawn states and the clocks carry over, only the page drawn is cleared (0x50efa4) |
| 0x42a040 | RelinkSideLinks | - | DIFFERENT-kept | ADR 0002 (index-linked pool, no pointers to relink). |
| 0x42a280 | PackSideLinks | - | DIFFERENT-kept | ADR 0002. |
| 0x42a3b0 | ObjectToIndex | - | DIFFERENT-kept | ADR 0002. |
| 0x42a3d0 | IndexToObject | - | DIFFERENT-kept | ADR 0002. |

## Map, tiles, rules tables

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x4343a0 | LoadMapData | `src/data/map_file.c:17` `map_file_parse`, `:55` `tile_attributes_parse`, `src/main.c` `load_map` | DIFFERENT-kept | Width, height (u16), cells row by row: tile word to `+0x0`, value word to the placement value, shroud 0x11, wear 0. TILEATR: 800 attribute dwords then 800 text ids. The port refuses a file whose size is not `4 + w * h * 4` or 6400 bytes and a width or height of 0 (the original reads whatever is there; every shipped file fits); a size above 128 is fatal in both. The row table and the circle pointers are the port's map stride and `CircleBitmaps`. The text-form quirks are dead. |
| 0x43bf50 | LoadVars | `src/data/game_tables.c` `vars_parse` | EXACT | 27 values, widths and offsets of the table (4-byte values 0x00..0x38, 0x44, 0x48; bytes 0x3c..0x43, 0x4c, 0x4d). The port requires the 80-byte size (KNOWN-DIFFERENCES). |
| 0x43c870 | LoadTechPos | `src/data/game_tables.c` `techpos_parse` | EXACT | 10 rows x 10 entries x 5 bytes: three unit groups (Atreides, Harkonnen, Ordos; 0xff none), signed x / y. |
| 0x44ed80 | ReadDataTypes | `src/data/game_tables.c` `tile_data_parse` | EXACT | 1000 dwords; bit 31 building, bits 16..23 side, low byte group. |
| 0x453ca0 | ReadSmokeData | `src/data/game_tables.c` `smoke_parse` | EXACT | 100 records of 0x21 bytes: count, s8 x[8], s8 y[8], explosion[8], period[8]. The port caps the count at 8 (the original does not check; shipped counts are 0..5). |
| 0x454010 | ReadArmour | `src/data/game_tables.c` `armour_parse` | EXACT | 30 warhead records of 0x14 (12 percentages, u32 radius, infantry death), 30 warhead names, 12 armour names, the two count bytes. |
| 0x4545b0 | ReadSpeed | `src/data/game_tables.c` `speed_parse` | FIXED | float[8][4], then the eight 0x20-byte class names (were read as four of 0x40 bytes). |

## LoadGraphics and Templates.bin

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x44f060 | LoadGraphics | `src/core/world.c:30` `world_init` (draws), `src/data/game_tables.c` `circles_parse`, `src/data/templates.c:127` `templates_parse`, `src/data/game_data.c` | EXACT | circles.bin as eight masks of (2r+1)^2 bytes; the 96 draws in order (above); Templates.bin as the 29 blocks at the offsets of the table, every field of `template-fields.md` at its offset and width (unit 0x00..0xaa, building 0x00..0x8c, bullet 0x00..0x18, explosion 0x1 / 0x4, the count bytes and dwords, the frame tables, the 0x56 named indexes, the explosion flags, the two building frame-count rows, the group counts). All 60 / 100 / 64 records are read, so the leftovers after the last unit, building and element (unit 27 `+0x1` = 23, building 62 `+0x88` = 23, ...) are kept as the file has them. Not kept (no live reader): unit `+0x2e`, `+0x34`, building `+0x5e`, explosion `+0x0`. The port requires the 133 140-byte size. The saturation tables are area 10's (`src/render/`). The text form is dead in retail. Kept: where the seed is set (KNOWN-DIFFERENCES "the random seed of a mission"). |

## Resource streams

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x449630 | SetTImageToResource | `src/data/resource.c:13` `walk` | FIXED | Flag, the 0x1c-byte record, pixels (`w * h` or `w * h * 2`), the palette record only for flag 1 with the palette flag, its 512 bytes only when the record's `+0x4` is non-zero ('Invalid palette' otherwise, now a refused stream), flag 2 takes the last flag-1 palette only when its own palette flag is set (the port gave every flag-2 image the last palette), another flag with a palette is refused ('Invalid flag'). The 5-6-5 rewrite at load is N/A: the port shows 5-5-5 (its odd-pixel quirk does not arise; no shipped 16-bit image has an odd pixel count). The shared palette does not carry over between streams in the port (no shipped stream starts with a flag-2 image; KNOWN-DIFFERENCES). |
| 0x4497b0 | LoadDataImages | `src/data/sprites.c:28` `sprite_index_build` | FIXED | The 29 steps in order with the Templates.bin counts. Fixed: step 17 fills crater column 0 with 32 images, then column 1 (the port alternated); steps 28 / 29 run over the building template count byte (were 100 rows). The port stops a table at its room where the original writes on (no shipped count exceeds a room). |
| 0x449cc0 | LoadDataResource | `src/data/game_data.c` (`DATA.R8`, `DATA.R16`) | EXACT | The whole file, walked. The port loads both depths once; the R16 set is optional. |
| 0x449d40 | FreeDataResource | `src/data/game_data.c` `game_data_free` | N/A-in-port | Freed at exit instead of at every mission end. |
| 0x449d60 | LoadUIBackBuffer | `src/main.c` (`UIBB.R8` / `UIBB.R16` raw) | EXACT | 640 x 400 raw pixels. Its overrun quirk (the whole file length read) does not arise with the shipped files. |
| 0x449fa0 | LoadUIGraphics | `src/data/ui_resource.c`, `src/main.c` | DIFFERENT-kept | 15 buttons (x, y, three images) and 10 images. The file name is fixed to `UI_ENG.R*` where the original builds `ui_<language>.r*` from the text id `language` (the shipped data is English only). `ui_resource.c` has its own copy of the stream reader, in which a flag-2 image gets no palette (the shipped UI files use flag 1 only). |
| 0x44a390 | FreeUIResource | - | N/A-in-port | Freed at exit. |
| 0x44b780 | LoadTImageResource | `src/data/game_data.c` (`MOUSE.R8`, `MOUSE.R16`) | EXACT | 265 images: 264 pointer images (33 x 8), then the 48 x 48 under-pointer image. |
| 0x44bd60 | LoadTileRes | `src/main.c` (tile set) | EXACT | 800 tiles. |
| 0x44bdf0 | LoadTileSet | `src/main.c` (`"%s.R8"` / `.R16` of the mission's tile set) | EXACT | |

## Colours and release

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x44ace0 | SetupSideColours | `src/core/world.c` (side colours), `src/render/` (palette) | N/A-in-port | The side-to-colour map belongs to the mission set-up (areas 1 and 6), the 8-bit palette patch of entries 0x80..0xff to area 10. |
| 0x44adf0 | GetColourTables | `src/data/game_tables.c` `colours_parse` | EXACT | 8 ramps x 16 words, 5-5-5. The 5-6-5 conversion is N/A (the port shows 5-5-5). |
| 0x453220 | FreeMouseRes | - | N/A-in-port | Resources live until exit. |
| 0x453330 | FreeTileSet | `src/main.c` (`resource_free` of the tile set before the next) | N/A-in-port | The dangling-pointer quirk does not arise. |
| 0x453370 | FreeGameImages | - | N/A-in-port | |
| 0x453880 | FreeRadarImages | - | N/A-in-port | Area 9's radar pictures. |

Fonts (`FONT.FNT`, `FONTCOL.FNT`, `FONT.BIN`; LoadFont 0x415810 is area
10's) are read by `src/data/font.c` and `font_map_parse`; area 10 compares
them.

## Tests

`tests/test_resource.c`: a flag-2 image without its palette flag has no
palette; a palette record whose `+0x4` is 0 refuses the stream. With
`DUNE2000_DATA` (`tests/test_real_data.c`): the crater columns (column 1
starts 32 images after column 0), SPEED.BIN's names ('Tracked', 'Flying',
the empty fifth name) and a factor.

## Errata for engine-spec-v2

None found. `resource-stream.md`'s description of step 17 ("first the 32
even entries, then the 32 odd ones") is right; the port had read it as
alternating.
