# Port against engine-spec-v2, area 09: the in-game interface

Comparison of 2026-11-13. Reference: `engine-spec-v2/09-interface-ingame/`
(`scope.tsv`, 87 entries; `key-table.md`, `cursor-table.md`,
`button-table.md`, `input-state.md`) and the area-9 quirks of `SUMMARY.md`.
Port files: `src/interface/interface.c` (HandleGameLoopEvents and the
frame around it), `src/interface/selection.c` (selection helpers),
`src/core/order_generators.c` (Generate*Order), `src/interface/tooltip.c`,
`src/interface/hud.c` (sidebar draws), `src/platform/sdl_platform.c`
(input latches), `src/main.c` (speech hand-off, initial view,
ClearInputState call sites). Line numbers are those of the commit that
adds this file.

## Status words

| Status | Meaning |
|---|---|
| EXACT | does what the transcription does, nothing changed in this pass |
| FIXED | differed; changed in this pass to do what the transcription does |
| MISSING->ADDED | had no counterpart; added in this pass |
| DIFFERENT-kept | still differs, with the reason (recorded in docs/KNOWN-DIFFERENCES.md) |
| N/A-in-port | not needed in the port |
| REMAINING | not compared branch by branch in this pass (see "What remains") |

## Summary

| Status | Rows |
|---|---:|
| EXACT | 28 |
| FIXED | 39 |
| MISSING->ADDED | 4 |
| DIFFERENT-kept | 0 |
| N/A-in-port | 2 |
| REMAINING | 14 |
| **total** | **87** |

## Structural changes of this pass

* **Selection in the objects.** The port kept a separate selection list
  (`Interface.selection`, at most 64 units and one building, in click
  order). The original has none: unit `+0x19` and building `+0x35` are the
  selection, every query walks the side's list. The list is gone; every
  order, query, voice and box now reads the bytes in list order.
* **Order generators.** The interface built order records itself from
  its list, without the generators' filters. The thirty generators are now
  one module used by the input; the opponent's starport purchase uses it
  too (the opponent's other generator copies in `opponent.c` were compared
  in area 7 and have the same filters).
* **One pass in the original's order.** The pointer mode is chosen first
  (before the scroll, from the previous view), then edge scrolling, the
  sidebar keys, the radar, right press / release, left press, left
  release, the order keys, bookmarks and group keys. The pointer mode
  persists between frames (the diagonal scroll arrows depend on it).
* **Input latches.** Key repeats are presses (WM_KEYDOWN), held keys
  follow key events, modifiers are one key each for left and right, the
  left button's press and release positions are kept (`left_press_x/y`,
  `left_release_x/y`); ClearInputState (`platform_clear_input`) runs at
  the menu loop's start and at the game's start.
* **Speech in call order.** Sample keys, sample ids, house voices and
  unit responses are kept in one ordered list per pass; a unit response
  carries the selection at the call.

## Function by function

