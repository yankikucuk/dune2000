# Coverage audit: in-game interface, renderer and audio

Area: `ingame-interface-render-audio`. Read-only audit of
`~/Developer/projects/dune2000/src` (mainly `interface/interface.c`,
`interface/hud.c`, `interface/tooltip.c`, `render/*`, `audio/audio.c`,
`core/sound.c`, `core/radar.c`, the frame in `main.c`) against
`DUNE2000.DAT` (`engine-spec/build/text.asm`), spec chapters 04, 05, 11.

Method: every routine reached from the frame hub (`0x4303c0` -> `0x40b5b0`,
`0x410480`, `0x40b4e0`, radar, sidebar, cursor), from
`HandleGameLoopEvents` `0x42b280` and from the Miles wrapper
`0x457cc0..0x459100`, plus the uncited functions of those ranges in
`uncited.tsv`. Findings marked with an address were read in the
disassembly during this audit; `EXACT*` means "the port cites the routine
and nothing in the frame order contradicts it, but its body was not
re-read in this round".


## 0. Fix status (2026-11-13)

Every finding of section 3 was re-read in the binary before the fix.
Open remainders are recorded in `docs/KNOWN-DIFFERENCES.md`.

| Finding | Status |
|---|---|
| 1 move markers (`0x43e780`, `0x40fa00`, `0x4302e0`) | done; the stray write `0x43e7ea` is not reproduced (awaiting decision) |
| 2 craters (`0x40b5b0`, jitter `0x44f325`) | done; both jitter indexes are `(tx + ty) & 15` |
| 3 message lines | done: only text callers (also ReachedUnitLimit, NeutralBecomeHostile), 5 lines, 200 ticks, captions removed; the trimming loop never runs in the original (kept); font palette unverified; chat-page offset deferred |
| 4 selection marks in sort order, saboteur / carryall / upgrade markers | done (`interface/game_view.c`); the upgrade marker shows once the type was upgraded (`+0x24544[type id]`) |
| 5 speech rings | done (`0x458760`, 4 per ring, own-ring duplicates, ResetSoundQueues) |
| 6 box selection | done (map pixels, both axes, strict, empty box keeps, any box ends the cursor mode, selection voice) |
| 7 primary building | done (`0x42b1d0` table: yard, factories, barracks, WOR, starport, palaces; real buildings only) |
| 8 radar | done (green frame, cloaked enemies hidden, worms, next cell, plain frame behind the map, fade counter); 16-bit radar constants open |
| 9 music | done (game RNG over the music folder, campaign only: `0x458f7a` excludes skirmish, so this audit's "also in skirmish" was wrong) |
| 10 sidebar | done (half-icon scroll, starport digit, price line removed, tangent-table clock) |
| 11 drag rectangle | done (colour, layer, clip) |
| 12 placement marks layer | done |
| 13 mission banner | done |
| 14 positional sound, volume scales | done; mixer law recorded (awaiting decision) |
| 15 flash counters, capture-mark buildings | done |
| 16 air pass | done (group digits on every aircraft, no box, plain body) |
| 17 explosion tints | open (recorded) |
| 18 shade tables | done: the retail game loads PALETTE.RES; the rebuilt tables differ in thousands of entries |
| `0x42b280` cursor routine | done branch by branch; the unit hit test (`0x4a1e70`) stays open |
| viewing other sides' objects | done (selected bytes on every side, box drawn) |

New findings made while fixing: BlitVehicles draws the map specials
(crates, bloom stages via image byte `+4`, which starts at 4 for map
blooms, `0x4527f8`) before the display list; the home view takes the
lowest building type (`0x455e7d`); a hidden-cell click only moves units
(`0x42d1ad`); empty ground with nothing selected keeps a selected
building; special actions are the clicked unit's alone and answer with
the selection voice; building attack orders need a selected turret
(`0x4a2460`) that reaches the target; the repair cursor turns over own
damaged vehicles while a repair pad stands; labels are not drawn on a
half-scrolled column.
## 1. Summary

| Status | Routines | Bytes |
|---|---:|---:|
| EXACT (checked in this audit) | 38 | 18,099 |
| EXACT* (cited, not re-read this round) | 18 | 14,736 |
| PARTIAL | 30 | 31,264 |
| DESCRIBED | 9 | 4,640 |
| MISSING | 11 | 3,168 |
| N/A (debug overlays, DirectDraw save-under, Miles cache / streaming) | 14 | 6,768 |
| **Total** | **120** | **78,675** |

The biggest PARTIAL by size is `HandleGameLoopEvents` `0x42b280` (12,928
bytes): selection, the cursor, the sidebar clicks and the keys are ported
branch by branch in places, but several branches below differ.

## 2. Function by function

| Address | Bytes | Routine | Status | Port | Notes |
|---|---:|---|---|---|---|
| `0x40b240` | 64 | restore under tooltip | N/A | — | full-frame redraw makes save-under unnecessary |
| `0x40b280` | 48 | restore under cursor | N/A | — | full-frame redraw |
| `0x40b2b0` | 288 | draw mouse cursor | EXACT | `interface/hud.c:732, interface/interface.c:1311` | -24 cell origin minus hot spot, frame every 3rd call; port adds a frame-0 fallback (harmless) |
| `0x40b3d0` | 272 | draw tooltip | PARTIAL | `interface/tooltip.c:285` | cited; 16-bit text colours go through the 8-bit palette (nearest) instead of exact RGB; not re-read line by line |
| `0x40b4e0` | 208 | drag rectangle | PARTIAL | `interface/hud.c:276` | colour white vs 0x50f12c (8-bit nearest 49,45,41) / 0x50ee28 (16-bit); anchor kept in screen not map coords; drawn before the shroud instead of after the view hub; clip top+1..479 |
| `0x40b5b0` | 672 | tile pass | PARTIAL | `render/map_view.c:27` | crater overlays (cell +9 > 0x10, rock 0x6d0728 / sand 0x6d072c, jitter 0x4fc9e0/0x4fb930) not drawn |
| `0x40b850` | 400 | shroud pass | EXACT* | `render/map_view.c:63` | opaque for nibble 1, shade blit for edges; spot-checked only |
| `0x40b9e0` | 160 | debug overlay helper | N/A | — | debug (0x510430 / 0x40c250) |
| `0x40ba80` | 512 | debug overlay | N/A | — | only when debug byte 0x510430 |
| `0x40bc80` | 512 | debug overlay | N/A | — | only when debug byte 0x510430 |
| `0x40be80` | 976 | debug overlay | N/A | — | only when debug byte 0x510430 |
| `0x40c250` | 2672 | debug text overlay (Queue/Channel) | N/A | — | debug info page |
| `0x40ccc0` | 192 | draw digit counter | EXACT | `interface/hud.c:356` |  |
| `0x40cd80` | 96 | credits counter | EXACT | `interface/hud.c:356` | spice + cash at x 390 |
| `0x40cde0` | 32 | reset message ring | PARTIAL | `interface/interface.c:21` | port clears with the interface; original ring 0x4fca88..0x4fca90 |
| `0x40ce00` | 304 | timer + message lines | PARTIAL | `interface/hud.c:710` | timer exact; messages: 5 lines vs 4, +20 px when PAGE_INGAME/GAMEMESSAGE is open, line cut to fit 480-8 px, port font colour 255 vs 0x50f2dc/0x50ee20 |
| `0x40cf30` | 272 | add message line | DESCRIBED | `interface/interface.c:1344, core/world.c:104` | port fills the log from every EVA event with invented English text; original only gets ~10 callers (FremenReady, ReachedUnitLimit, BuildingEngineered, mission text, network) |
| `0x40d040` | 48 | expire oldest message | DESCRIBED | `interface/hud.c:723` | original: oldest dropped when tick 0x50ff64 > add + 200; port: 300 interface frames per line |
| `0x40d070` | 400 | power bar | EXACT | `interface/hud.c:636` | image 1 <=50, 2, 3 >=100; incremental redraw equivalent |
| `0x40d200` | 608 | ColourFadeIn | PARTIAL | `interface/hud.c:578` | replayed per frame; 8-bit plain blit as original |
| `0x40d460` | 832 | score panel (map toggle) | EXACT* | `interface/hud.c:505` | cited; not re-read this round |
| `0x40d7a0` | 96 | radar power-up animation | PARTIAL | `interface/interface.c:1149, interface/hud.c:620` | house >= 3 uses frame 0 in original, port frame 3 |
| `0x40d800` | 928 | radar map | PARTIAL | `interface/hud.c:532` | view box green 0x50ee24 / 0x50f200 not white; enemy units with +8 & 4 (cloaked) not drawn in original, drawn in port; worms in 0x50f12c / 0x50ee28 not side colour; first frame after fade re-blits frame 0x77b2a8 |
| `0x40dba0` | 2768 | UpdateIconImage (clock sweep) | DESCRIBED | `interface/hud.c:303` | atan2 per pixel instead of the 8.8 tangent table 0x6d1ce8 per row; edges of the sweep differ |
| `0x40e670` | 2064 | BlitUIIcons | PARTIAL | `interface/hud.c:375` | scroll animation (half-icon shift + extra icon while first != target, 0x40e6d0) missing; Ready colour quantised in 16-bit |
| `0x40ee80` | 528 | starport page | PARTIAL | `interface/hud.c:439` | ordered-count digit drawn always (num0 too), port only > 0; port adds a price line (port only) |
| `0x40f090` | 1056 | upgrade panel | EXACT* | `interface/hud.c:464` | cited; not re-read this round |
| `0x40f4b0` | 144 | redraw changed buttons | N/A | — | full redraw every frame |
| `0x40f540` | 784 | building foundations | EXACT* | `render/map_view.c:351` | cited; spot-checked |
| `0x40f850` | 432 | bullets | EXACT* | `render/map_view.c:617` | cited |
| `0x40fa00` | 208 | draw move markers | MISSING | — | EX_PUFF frames through the shade blit 0x4191f0, every 3 frames |
| `0x40fad0` | 720 | explosions | PARTIAL | `render/map_view.c:597` | red / green tints (0x40 / 0x80, 0x41b910 / 0x41bdb0) drawn plain |
| `0x40fda0` | 784 | placement cursor | PARTIAL | `interface/hud.c:249` | drawn after units and explosions instead of before the infantry pre-pass |
| `0x4100b0` | 864 | concrete placement cursor | PARTIAL | `interface/hud.c:249` | as above |
| `0x410410` | 112 | placement adjacency | EXACT* | `interface/interface.c:136` | cited |
| `0x410480` | 384 | view hub | PARTIAL | `main.c:556` | order differs (placement, selection, drag box); mission banner centred (y = (380 - h) / 2 + 20, failed wins) vs port y = 140 |
| `0x410600` | 6048 | BlitVehicles + display list draw | PARTIAL | `render/map_view.c:508, interface/hud.c:171` | selection marks drawn per record in sort order (port: one pass after everything); saboteur blobs, carryall-wait marker 0x77aba0 (state 18) and upgrade marker 0x77ab98 missing; flash of a selected building runs down twice per frame; flash counts only for listed records; buildings with 0x100000 skipped |
| `0x411da0` | 1216 | air pass | PARTIAL | `render/map_view.c:186` | group digit drawn for every aircraft / carried unit in a group (port: only selected); no selection box for aircraft (port draws one) |
| `0x412260` | 592 | AddToDisplayList | EXACT | `render/map_view.c:454` |  |
| `0x4124b0` | 192 | lens offsets | EXACT* | `render/framebuffer.c:496` | cited |
| `0x412570` | 352 | SetLensImage | EXACT* | `render/framebuffer.c:496` | cited |
| `0x4126d0` | 1696 | infantry under vehicles pre-pass | EXACT* | `render/map_view.c:513` | port reuses draw_unit; 1,696-byte routine not compared |
| `0x4457d0` | 256 | sand particles draw | EXACT* | `render/map_view.c:476` | cited |
| `0x4458d0` | 224 | particle 16-bit darken | EXACT* | `render/map_view.c:496` |  |
| `0x43e780` | 160 | add move marker | MISSING | — | called on move / attack-tile orders (0x42d8f1) |
| `0x4302e0` | 32 | reset move markers | MISSING | — |  |
| `0x417920` | 704 | final copy + shake | EXACT | `main.c:1238` | N/A parts: DirectDraw lock/flip |
| `0x417be0` | 499 | BlitTImage | EXACT | `render/framebuffer.c` | semantics reimplemented per blit kind |
| `0x4188a0` | 240 | BlitClipTImage | EXACT | `render/framebuffer.c` |  |
| `0x418720` | 384 | BlitClipTImage (no remap) | EXACT | `render/framebuffer.c` | uncited |
| `0x418a20` | 1056 | DrawLineClipTImage | EXACT | `interface/hud.c:167` | only h/v lines used |
| `0x418e40` | 128 | rectangle outline | EXACT | `interface/hud.c:281` | uncited; port hline/vline |
| `0x41a420` | 1008 | BlitTImageCopy | EXACT | `render/framebuffer.c:66` |  |
| `0x41a810` | 1744 | grey copy | EXACT | `render/framebuffer.c:451` | 8-bit: (r+g+b)/3+3 via nearest; spec says the value is not clamped |
| `0x41aee0` | 1456 | stealth shade | EXACT* | `render/framebuffer.c:396` | cited; not re-read |
| `0x41d530` | 1504 | stealth threshold shade | EXACT* | `render/framebuffer.c:396` | cited; not re-read |
| `0x41d010` | 1072 | mask blit | EXACT* | `render/framebuffer.c:423` | cited; not re-read |
| `0x41b490` | 1152 | lighten | EXACT | `render/framebuffer.c:317` |  |
| `0x41b910` | 1184 | red tint | MISSING | — | flag 0x40 drawn plain |
| `0x41bdb0` | 1184 | green tint | MISSING | — | flag 0x80 drawn plain |
| `0x41c250` | 1360 | 50 % blend | EXACT | `render/framebuffer.c:356` |  |
| `0x41c7a0` | 832 | shadow | EXACT | `render/framebuffer.c:377` |  |
| `0x41cb10` | 1280 | additive | EXACT | `render/framebuffer.c:336` |  |
| `0x419220` | 1152 | BlitTImageShade | EXACT | `render/framebuffer.c:106` |  |
| `0x4196a0` | 848 | opaque blit (shroud) | EXACT | `render/map_view.c:95` |  |
| `0x4199f0` | 80 | half table | DESCRIBED | `render/shade.c:24` | rebuilt from the spec formula, not compared with PALETTE.RES |
| `0x419a40` | 192 | darken table | DESCRIBED | `render/shade.c:12` | as above |
| `0x419b00` | 240 | lighten table | DESCRIBED | `render/shade.c:18` | as above |
| `0x419bf0` | 176 | blend table | DESCRIBED | `render/shade.c:29` | as above |
| `0x419ca0` | 240 | additive table | DESCRIBED | `render/shade.c:29` | as above |
| `0x41a0a0` | 272 | BlitFontChar | EXACT | `interface/hud.c:40` |  |
| `0x415eb0` | 224 | GL_DrawString | PARTIAL | `interface/hud.c:40` | uncited; first-character / spacing fields not compared |
| `0x4161d0` | 96 | GL_DrawStringCentered | EXACT | `interface/hud.c:99` |  |
| `0x415260` | 128 | outline box | EXACT | `interface/hud.c:84` |  |
| `0x415570` | 208 | tooltip box helper | EXACT* | `interface/tooltip.c:275` | cited |
| `0x415780` | 144 | filled framed box | EXACT* | `interface/tooltip.c:275` | cited |
| `0x415d20` | 336 | text helper | EXACT* | `interface/tooltip.c` | cited |
| `0x42b280` | 12928 | HandleGameLoopEvents (cursor, clicks, sidebar, keys) | PARTIAL | `interface/interface.c` | see findings: box select, primary click, cursor, foreign selection (known) |
| `0x4a26e0` | 288 | box / E-key select | PARTIAL | `interface/interface.c:302` | drag needs \|dx\| > 3 AND \|dy\| > 3 (port OR); an empty box keeps the selection; strict bounds; no response voice after a box in port (0x42c88b) |
| `0x42b1d0` | 128 | can-be-primary test | MISSING | — | >1 of the type and a factory kind; port sets primary on every second click |
| `0x42b250` | 48 | any starport unit ordered | PARTIAL | `interface/interface.c` | uncited |
| `0x4a2390` | 48 | deselect all | EXACT | `interface/interface.c:244` |  |
| `0x4a2540` | 64 | repair-pad selection test | MISSING | — | own-building cursor (known item) |
| `0x4a2650` | 96 | select ally unit | MISSING | — | known: viewing other sides |
| `0x4a26b0` | 48 | select ally building | MISSING | — | known: viewing other sides |
| `0x4a2800` | 208 | centre on selected units | EXACT | `interface/interface.c:769` |  |
| `0x4a28d0` | 272 | centre on selected building | EXACT | `interface/interface.c:785` |  |
| `0x4a29e0` | 160 | select next unit | EXACT | `interface/interface.c:798` |  |
| `0x455a60` | 144 | select group | EXACT | `interface/interface.c:847` |  |
| `0x455af0` | 208 | centre on group | EXACT | `interface/interface.c:874` |  |
| `0x455e30` | 624 | home view | EXACT | `interface/interface.c:719` |  |
| `0x4333a0` | 3680 | ToolTips | EXACT* | `interface/tooltip.c` | cited throughout; not re-read this round |
| `0x457a80` | 352 | SOUND.RS load | EXACT | `audio/audio.c:33` | file format |
| `0x457cc0` | 320 | ISampleManager | N/A | — | Miles / wave-out |
| `0x457eb0` | 240 | sample cache load | N/A | — | no shipped WAV or AUD exceeds 64 KiB, so the cache limit is never visible |
| `0x457fa0` | 240 | cache slot pick | N/A | — |  |
| `0x458130` | 288 | PlaySample | EXACT | `audio/audio.c:83` |  |
| `0x458410` | 80 | IsSamplePlaying | EXACT | `audio/audio.c:292` |  |
| `0x458460` | 352 | positional effect | PARTIAL | `audio/audio.c:116` | on-screen test \|dx\| <= 7, \|dy\| <= 5 (port 8 / 6); right pan clamp 0x70 (port 0x6f) |
| `0x4585c0` | 32 | reset rings | MISSING | — | ResetSoundQueues 0x4588c0 never called in the port |
| `0x458640` | 112 | queued-in-ring test | PARTIAL | `audio/audio.c:137` | original checks only the ring of the request's priority |
| `0x4586b0` | 96 | enqueue | PARTIAL | `audio/audio.c:161` | 5-slot ring holds 4 (one slot always free); port 5 |
| `0x458760` | 224 | queue voice | PARTIAL | `audio/audio.c:147` | non-unique requests are queued while channel 0 speaks (dropped only when a ring holds something or S_MONEYTICK is involved); port drops them |
| `0x458840` | 128 | house voice | EXACT | `audio/audio.c:219` |  |
| `0x4588c0` | 32 | ResetSoundQueues | MISSING | — | game start / load / end |
| `0x4589e0` | 544 | voice driver | PARTIAL | `audio/audio.c:167` | volume gSFXVolume in game and 100 in menus on Miles' 0..127 scale; port 127 * sfx / 100 |
| `0x4588e0` | 256 | AUD half-buffer decode | N/A | — | port decodes whole file |
| `0x458c00` | 208 | AUD chunk reader | N/A | — | data/aud.c, public format |
| `0x458cd0` | 416 | OpenMusic | N/A | — | streaming |
| `0x458e70` | 320 | RefillMusic | PARTIAL | `audio/audio.c:403` | track end sets 0x78e140 in any running game; port rotates only with a rotation house |
| `0x458ff0` | 48 | music volume | PARTIAL | `audio/audio.c:414` | gCDVolume in game, 100 elsewhere; port gCDVolume everywhere |
| `0x459020` | 160 | PlayMusic | PARTIAL | `main.c:862` | in game with gGameType != 0 it does nothing (skirmish keeps its first track; port matches by not rotating) |
| `0x469870` | 48 | track-end hook | PARTIAL | `audio/audio.c:406` |  |
| `0x4698a0` | 624 | random next track | DESCRIBED | `audio/audio.c:356` | original draws the game RNG (0x4302d0, rand % file count, redraw while equal) over the files found in the music folder; port uses its own LCG over a fixed list |
| `0x469b10` | 368 | TrackForHouse | EXACT | `audio/audio.c:344` |  |
| `0x4874a0` | 208 | PlayUnitResponse | EXACT | `audio/audio.c:254` |  |
| `0x44b040` | 80 | SetupRadarMap | EXACT | `core/radar.c:4` |  |
| `0x44b0f0` | 160 | SetPixelOnRadar8 | EXACT | `core/radar.c:38` | uncited; writes the shrouded copy only on cells with shroud byte 0 |
| `0x44b190` | 144 | SetPixelOnRadar16 | PARTIAL | `core/radar.c:38` | 16-bit copies unless the shrouded pixel is the black 0x510068; colours are palette-nearest, not the exact 16-bit constants |
| `0x44b220` | 320 | radar terrain build | EXACT | `core/radar.c:22` | uncited; order and 8-bit colours match (building, spice 25,25,25, sand, 0x2000 15,12,12, rock 17,17,17) |

## 3. Findings, ranked by what a player sees or hears

### High

1. **Move markers are missing.** A move or attack-ground order adds an
   `EX_PUFF` marker at the clicked point (`0x42d8f1` -> `0x43e780`, ten
   records at `0x50f000`, reset `0x4302e0`); the view hub draws them after
   the bullets with the shade blit `0x4191f0`, a frame every third call
   (`0x40fa00`, called at `0x410531`). The port has no counterpart
   (nothing in `src/` refers to `0x50f000`, `EX_PUFF` or a marker).
2. **Terrain craters are never drawn.** The tile pass draws a crater over
   every cell whose wear byte `+9` exceeds `0x10`: set `(wear >> 4) + 16 x
   parity` from the rock set `0x6d0728` (cell flag `0x8000`) or the sand
   set `0x6d072c` (flag `0x10000`), shifted by the jitter tables
   `0x4fc9e0` / `0x4fb930` (`0x40b6cf..0x40b7d4`). The port loads the
   images (`src/data/sprites.c:49`) and keeps the wear byte
   (`MapCell.concrete_damage`) but `map_view_draw_tiles`
   (`src/render/map_view.c:27`) never blits them, so battlefields stay
   clean. The jitter tables are filled with two game `rand()` draws per
   entry at start-up (`0x44f325..0x44f36d`, 32 draws); check whether the
   port's start-up RNG count accounts for them.
3. **The message lines show text the original never shows.** In the
   original the five-line ring `0x4fcabc` is fed by only about ten callers
   of `0x40cf30` (`FremenReady` `0x42e98d`, `ReachedUnitLimit`
   `0x43d9ec` / `0x43e3f9`, `BuildingEngineered` `0x4825d2`, the mission
   message event `0x43be9c`, alliance and network texts). The port pushes
   every EVA event into the log and prints invented English captions
   ("Construction complete", "Unit ready", "Base under attack", ...,
   `src/interface/hud.c:649..677`, drawn at `:715..726`). Also: five lines
   in the original, four in the port; a line expires 200 ticks of
   `0x50ff64` after it was added (`0x40d000`, oldest first, `0x40d040`),
   the port uses 300 interface frames (`hud.c:15`); lines start 20 px lower
   while `PAGE_INGAME` or `GAMEMESSAGE` is open (`0x40ce8d..0x40ceb7`);
   over-long lines are cut until `width + 8 < 480` (`0x40cfc5..0x40cff3`).
4. **Selection marks: three markers missing, and the wrong layer.**
   Missing: a selected own saboteur shows `+0x29 >> 5` full and the rest
   of 5 empty blobs (`0x411b1a..0x411bd8`); a unit in state 18 (waiting
   for a carryall) shows marker `0x77aba0` (`0x411c2c..0x411c51`); an own
   building whose type has an upgrade level `side + 0x24544[type]` shows
   marker `0x77ab98` (`0x4118c2..0x41191c`). The port draws only the
   harvester and refinery / silo blobs (`src/interface/hud.c:189`,
   `:231`). Layer: the original draws each box inside `BlitVehicles`
   while walking the sorted list, so later units, explosions, aircraft
   and bullets cover it; the port draws all boxes in one pass after the
   bullets (`src/main.c:573`), on top of everything.
5. **Speech queue drops what the original queues.** `0x458760` queues a
   non-unique request (unit responses, sidebar clicks, power effects)
   whenever both rings are empty, even while channel 0 is speaking; it is
   dropped only when a ring holds something or when `S_MONEYTICK` is the
   request or is playing (`0x4587a5..0x4587ef`). The port drops it
   whenever channel 0 is busy (`src/audio/audio.c:157`), so a unit
   answer given during an EVA line is lost instead of following it.
   Related: each 5-slot ring holds 4 (`0x4586dc`: full when `head + 1 ==
   tail`), the port 5; the duplicate test of unique requests looks only at
   the ring of the request's priority (`0x458640`), the port at both;
   `ResetSoundQueues` `0x4588c0` (game start, load, end) has no
   counterpart, so speech queued in the menus carries into the mission.

### Medium

6. **Box selection.** `0x42c820..0x42c89d` and `0x4a26e0`: the drag
   anchor is stored in map coordinates (`0x50efc0`), so a box dragged
   while the view scrolls (the original scrolls right while dragging past
   the view) keeps its corner on the map; the port keeps screen
   coordinates. A box needs `|dx| > 3` **and** `|dy| > 3` (port: or,
   `interface.c:1335`). Units count with strict bounds; the selection is
   cleared only when at least one unit lies in the box (an empty box
   changes nothing; port clears, `interface.c:312`); units in state 17 or
   state 8 with `+0x4f == 0` are skipped. A successful box plays the
   selection answer `PlayUnitResponse(0)` (`0x42c88b`); the port's box
   plays nothing.
7. **"Primary building" on every second click.** Clicking an already
   selected own building sets it primary and says `PRIMARY` only when
   `0x42b1d0` allows it (the side owns more than one of that type and the
   kind is a factory kind, table `0x42b23c`) and it is not primary yet
   (`0x42d644..0x42d6a0`). The port does it for any building, every time
   (`src/interface/interface.c:631..634`), so the voice repeats on yards,
   refineries and single factories.
8. **Radar.** `0x40d800`: the view frame is green (`0x50ee24`, nearest to
   0/50/0; 16-bit `0x50f200`), the port draws white (`hud.c:553`); enemy
   units with `+8 & 4` (cloaked) are not plotted (`0x40d969`), the port
   plots them (`hud.c:542..550`), which gives stealthed units away; units
   of special kind 5 (sandworms) use `0x50f12c` / `0x50ee28`, not the side
   colour. `SetPixelOnRadar16` (`0x44b190`) updates the shrouded copy
   unless that pixel is the shroud black `0x510068`; terrain and unit
   colours in 16-bit mode are exact constants (`0x432b97..`), the port
   maps palette indexes.
9. **Music changes use their own random numbers.** `0x4698a0` lists the
   `*.aud` files of the music folder (FindFirstFile order), keeps those
   `TrackForHouse` accepts, and picks `rand() % count` with the game RNG
   `0x4302d0` (`0x4699ff`, again at `0x469a68` while the pick equals the
   current track). It runs whenever a track ends in a running game
   (`0x458f83`), also in skirmish, where `PlayMusic` then refuses to
   switch (`0x459029..0x459032`: in game with `gGameType != 0`). The port
   uses a private LCG over a fixed list (`src/audio/audio.c:363`) and
   draws nothing from `world->rng`, so the simulation's random sequence
   departs from the original's at the first track end of every mission.
10. **Sidebar details.** No scroll animation: while a column's first icon
    differs from its scroll target the original draws it half an icon
    higher with one extra icon (`0x40e6d0..0x40e6fc`); the port jumps.
    Starport page (`0x40ee80`): the ordered-count digit is drawn for every
    slot, `num0` included (`0x40ef76..0x40efa5`); the port draws it only
    above 0 and adds a price line under each icon (`hud.c:459`) that the
    original does not have. The production clock (`0x40dba0`) uses the
    8.8 tangent table per row; the port computes `atan2` per pixel
    (`hud.c:311..317`), so the sweep's edge pixels differ.

### Low

11. Drag rectangle (`0x40b4e0`): colour `0x50f12c` (nearest 49/45/41) in
    8-bit, `0x50ee28` in 16-bit, not white (`hud.c:280`); drawn after the
    view hub (above the shroud), the port draws it before the shroud
    (`main.c:574..575`).
12. Placement marks (`0x40fda0` / `0x4100b0`) are drawn first in the view
    hub, under infantry, foundations and units (`0x410491..0x4104fe`); the
    port draws them after everything (`main.c:574`).
13. Mission banner: centred in the view, `y = 20 + (380 - h) / 2`, and
    "failed" wins over "accomplished" (`0x41054b..0x4105f1`); the port
    uses `y = 140` (`hud.c:728`).
14. Positional effects (`0x458460`): the view centre is `scroll / 32 +
    (7, 5)` and a sound is "on screen" (pan 0x40, volume 50) for `dx <= 7`
    and `dy <= 5`; the port accepts 8 and 6 (`audio.c:120`). The right pan
    limit is 0x70 (`0x80 - 0x10`), the port 0x6f. Speech volume is
    `gSFXVolume` in game and 100 in menus on Miles' 0..127 scale
    (`0x458b1f..0x458b33`); the port plays at `127 * sfx / 100`
    (`audio.c:176`), and music at `gCDVolume` also in the menus (original:
    100 outside the game, `0x459088..0x4590ac`).
15. `BlitVehicles` decrements a selected building's flash `+0x38` in the
    selection branch and again at the end (`0x41171f`, `0x411d41`), and
    only for buildings and units that made it into the display list
    (within 128 px of the view); the port counts every object down once
    (`interface.c:1131`). Buildings with `+0x28 & 0x100000` (the record a
    capture replaced) are left out of the list (`0x4106cd`).
16. Air pass (`0x411da0`): no selection box for flying units; the group
    digit is drawn for every flying or carried unit in a group, selected
    or not (`0x4121f9..0x412223`). The port draws boxes for selected
    aircraft and digits only for selected units. Check whether the
    original can select an aircraft at all (`interface_object_at` lets the
    port click one).
17. Explosion draw flags `0x40` / `0x80` (red / green tints `0x41b910` /
    `0x41bdb0`) are drawn plain (`map_view.c:571`); the comment says no
    shipped explosion uses them; that claim was not checked here.
18. The darken / lighten / blend / additive / half tables are rebuilt from
    the spec formulas (`render/shade.c`), never compared with the shipped
    `PALETTE.RES` (`0x24100` bytes). A byte compare would settle it.

## 4. Port-only behaviour (no original basis)

- English captions for every EVA event in the message lines
  (`src/interface/hud.c:649..677`).
- A price line under each starport icon (`src/interface/hud.c:459..460`).
- Music shuffle with a private LCG and a fixed 15-track list
  (`src/audio/audio.c:356..370`).
- The mixer's pan and gain law (`src/audio/audio.c:385..386`): a guess at
  Miles; at centre pan it halves effects and speech relative to music
  compared with Miles' own volume scale.
- Selection boxes for aircraft (`src/interface/hud.c:175`), and selecting
  aircraft by click (`src/interface/interface.c:106`, no `UNIT_AIR` test).
- A cursor frame-0 fallback when a frame image is empty
  (`src/interface/hud.c:738..742`).
- Message lifetime counted in interface frames (`hud.c:15`).

## 5. Corrections to the spec and to KNOWN-DIFFERENCES.md

Spec:
- 4.8 tile pass: the x jitter index is `(tx + ty) & 15` (`edi` is the
  running `tx + ty`, `0x40b744..0x40b756`), not `tx & 15`; the y index
  comes from a stack slot that was not resolved here, so recheck
  `ty & 15` as well.
- 4.8 radar: add the view frame colour (`0x50ee24` / `0x50f200`, green),
  the cloaked-unit test `+8 & 4` for other sides, and the worm colour.
- 4.8 selection: add that the air pass draws no selection box, that a
  selected building's flash is decremented twice per frame, and the
  saboteur / carryall-wait / upgrade markers with their addresses.
- 5.1 voice queue: the sentence "non-unique sounds ... are dropped unless
  both queues are empty and nothing blocks channel 0" is wrong; they are
  queued while channel 0 speaks unless `S_MONEYTICK` is involved. Each
  ring holds 4 entries, not 5.
- 5.1 positional: half view is 7 x 5 tiles (`240 >> 5`, `190 >> 5`).
- 5.1 music: the random pick uses the game RNG `0x4302d0`; `PlayMusic`
  does nothing in game when `gGameType != 0`.
- 11.5 starport: the count digit is drawn for every slot, 0 included.
- 4.8 power bar: the code picks image 1 for `<= 50`, 3 for `>= 100`, else
  2; the spec's "green <= 50 ... red >= 100" contradicts the port's
  "red <= 50 ... green >= 100"; check which file each index loads.
- New: the window procedure handles `WM_LBUTTONDBLCLK` (`0x49fc8d`) only
  by setting `0x7942a4`, which merely skips the menu widget mouse-down;
  there is no in-game double-click action, so the port needs none.

KNOWN-DIFFERENCES.md:
- "open - the full cursor routine" is still accurate; add that clicking a
  selected own building is also gated by `0x42b1d0` (finding 7), which is
  the same helper the cursor uses at `0x42b8ff`.
- "open - one cursor frame counter" is accurate (`0x40b388`).
- No entry covers findings 1 to 10; they should be recorded there per the
  owner's rule.