| Address | Name | Port | Status | Notes |
|---|---|---|---|---|
| 0x40b240 | RestoreUnderTip | none | N/A-in-port | the port redraws the whole frame every frame; nothing to restore |
| 0x40b280 | RestoreUnderPointer | none | N/A-in-port | as above |
| 0x40b2b0 | DrawPointer | `hud_draw_cursor` hud.c 823 | REMAINING | |
| 0x40b3d0 | DrawTipBox | `tooltip_draw` tooltip.c 310 | REMAINING | |
| 0x40b4e0 | DrawSelectionBox | `draw_drag_box` game_view.c 307 | REMAINING | |
| 0x40cd80 | DrawCredits | `draw_credits` hud.c 281 | EXACT | cash + spice, x 390, y 0 (0x78e0a0 is .bss), 10 px per digit |
| 0x40cde0 | ClearMessages | `interface_init` interface.c | EXACT | |
| 0x40ce00 | DrawClockAndMessages | `draw_timer_and_messages` hud.c 767, `interface_expire_message_line` interface.c 110 | FIXED | the clock is drawn unless the timer is -1 (was: >= 0); minutes t / 1500, seconds t / 25 % 60, (420, 24); newest line first; one expired line dropped per frame, only while a line is shown |
| 0x40cf30 | AddMessage | `interface_add_message_line` interface.c 100 | EXACT | 127 characters; the shortening loop never runs (see errata); the unused second argument is not kept |
| 0x40d040 | DropOldestMessage | `interface_expire_message_line` | EXACT | |
| 0x40d070 | DrawPowerBar | `draw_power_bar` hud.c 747; store in `power_transition_sounds` production.c | FIXED | the picture of the full repaint equals the partial redraws; the store of `+0x245b4` now skips an unchanged ratio with 0xffff counting as 0, so the ratio stays unshown at 0 power and the first rise is silent (quirk) |
| 0x40d460 | DrawScorePanel | `draw_score_panel` hud.c 531 | REMAINING | |
| 0x40d7a0 | DrawRadarOff | `hud_draw_radar` hud.c 715 | REMAINING | |
| 0x40d800 | DrawRadar | `draw_radar_map` hud.c 574 | EXACT | centred map, unit dots at the blockTo cell (shroud byte 0, cloaked foreign units out, worm colour, airborne only ornithopters), view box with the right edge's - 1 and none at the bottom (quirk); 16-bit colours open in KNOWN-DIFFERENCES |
| 0x40dba0 | UpdateIconImage | `draw_icon_with_progress` / `hud_sweep_revealed` hud.c 229 / 197 | REMAINING | |
| 0x40e670 | BlitUIIcons | `draw_build_page` hud.c 324 .. 405 | FIXED | the columns now show the icon lists +0x260bc / +0x261b4 in their order (were ordered by type id); clocks, labels and the incremental mode not compared (REMAINING part) |
| 0x40ee80 | DrawStarportPage | `draw_starport_page` hud.c 412 | REMAINING | |
| 0x40f090 | DrawUpgradePage | `draw_upgrade_page` hud.c 486 | REMAINING | |
| 0x40f4b0 | DrawSidebarButtons | `hud_draw_sidebar` hud.c 783 | REMAINING | |
| 0x42a420 | ClearInputState | `platform_clear_input` sdl_platform.c 190; calls in main.c `enter_menu_loop`, `enter_game` | MISSING->ADDED | clears pressed and held keys and the six button latches, keeps positions; queued events set their latches again at the next poll (quirk); the GameLoop call is at the game's start (see errata) |
| 0x42af20 | ButtonHit | `interface_button_hit` interface.c 150, `button_hit` | EXACT | state 1 only, size of the state-0 image, byte of the state-1 image at `(y - y0) * width + x - x0`; `mark` sets state 2 |
| 0x42b1d0 | MoreThanOnePrimaryCapable | `more_than_one_primary_capable` interface.c 449 | EXACT | group count > 1, classes 2, 7, 8, 9, 11, 12, 13, 17, 18, 19 |
| 0x42b280 | HandleGameLoopEvents | `handle_game_loop_events` interface.c 1613 and the part functions below | FIXED | rewritten part by part; see the part table |
| 0x432f50 | SetUnitGroup | `selection_set_unit_group` selection.c 391 | EXACT | now over the selected bytes; Ctrl + digit repeats every frame while held |
| 0x4333a0 | UpdateToolTip | `tooltip_update` tooltip.c 264 | FIXED | the map tip takes UnitAtPoint (cloaked units found, a cloaked foreign one gives no tip) and else the building on the cell, not the selection boxes; the build page reads the icon lists (-1: no tip); every price but -1 and 0 is printed. Hover counter, regions, layout and limits were already as transcribed; the unused rect 0x5100d8 is not kept |
| 0x440df0 | GenerateUnitMoveOrder | order_generators.c 121 | FIXED | side's list order, low byte of x / y, outside the map nothing (fatal in the original) |
| 0x440ee0 | GenerateHarvesterRefineryOrder | 133 | FIXED | every selected unit, the refinery slot and own side as target |
| 0x440f80 | GenerateUnitRepairOrder | 141 | FIXED | non-infantry filter, pad slot as target |
| 0x441030 | GenerateOneUnitRepairOrder | 149 | FIXED | pad 0xffff, target side the own side; the port had sent a one-unit selection order |
| 0x441090 | GenerateUnitAttackUnitOrder | 159 | FIXED | armed units only; target must be a unit without flags 0x400140 (fatal otherwise: nothing queued) |
| 0x4411a0 | GenerateUnitAttackBuildingOrder | 173 | FIXED | classes 1, 6, 0xe never; 3, 4 not at an own building |
| 0x441270 | GenerateUnitAttackTileOrder | 182 | FIXED | armed units only |
| 0x441320 | GenerateUnitGuardOrder | 190 | FIXED | armed units only (the port had listed every selected unit) |
| 0x4413c0 | GenerateUnitScatterOrder | 196 | FIXED | list order |
| 0x441450 | GenerateUnitRetreatOrder | 202 | FIXED | low bytes of the cell |
| 0x4414f0 | GenerateAllyOrder | 225 | MISSING->ADDED | first other side with a selected object; nothing once the mission is lost; its only caller (key A) needs a network game |
| 0x4415e0 | GenerateStopOrder | 236 | FIXED | one counter for both records: units alone give 0x1c and 0x1d, the building record lists the units first (quirk) |
| 0x4416c0 | GenerateBuildingAttackUnitOrder | 247 | FIXED | every selected building with a turret (was: one building) |
| 0x441780 | GenerateBuildingAttackBuildingOrder | 256 | FIXED | as above |
| 0x441840 | GenerateSetPrimaryOrder | 265 | FIXED | lists every selected building; ProcessOrder takes the first (quirk) |
| 0x4418d0 | GenerateBuildBuildingPickOrder | 274 | EXACT | the port's record keeps groups: the input sends the icon template's group |
| 0x441920 | GenerateBuildBuildingCancelOrder | 279 | EXACT | as above |
| 0x441970 | GenerateBuildPlaceBuildingOrder | 284 | FIXED | a type other than the record's is the original's fatal error: nothing queued |
| 0x441a50 | GenerateBuildUnitPickOrder | 298 | EXACT | |
| 0x441aa0 | GenerateBuildUnitCancelOrder | 303 | EXACT | |
| 0x441af0 | GenerateToggleRepairOrder | 308 | EXACT | |
| 0x441b40 | GenerateSellOrder | 317 | FIXED | refused for the local side once the mission is lost |
| 0x441ba0 | GenerateStarportPickOrder | 327 | EXACT | |
| 0x441bf0 | GenerateStarportUnpickOrder | 332 | EXACT | |
| 0x441c40 | GenerateStarportPurchaseOrder | 337 | FIXED | one purchase until it runs: side +0x262a4 (`purchase_queued`, added to `Side`), cleared by ModelStarportPurchase (production.c) |
| 0x441ca0 | GenerateStarportCancelOrder | 346 | EXACT | |
| 0x441ce0 | GenerateUpgradePickOrder | 352 | EXACT | |
| 0x441d30 | GenerateUpgradeCancelOrder | 357 | EXACT | an empty slot is sent as 255 (quirk) |
| 0x441d80 | GenerateUnitSpecialActionOrder | 362 | EXACT | |
| 0x441dd0 | GenerateSpecialWeaponOrder | 367 | EXACT | |
| 0x44b040 | SetupRadarMap | `radar_setup` core/radar.c 4 | REMAINING | |
| 0x44b090 | SetupRadarSideColours | `radar_setup` | REMAINING | |
| 0x44b0f0 | SetPixelOnRadar8 | `radar_set_pixel` radar.c 47 | REMAINING | |
| 0x44b190 | SetPixelOnRadar16 | `radar_set_pixel_colour` radar.c 38 | REMAINING | |
| 0x44b220 | RepaintRadarMap | `radar_rebuild` radar.c 52 | REMAINING | |
| 0x455a20 | DeselectUnits | `selection_deselect_units` selection.c 321 | MISSING->ADDED | |
| 0x455a40 | DeselectBuildings | `selection_deselect_buildings` 329 | MISSING->ADDED | |
| 0x455a60 | SelectGroup | `selection_select_group` 343 | FIXED | state-8 members neither count nor get selected, flags 0x140 members not selected, others deselected only when replacing, every building of the side deselected |
| 0x455af0 | GroupViewOrigin | `selection_group_view_origin` 363 | FIXED | the first unit of the group (was: the last), clamp map * 32 - view - 1 |
| 0x487570 | FlashUnit | `selection_flash_unit` 381 | EXACT | |
| 0x487580 | FlashBuilding | `selection_flash_building` 386 | EXACT | |
| 0x4a2390 | ClearAllSelections | `selection_clear_all` 60 | FIXED | bytes only (no list) |
| 0x4a23c0 | AnyUnitSelected | `selection_any_unit` 122 | FIXED | reads the bytes |
| 0x4a23f0 | AnySelectedUnitOfClass | 127 | FIXED | |
| 0x4a2430 | AnyBuildingSelected | 132 | EXACT | |
| 0x4a2460 | SelectedBuildingWithTurret | 141 | EXACT | |
| 0x4a24b0 | AnySelectedUnitArmed | 152 | FIXED | |
| 0x4a24f0 | AnyOtherSelectedUnitArmed | 157 | FIXED | the unit itself excluded even when it is another side's |
| 0x4a2540 | AnySelectedUnitNotInfantry | 162 | FIXED | |
| 0x4a2580 | AnySelectedInfantry | 167 | FIXED | |
| 0x4a25c0 | AllSelectedUnitsOfClass | 172 | FIXED | |
| 0x4a2610 | AnySelectedUnitWithTemplate35 | 185 | FIXED | |
| 0x4a2650 | SelectUnit | `selection_select_unit` 190 | FIXED | any side's unit; without toggle every side cleared, with it only that byte flips |
| 0x4a26b0 | SelectBuilding | `selection_select_building` 207 | FIXED | clears first, refuses dying and flags 0x2 / 0x4 |
| 0x4a26e0 | BoxSelect | `selection_box` 227 | FIXED | bytes; flags 0x140 units count as inside but are not selected |
| 0x4a2800 | CentreOnSelectedUnits | `selection_centre_on_units` 263 | FIXED | unsigned mean, clamp map * 32 - view (no - 1) |
| 0x4a28d0 | CentreOnSelectedBuildings | `selection_centre_on_buildings` 279 | FIXED | mean of every selected building's footprint centre |
| 0x4a29e0 | SelectNextUnit | `selection_select_next_unit` 296 | FIXED | state 8 refused outright; a selected unselectable unit is passed over (quirk) |
| 0x448f50 | static initializer (view width) | `VIEW_WIDTH` render/framebuffer.h | EXACT | 640 - 160 = 480 (compile-time) |
| 0x448f60 | ViewWidthInit | `VIEW_WIDTH` | EXACT | |
| 0x448f80 | static initializer (view height) | `VIEW_HEIGHT` | EXACT | 400 - 20 = 380 |
| 0x448f90 | ViewHeightInit | `VIEW_HEIGHT` | EXACT | |

## HandleGameLoopEvents part by part

| Range | Part | Port (interface.c) | Notes |
|---|---|---|---|
| 0x42b280..0x42bc1b | pointer mode | `choose_pointer_mode` 651, `mode_over_unit`, `mode_over_building`, `interface_ground_cursor`, `mode_without_units`, `mode_in_command`, `mode_outside_view` | nothing while a box is dragged; UnitAtPoint / BuildingOnCell instead of selection boxes; the cell's top-left pixel in the "nothing selected" and repair cases; modes 2 / 3 set the pointer twice; any-class saboteur / engineer tests; the radar's strict bounds; the asserts (odd map, cell out of range) leave the mode alone |
| 0x42bc1b..0x42be8d | edge scrolling | `edge_scroll` 713 | the drag over the sidebar scrolls right; diagonals from the mode left over; no pointer while a command mode or a drag is on |
| 0x42be8d..0x42bf18 | Up / Down sidebar keys | `arrow_keys_scroll_sidebar` 749 | every frame, silent, unsigned test against the icon counts |
| 0x42bf18..0x42c079 | radar with the left button held | `hold_on_radar` 772 | |
| 0x42c079..0x42c175, 0x42e11d..0x42e500 | right press | `right_press` 877, `right_press_build_page` 837 | ends the command mode and the drag; starport / upgrade grids (split at 561); building and unit cancel from the icon lists; paging by four with the count - 1 quirk; deselect over the view or the radar frame |
| 0x42c175..0x42c384 | right release, left press, command buttons | `right_release` 917, `left_press` 1083 | the drag starts at the press position |
| 0x42c384..0x42c742 | page buttons | `press_*_page_buttons` | |
| 0x42c742..0x42d903 | left release | `left_release` 1470, `release_on_icons` 1107, `release_on_map`, `release_place`, `release_repair`, `release_sell`, `release_special_target`, `release_plain_click` 1360 | box at the release position; icons at the release position; placement and sale cells from the release position, row 0 sent as row 1; repair click plays the unit's order voice and flashes it; plain click by UnitAtPoint; voices and flashes as transcribed |
| 0x42d903..0x42dbd6 | order keys | `order_keys` 1504 | S, X, P, G, R, H, E, N, T, Y, Home; A only in network games; skipped when the Options release opened the menu this pass |
| 0x42dbd6..0x42de1f | bookmarks, group keys | `bookmark_keys` 1535, `group_keys` 1570 | every frame while held; the inverted Shift latch; other sides deselected by the plain digit |
| 0x42de1f..0x42e11d | chat and paging keys | none | network play is not ported |

## Errata for engine-spec-v2

1. `messages-and-cash.md`, AddMessage 0x40cf30: the shortening loop's
   tests are inverted in the transcription. The code is `jb 0x40cff5`
   (0x40cfa7), then `jae 0x40cff5` (0x40cfc3) and `jb 0x40cfc5`
   (0x40cff3): after the first test found the line too wide, the second
   skips the loop, so long lines are never shortened. The pseudo-C shows
   a loop that truncates them.
2. `input-reset.md`: the GameLoop call of ClearInputState (0x430a64) is
   not "on leaving the game loop": it follows the mission set-up and the
   saved-game load, before the music starts (01-foundations
   `game-loop.md` 0x430a64), so the input is cleared at the game's start.

## What remains

The draws of the area were not compared branch by branch in this pass:
DrawPointer 0x40b2b0, DrawTipBox 0x40b3d0, DrawSelectionBox 0x40b4e0,
DrawScorePanel 0x40d460, DrawRadarOff 0x40d7a0, UpdateIconImage
0x40dba0, the clocks, labels and incremental mode of BlitUIIcons
0x40e670, DrawStarportPage 0x40ee80, DrawUpgradePage 0x40f090,
DrawSidebarButtons 0x40f4b0, and the radar image functions 0x44b040,
0x44b090, 0x44b0f0, 0x44b190, 0x44b220. Earlier audits of these draws are
in `docs/coverage/` and in the interface section of
`docs/KNOWN-DIFFERENCES.md`.
