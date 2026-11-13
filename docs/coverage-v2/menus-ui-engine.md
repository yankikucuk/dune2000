# Port against engine-spec-v2, area 08: menus and the UI engine

Comparison of 2026-11-13. Reference: `engine-spec-v2/08-menus-ui-engine/`
(`scope.tsv`, 411 entries; `commands.md` for the 229 command codes) and
`SUMMARY.md` (quirks of area 8). Port files: `src/interface/menu.c` /
`menu.h` (pages, widgets, events, navigation), `menu_commands.c` (the
keyword table and the four executors), `menu_variables.c` (the UI
variable tables and their callbacks, new in this pass),
`menu_transition.c`, `score.c`, `globe.c`, `credits_page.c`, `config.c`,
`src/data/ui_script.c`, `uib.c`, `ui_resource.c` and the menu parts of
`src/main.c`.

Every function of the scope was compared with the port branch by branch
(conditions, constants, call order, integer widths and signedness, record
fields). Network, modem, online, DirectPlay, CD and Windows-only code is
N/A: network play is deferred (ADR 0004).

## Status words

| Status | Meaning |
|---|---|
| EXACT | does what the transcription does, nothing changed in this pass |
| FIXED | differed and was made exact in this pass |
| MISSING->ADDED | had no counterpart and was added in this pass |
| DIFFERENT-kept | differs on purpose; recorded in `docs/KNOWN-DIFFERENCES.md` as awaiting decision |
| N/A-in-port | network / online / modem / CD / Windows code, or table bytes that are not code |
| PARTIAL-open, DIFFERENT-open, MISSING-open | still differs; listed under "What remains" |

## Counts

| Status | Functions |
|---|---:|
| EXACT | 87 |
| FIXED | 145 |
| MISSING->ADDED | 16 |
| DIFFERENT-kept | 5 |
| N/A-in-port | 64 |
| PARTIAL-open | 58 |
| DIFFERENT-open | 21 |
| MISSING-open | 15 |
| total | 411 |

## What changed in this pass

Commits `f8ba822` .. `d1fd9d0`:

- **Typed UI variables** (`menu_variables.c`, ui-variables.md): the nine
  tables of 0x4c64c8..0x4c7888 (S1 1, S2 4, S4 3, U1 11, U2 5, U4 4,
  String 23, BF 23 entries, 24 enum constants). A command writes only a
  variable its kind's table holds, cut to the kind's width, through the
  entry's callback when it has one (the callback replaces the store).
  Names in no table (`gNetConcrete`, `gLastCDTrack`) do nothing.
  Callbacks of the single-player pages: 0x479ee0, 0x4783f0, 0x478420,
  0x478450, 0x478640, 0x478880, 0x4784b0 (+ RefreshWormsText), 0x4784e0,
  0x478560 (+ RefreshCratesText), 0x478590, 0x478510, 0x478150, 0x4438a0.
- **The four executors** (`menu_commands.c`): the 229-entry keyword table
  with its init and at-end flags; RunCommands 0x46ac70 (prologue in both
  passes, the SetEditFocus / DisableThis fall-through into CheckIfValueS1,
  case 116 for GoBackMenuAndJumpTo and the no-handler codes, the AtEnd
  switch), RunSpecialCommands 0x46bfa0, RunInitCommand 0x46c420, the
  refresh pass 0x46d190 / RefreshPageValues 0x45ccd0 in slot order.
  CheckIfValue* tests only check boxes. Script navigation is queued only
  when nothing is pending (0x45b940).
- **Skirmish map list**: GetMapList 0x462590, MapListTakeSelection
  0x478ed0, ListBoxEnsureSelection 0x4793f0 / 0x479520, SetNetMap
  0x47b380: the list now starts with a map chosen and described.
- **Navigation**: ProcessMenuCommand 0x45ba20 (JumpToMenu, LOBBY_SCREEN,
  BackTo, RemoveMenu), ClosePage / CloseAllPages / OpenPage (EnableAll,
  the uncovered page's refresh, bottom-up close, the main menu timers),
  the press beside an in-game page (0x45a440, 0x45a370, 0x45a4f0),
  LOADMISSION as HOUSESELECTION (0x41dc02). The page music is the
  application's (`main.c` follow_page_music).
- **Save, load, delete**: UICheckSaveGame, UISaveGame, UILoadGame,
  DeleteGame. DeleteGame looked for its list on the wrong page and never
  deleted; overwriting a save replaced the next older file.
- **Score**: ComputeScore (zero sums), CreateScore (enemy record),
  ScoreTally (no pause after spice), BuildScoreMP (title underline only),
  LoadHighScores (house 3 defaults, short file).
- **Widgets**: CAnimation SetMode / StartMode / DoAnimation (every mode),
  list row height and drawing, value bar number box, button down look,
  text box edges / inset / underline, multi-state border.

Tests: `tests/test_menu.c` (`test_command_rules`, `test_save_pages`,
`test_navigation_rules`, `test_animation_modes`, the score and hs.dat
checks). Full ctest passes with and without the real data.

## What remains

Largest first; each is in the table below with its notes.

1. **Event routing** (0x41f970, 0x41f730, 0x41fc20, 0x41f5b0, 0x41f600):
   the original hands a press to every widget class under the pointer and
   releases every pressed button; the port stops at the first hit, skips
   disabled buttons on press, has no right-release deselect and no
   double-click messages.
2. **Value bar input** (0x474a00, 0x474d90, 0x474810): grab offset, step
   beside the thumb, 200 ms auto-repeat; the port jumps the value to the
   pointer. The region picture's size is not taken (0x4743f0).
3. **List box input and scroll bar** (0x46ffc0, 0x4705c0, 0x470830,
   0x470880, 0x46fed0, 0x462d90): arrows on release, track paging, grab
   offset, 5-pixel minimum thumb, multi-select marks, SetCurrentRow's
   same-row test from clicks; arrows as CButtons; ClearEntries keeps the
   selection.
4. **AddTextBox split** (0x4205d0): long texts become extra boxes at
   y + n * h at load; the port wraps at draw time inside one box.
5. **Redraw model**: dirty flags, RedrawEachTime / GrabBgdEachTime,
   background snapshots (0x424630, 0x45a560); IsUncovered (0x425150) so
   covered animations freeze.
6. **Picture sizes** of group boxes, check boxes, multi-state boxes and
   value bars (0x46e5b0, 0x472f00, 0x473320, 0x4743f0); the toggle
   button's second caption and its draw (0x46de10, 0x46e1b0, 0x46e130).
7. **Save list from files** (0x45db60, 0x47aa70): the port lists its 10
   cached slots instead of scanning S<n>/P<n> per game type.
8. **Smaller**: CInterface ctor (PRECAP/RECAP name, unknown page, union
   rectangle from `{640, 400, 0, 0}`), FindPageIndex case and row 0,
   FindSampleId's 0 for unknown, the AddCommand line filter, 8-bit hit
   test, key auto-repeat in edit boxes, LoadMenuImage's tga/bmp choice,
   the LOADING page held for its transition (0x42a705), SetLanguageTo.

## Errata for engine-spec-v2

- interface-constructor.md 0x41db4b and ui-records.md: the call is
  `SetRect(&bounds_40, 640, 400, 0, 0)`, an inverted empty rectangle the
  Add functions grow, not "0, 0, 640, 400".
- navigation.md and SUMMARY.md: BackMenuAndJumpTo's flag-0 pop still
  restarts the music and sets the refresh mark; the flag only gates
  `sub_461ca0` (0x45b3f4).
- ui-manager.md: +0x120 / `f_136` are written by the CInterface
  constructor and destructor; QueueNavigation has 84 call sites (53
  callers), the table says 53.
- menu-loop-and-startup.md: `g_4e1c58` is gPlayLongIntro from
  dune2000.cfg offset 0, not a plain .data flag.
- config-file.md "Default" column: the constructor sets unit count 6,
  tech level 7, credits 4000, opponents / crates / worms / side / colour 0
  (the port matches the binary).
- score.md: `g_78e10c` / `g_78e1dc` are +0x30 / +0x100 of campaign
  record `house * 10 + gMissionNumber - 1` (the table starts at
  0x78e1e0); globe.md region 0 is printed one dword off
  (`{x 1, y 72, count 5, (0,74) (64,73) ...}`).
- commands.md vs run-commands.md: the network option lock applies on
  every page except IPXLOBBY; the S column and the +0xbb R flag differ
  between the pages; rows 40 and 207 run in single player.
- ui-variables.md / scope.tsv give the keyword table as 0x4bbb44; it is
  0x4bbb48 `{code, name}`.
- 0x4b8db0 is `_stricmp` in save-and-load-pages.md and "strcmp" in
  variable-callbacks.md.
- uil-format.md: 120 headers are `TEXTBOX_C`, matched by the TEXTBOX
  prefix (align 2); not mentioned. scope.tsv LoadValueBar has 11 fixed
  lines, not 10.
- list-box.md / list-box-draw.md / cuiobject-base.md: one field under two
  names (+0x808, +0x814, +0x779); the "constructor at" addresses of types
  5, 8, 9 in cuiobject-base.md are call sites.
- special-and-init-commands.md: GetValue*Init uses the GetVarPtr* result
  without a NULL test (an unknown name would be dereferenced); not marked.

## The table

| Address | Function | Spec page | Port | Status | Notes |
|---|---|---|---|---|---|
| 0x00413d80 | `CreateGlobe_413d80` | globe.md | globe.c globe_open, globe_paint | EXACT | owners/flags/offered regions; out-of-range region numbers skipped (original writes out of bounds); CD hook N/A |
| 0x00414430 | `DestroyGlobe_414430` | globe.md | globe.c globe_close | EXACT | cursor reset to 0 |
| 0x00414490 | `StampSettledRegions_414490` | globe.md | globe.c draw_dunemap_layer | EXACT | redrawn every frame, same image |
| 0x00414520 | `DrawGlobe_414520` | globe.md | globe.c | PARTIAL-open | mouse not offset by g_50c580/g_50c584 (unchecked) |
| 0x004147d0 | `NextRevealRegion_4147d0` | globe.md | globe.c | EXACT | speech wait without blocking (recorded); gSoundEnabled gate not modelled |
| 0x00414ad0 | `AnimateGlobe_414ad0` | globe.md | globe.c | PARTIAL-open | empty reveal ends at once (recorded, out of bounds read) |
| 0x00414e50 | `BlendImages16_414e50` | globe.md | globe.c | PARTIAL-open | no 5:6:5 branch |
| 0x00415030 | `GlobeClick_415030` | globe.md | globe.c | PARTIAL-open | jumps to the film page with the stem instead of LoadMission |
| 0x00415140 | `GlobeHitTest_415140` | globe.md | globe.c | PARTIAL-open | ray cast vs PtInRegion (recorded) |
| 0x00415200 | `GlobePrevMission_415200` | globe.md | menu_commands.c run_command | FIXED | navigates only above mission 1 |
| 0x00415230 | `GlobeNextMission_415230` | globe.md | menu_commands.c run_command | FIXED | navigates only below mission 9 |
| 0x0041db10 | `CInterface_ctor_41db10` | interface-constructor.md | menu.c menu_open, post_process_page | PARTIAL-open | LOADMISSION->HOUSESELECTION fixed; PRECAP/RECAP keep the alias name; an unknown page is refused (original: row 0); Practice button (ADR 0004) |
| 0x0041f170 | `CInterface_dtor_41f170` | interface-page.md | menu.c destroy_page | FIXED | NONAME refill, leaving transition |
| 0x0041f5b0 | `CInterface_OnLButtonDblClk_41f5b0` | interface-page.md | - | MISSING-open | lists get OnMouseDown(dbl=1); double-click commands network only |
| 0x0041f600 | `CInterface_OnRButtonDblClk_41f600` | interface-page.md | - | MISSING-open | lists OnMouseDown(dbl=0) |
| 0x0041f650 | `CInterface_OnMouseMove_41f650` | interface-page.md | menu.c menu_update | PARTIAL-open | hover and drag per frame |
| 0x0041f730 | `CInterface_OnLButtonUp_41f730` | interface-page.md | menu.c mouse_up | DIFFERENT-open | original releases every pressed button; port returns after the first |
| 0x0041f970 | `CInterface_OnLButtonDown_41f970` | interface-page.md | menu.c mouse_down | DIFFERENT-open | original handles every class under the pointer; port stops at first; disabled buttons pressed in original |
| 0x0041fc20 | `CInterface_OnRButtonUp_41fc20` | interface-page.md | - | MISSING-open | lists under the pointer deselect |
| 0x0041fc90 | `CInterface_AddBackground_41fc90` | interface-page.md | menu.c menu_open, menu_set_background | PARTIAL-open | bounds 0..w-1/h-1; NONE strncmp 4 |
| 0x0041fe10 | `CInterface_AddButton_41fe10` | interface-page.md | menu.c build_widget | EXACT | no 0x50 slot limit (original fatal) |
| 0x0041ff30 | `CInterface_AddToggleButton_41ff30` | interface-page.md | menu.c build_widget | PARTIAL-open | second text id |
| 0x00420060 | `CInterface_AddGroupBox_420060` | interface-page.md | menu.c build_widget, menu_add_group_box | EXACT |  |
| 0x00420160 | `CInterface_AddListBox_420160` | interface-page.md | menu.c build_widget | EXACT |  |
| 0x004202b0 | `CInterface_AddCheckBox_4202b0` | interface-page.md | menu.c build_widget | EXACT |  |
| 0x004203c0 | `CInterface_AddMultiStateBox_4203c0` | interface-page.md | menu.c build_widget | EXACT | count clamped to 10 (original overflows, recorded) |
| 0x004204c0 | `CInterface_AddEditBox_4204c0` | interface-page.md | menu.c build_widget, menu_add_edit_box | EXACT |  |
| 0x004205d0 | `CInterface_AddTextBox_4205d0` | interface-page.md | menu.c build_widget, menu_add_text_box, wrap_text | DIFFERENT-open | original splits at load into boxes at y+n*h; port wraps at draw |
| 0x00420c00 | `CInterface_AddValueBar_420c00` | interface-page.md | menu.c build_widget | PARTIAL-open | value clamp |
| 0x00420d40 | `CInterface_AddAnimations_420d40` | interface-page.md | menu.c menu_add_animation | EXACT |  |
| 0x00420e40 | `CInterface_AddMovie_420e40` | interface-page.md | menu.c build_widget | EXACT |  |
| 0x00420f30 | `CInterface_RemoveObject_420f30` | interface-page.md | menu.c remove_widget | EXACT | compacts the array |
| 0x00421210 | `CInterface_LoadInterface_421210` | interface-page.md | ui_script.c, menu.c menu_open | PARTIAL-open | last-char 'l' rule; comment stripping |
| 0x004216c0 | `CInterface_LoadBackground_4216c0` | interface-page.md | ui_script.c, menu.c | EXACT |  |
| 0x004217a0 | `LoadButton_4217a0` | uil-record-readers.md | menu.c build_widget | EXACT |  |
| 0x00421c40 | `LoadToggleButton_421c40` | uil-record-readers.md | menu.c build_widget | PARTIAL-open | second text dropped |
| 0x00422130 | `LoadGroupBox_422130` | uil-record-readers.md | menu.c build_widget | EXACT |  |
| 0x004223f0 | `LoadListBox_4223f0` | uil-record-readers.md | menu.c build_widget | EXACT |  |
| 0x00422a30 | `LoadCheckBox_422a30` | uil-record-readers.md | menu.c build_widget | EXACT |  |
| 0x00422d80 | `LoadMultiStateBox_422d80` | uil-record-readers.md | menu.c build_widget | EXACT |  |
| 0x004231b0 | `LoadEditBox_4231b0` | uil-record-readers.md | menu.c build_widget | PARTIAL-open | GAMEMESSAGE/PAGE_INGAME rule (network) |
| 0x004235a0 | `LoadTextBox_4235a0` | uil-record-readers.md | menu.c build_widget | PARTIAL-open | playerName/username width rule (network) |
| 0x004239e0 | `LoadValueBar_4239e0` | uil-record-readers.md | menu.c build_widget | EXACT |  |
| 0x00423ec0 | `LoadAnimation_423ec0` | uil-record-readers.md | menu.c build_widget | EXACT |  |
| 0x004240f0 | `LoadMovie_4240f0` | uil-record-readers.md | menu.c build_widget, movie_stem | PARTIAL-open | side letter at play time |
| 0x004243a0 | `CUIObject_AddCommand_4243a0` | command-parser.md | menu_commands.c menu_command_parse, menu.c attach_commands | FIXED | 229 names, init flags, space/tab words; the leading-blank line filter and the fatal 11th command remain (open) |
| 0x00424630 | `CInterface_Draw_424630` | interface-input.md | menu.c draw_page | PARTIAL-open | full redraw every frame |
| 0x00424b30 | `CInterface_InvalidateAll_424b30` | interface-input.md | - | N/A-in-port | full redraw each frame |
| 0x00424c50 | `CInterface_OnChar_424c50` | interface-input.md | menu.c key_escape, key_return, key_text | EXACT |  |
| 0x00424ed0 | `CInterface_OnKeyDown_424ed0` | interface-input.md | menu.c key_text, edit_cycle_focus | PARTIAL-open | key auto-repeat lost |
| 0x00425150 | `CInterface_IsUncovered_425150` | interface-input.md | - | MISSING-open | lower-page animations always advance |
| 0x00425230 | `CInterface_EnableAll_425230` | interface-input.md | menu.c page_uncovered | MISSING->ADDED |  |
| 0x00425380 | `CreateCredits_425380` | credits.md | credits_page.c | EXACT |  |
| 0x004255d0 | `FreeCredits_4255d0` | credits.md | credits_page.c | EXACT |  |
| 0x00425630 | `UpdateCredits_425630` | credits.md | credits_page.c | EXACT | 5:5:5 blend only |
| 0x004258f0 | `CreateScoreMP_4258f0` | score.md | score.c | EXACT |  |
| 0x00425930 | `CreateScore_425930` | score.md | score.c | FIXED | enemy record of the mission just played |
| 0x00425d70 | `FreeScore_425d70` | score.md | score.c | EXACT |  |
| 0x00425dc0 | `BuildScoreMP_425dc0` | score.md | score.c | FIXED | only the title underlined; other notes in KNOWN-DIFFERENCES |
| 0x00426d80 | `ComputeScore_426d80` | score.md | score.c score_targets | FIXED | unsigned; zero sums give 0 to both |
| 0x00426f90 | `UpdateScore_426f90` | score.md | score.c | EXACT |  |
| 0x00426ff0 | `LoadHighScores_426ff0` | high-scores.md | score.c high_scores_load | FIXED | house 3 defaults, short file |
| 0x004270e0 | `SaveHighScores_4270e0` | high-scores.md | score.c | EXACT | failed open silent (original fatal) |
| 0x00427140 | `ScoreTally_427140` | score.md | score.c count_step | FIXED | no pause after the spice phase; multiplier <= 0 falls back to 1 (open) |
| 0x00427c70 | `FinishScoreCount_427c70` | high-score-page.md | score.c finish_count | DIFFERENT-kept | instant finish; the original busy-waits two seconds per pause (awaiting decision, recorded) |
| 0x00427d10 | `RankFromScore_427d10` | high-score-page.md | score.c | EXACT |  |
| 0x00427da0 | `BuildHighScorePage_427da0` | high-score-page.md | score.c | EXACT |  |
| 0x004292d0 | `FindTextBox_4292d0` | high-score-page.md | menu.c menu_find_widget | PARTIAL-open | any widget type |
| 0x00429350 | `FindAnimation_429350` | high-score-page.md | menu.c menu_remove_widget | PARTIAL-open | any widget type |
| 0x004293d0 | `ComputeLadderScores_4293d0` | high-score-page.md | - | N/A-in-port | internet ladder |
| 0x0042a460 | `MenuState_42a460` | menu-loop-and-startup.md | main.c | PARTIAL-open | LOADING not held until its transition ends; LANGUAGE/online paths absent |
| 0x00434240 | `QueueCloseAllPages_434240` | menu-loop-and-startup.md | menu_commands.c run_command | FIXED | gRestartGame 1 and QuitMenu queued over any pending command |
| 0x004438a0 | `SetLimitedModelPct` | page-name-test-and-game-speed.md | menu_variables.c, main.c | EXACT | clamp and compare; the order is raised by the application |
| 0x00459610 | `sub_459610` | menu-loop-and-startup.md | menu.c menu_set_input_enabled | EXACT |  |
| 0x00459640 | `sub_459640` | menu-loop-and-startup.md | menu.c menu_input_allowed | EXACT |  |
| 0x00459660 | `CUIManager_ctor_459660` | menu-loop-and-startup.md | menu.c menu_init, main.c | PARTIAL-open | cfg wait and network probe N/A |
| 0x00459b00 | `CUIManager_dtor_459b00` | menu-loop-and-startup.md | menu.c menu_free, main.c | PARTIAL-open | config written at exit |
| 0x00459d30 | `CreateBackImages_459d30` | menu-loop-and-startup.md | menu_transition.c | EXACT | lazy |
| 0x00459d90 | `FreeBackImages_459d90` | menu-loop-and-startup.md | - | PARTIAL-open | same effect |
| 0x00459dd0 | `ShowOnlyPage_459dd0` | ui-manager.md | main.c start-up/loading code | PARTIAL-open | role split across start-up, loading and enter-loop code |
| 0x00459e00 | `SetCurrentPage_459e00` | ui-manager.md | menu.c arm_transition, menu_transition.c | EXACT |  |
| 0x00459e80 | `FindPage_459e80` | ui-manager.md | menu.c menu_find_page | EXACT | highest slot wins |
| 0x00459f00 | `SetPageOpen_459f00` | ui-manager.md | main.c | PARTIAL-open | no GAMEMESSAGE/PAGE_INGAME exception (unused pages) |
| 0x00459fc0 | `OnLButtonDblClk_459fc0` | ui-manager.md | - | MISSING-open | page handler not checked |
| 0x00459fe0 | `OnRButtonDblClk_459fe0` | ui-manager.md | - | MISSING-open | page handler not checked |
| 0x0045a000 | `OnMouseMove_45a000` | ui-manager.md | menu.c menu_update (hover) | PARTIAL-open | tooltip part of online pages N/A |
| 0x0045a370 | `OnLButtonUp_45a370` | ui-manager.md | menu.c mouse_events | FIXED | QuitMenu replaces a queued command after a press beside an in-game page |
| 0x0045a440 | `OnLButtonDown_45a440` | ui-manager.md | menu.c mouse_events | FIXED | flag only for the four in-game pages |
| 0x0045a4f0 | `OnRButtonUp_45a4f0` | ui-manager.md | menu.c mouse_events | FIXED | clears the flag; the page's right release is open (CInterface 0x41fc20) |
| 0x0045a520 | `OnChar_45a520` | ui-manager.md | menu.c key_text | PARTIAL-open |  |
| 0x0045a540 | `OnKeyDown_45a540` | ui-manager.md | menu.c menu_update | PARTIAL-open |  |
| 0x0045a560 | `UpdatePages_45a560` | ui-manager.md | menu.c menu_update | PARTIAL-open | eye/logo on the current page and the uncovered refresh fixed; full redraw model |
| 0x0045a8a0 | `BeginPageTransition_45a8a0` | ui-manager.md | menu.c capture_transition, menu_transition.c | EXACT |  |
| 0x0045a9e0 | `StepPageTransition_45a9e0` | ui-manager.md | menu_transition.c | EXACT |  |
| 0x0045acc0 | `CrossFade16_45acc0` | ui-manager.md | menu_transition.c | EXACT | 5:5:5 only |
| 0x0045af20 | `FadeOutStep16_45af20` | ui-manager.md | menu_transition.c | EXACT |  |
| 0x0045b090 | `FadeInStep16_45b090` | ui-manager.md | menu_transition.c | EXACT |  |
| 0x0045b260 | `CloseAllPages_45b260` | ui-manager.md | menu.c menu_close_all | FIXED | bottom slot first |
| 0x0045b2a0 | `ClosePage_45b2a0` | ui-manager.md | menu.c menu_close_top, page_uncovered | FIXED | timers, EnableAll, refresh mark (music in main.c); the IPXLOBBY refresh is network |
| 0x0045b470 | `CloseTopPageOrQuit_45b470` | ui-manager.md | menu.c process_navigation | FIXED | only in the menus; gGameState 5 when empty |
| 0x0045b650 | `OpenPage_45b650` | ui-manager.md | menu.c menu_open, current_page_music | FIXED | eye and logo timers; the music follows the top page in main.c; the MVE CD check and the lobby colour set-up are N/A |
| 0x0045b940 | `QueueNavigationIfIdle_45b940` | ui-manager.md | menu.c menu_navigate_if_idle | MISSING->ADDED |  |
| 0x0045b9b0 | `QueueNavigation_45b9b0` | ui-manager.md | menu.c menu_navigate | FIXED | a NULL second name keeps the earlier one |
| 0x0045ba20 | `ProcessMenuCommand_45ba20` | navigation.md | menu.c process_navigation, quit_and_jump | FIXED | JumpToMenu rules, LOBBY_SCREEN, BackTo, RemoveMenu; GoBackMenu above 255 not reproduced (hang) |
| 0x0045c390 | `jump` | navigation.md | - | N/A-in-port | not code |
| 0x0045c3c0 | `UnCheck_45c3c0` | widget-commands.md | menu_commands.c run_command | FIXED | check boxes only (FindCheckBox) |
| 0x0045c3f0 | `AddStringInListFromEdit_45c3f0` | widget-commands.md | - | N/A-in-port | ModJoin.uil only (modem) |
| 0x0045c460 | `AddStringInListFromButton_45c460` | widget-commands.md | - | N/A-in-port | no shipped page uses it (AddStringInList only in ModJoin.uil) |
| 0x0045c620 | `RemoveStringInList_45c620` | widget-commands.md | menu_commands.c run_command | MISSING->ADDED | every list of the name loses its selected row (DelEntry) |
| 0x0045c6b0 | `SetStringInTextBox_45c6b0` | widget-commands.md | menu_commands.c run_command | FIXED | text boxes only; FindTextId with 0 for none; no string variables |
| 0x0045c770 | `SetIfOn_45c770` | widget-commands.md | menu_commands.c run_command | MISSING->ADDED | toggle on: 16-bit store into an S2 variable without the callback |
| 0x0045c7e0 | `SetIfOff_45c7e0` | widget-commands.md | menu_commands.c run_command | MISSING->ADDED | toggle off: the same |
| 0x0045c850 | `SetOnIf_45c850` | widget-commands.md | menu_commands.c menu_command_immediate | MISSING->ADDED | init flag; S2 compare |
| 0x0045c8f0 | `SetOffIf_45c8f0` | widget-commands.md | menu_commands.c menu_command_immediate | MISSING->ADDED | init flag; S2 compare |
| 0x0045c990 | `ResetDDraw_45c990` | widget-commands.md | - | N/A-in-port | DirectDraw reset; the port's menus are always 16-bit (ADR 0004) |
| 0x0045ca40 | `SetAnimationState_45ca40` | widget-commands.md | menu_commands.c run_command | FIXED | GetEnumConstant then SetMode with StartMode |
| 0x0045ca80 | `ListBoxDoubleClick_45ca80` | widget-commands.md | - | N/A-in-port | double-click commands are network only |
| 0x0045cae0 | `ListBoxAlterHandicap_45cae0` | widget-commands.md | - | N/A-in-port | network |
| 0x0045cb30 | `ParseEndCommands_45cb30` | widget-commands.md | menu_commands.c menu_command_parse_end | FIXED | class slot order, no animations or movies; the prologue runs (toggles flip) |
| 0x0045ccd0 | `RefreshPageValues_45ccd0` | widget-commands.md | menu_commands.c menu_command_refresh_page | FIXED | list boxes only for 0, every class in slot order for 1; run for an uncovered page and after SetCurrentRow; other call sites (page open in the port) see notes |
| 0x0045ce60 | `UICheckSaveGame_45ce60` | save-and-load-pages.md | menu_commands.c ui_check_save_game | FIXED | description taken or row chosen asks to overwrite |
| 0x0045cf90 | `UISaveGame_45cf90` | save-and-load-pages.md | menu_commands.c ui_save_game, main.c save_to_slot | FIXED | slot rule, shifts, house voice; the free-space test and the menu-time header-only save remain (KNOWN-DIFFERENCES) |
| 0x0045d8b0 | `UILoadGame_45d8b0` | save-and-load-pages.md | menu_commands.c ui_load_game | PARTIAL-open | full saves only (restart points not made by the port); QuitMenu if idle and the in-mission voice fixed |
| 0x0045db60 | `GetGameSaves_45db60` | save-and-load-pages.md | menu_commands.c fill_save_list | DIFFERENT-open | reads the port's cached slots (10), not a file scan per gGameType (S/P files) |
| 0x0045dcc0 | `ParseEditBox_45dcc0` | widget-commands.md | menu_commands.c run_command | FIXED | runs only with text or on the SAVE page |
| 0x0045dd70 | `CopyToEditBox_45dd70` | widget-commands.md | menu_commands.c menu_command_value_changed | FIXED | CLEAR mode and focus; separator forms are modem pages |
| 0x0045e0b0 | `CopyUserToEditBoxes_45e0b0` | widget-commands.md | - | N/A-in-port | INetLog.uil (online) |
| 0x0045e220 | `DeleteGame_45e220` | save-and-load-pages.md | menu_commands.c delete_game | FIXED | page below the top; always BackMenu (before: nothing deleted) |
| 0x0045e440 | `LoadSavedGame_45e440` | save-and-load-pages.md | - | EXACT | empty in the original |
| 0x0045e450 | `PlayUISample_45e450` | menu-music.md | main.c, audio.c | PARTIAL-open |  |
| 0x0045e5d0 | `StopCDTrack_45e5d0` | menu-music.md | menu_commands.c | EXACT |  |
| 0x0045e610 | `PlayCDTrack_45e610` | menu-music.md | menu_commands.c run_command | DIFFERENT-kept | plays the row's own file; the original plays the n-th .aud (row/file mismatch quirk, awaiting decision) |
| 0x0045e6f0 | `GetCDTracks_45e6f0` | menu-music.md | menu_commands.c fill_track_list | DIFFERENT-kept | sorted by name (FindFirstFile order on NTFS, ADR 0004) |
| 0x0045e8d0 | `GetMusicFileName_45e8d0` | menu-music.md | menu_commands.c fill_track_list | DIFFERENT-kept | as PlayCDTrack |
| 0x0045ea50 | `GetToggleStatus_45ea50` | widget-commands.md | menu_commands.c menu_command_immediate | FIXED | init flag; OFF/ON flip rule |
| 0x0045eb70 | `ResetToggleButton_45eb70` | widget-commands.md | menu_commands.c run_command | FIXED | gRepeatTrack cleared per matching toggle |
| 0x0045ec10 | `LoadGfxIfValueU1Is_45ec10` | widget-commands.md | menu_commands.c menu_command_immediate | FIXED | group boxes only, U1 table; picture size not taken (SetfBackImageName) |
| 0x0045ef70 | `LoadTextInformation` | ui-table-loaders-text-form.md | - | N/A-in-port | dead text path |
| 0x00460350 | `LoadUserNames` | online-and-modem-list-actions.md | - | N/A-in-port | INetLog.uil only |
| 0x00460d60 | `DeleteEntryAction` | online-and-modem-list-actions.md | - | N/A-in-port | ModJoin.uil only |
| 0x00460d90 | `ReadConfigFile` | config-file.md | config.c | PARTIAL-open | short field dropped whole; strings forced NUL |
| 0x00461110 | `WriteConfigFile` | config-file.md | config.c | EXACT |  |
| 0x004612e0 | `ReloadPageGraphics` | ui-manager-accessors.md | - | N/A-in-port | DirectDraw reset; menus always 16-bit |
| 0x00461630 | `FindButton` | ui-manager-accessors.md | menu.c menu_find_widget | PARTIAL-open | one untyped list |
| 0x004616c0 | `FindGroupBox` | ui-manager-accessors.md | menu.c menu_find_widget | PARTIAL-open |  |
| 0x00461760 | `FindListBox` | ui-manager-accessors.md | menu.c menu_find_widget | PARTIAL-open |  |
| 0x00461800 | `FindCheckBox` | ui-manager-accessors.md | menu.c menu_find_widget | PARTIAL-open |  |
| 0x004618a0 | `FindEditBox` | ui-manager-accessors.md | menu.c menu_find_widget | PARTIAL-open |  |
| 0x00461940 | `FindTextBox` | ui-manager-accessors.md | menu.c menu_find_widget | PARTIAL-open |  |
| 0x004619e0 | `FindValueBar` | ui-manager-accessors.md | menu.c menu_find_widget | PARTIAL-open |  |
| 0x00461a80 | `FindAnimation` | ui-manager-accessors.md | menu.c play_once | PARTIAL-open |  |
| 0x00461b20 | `RemoveFromCurrentPage` | ui-manager-accessors.md | menu.c menu_remove_widget | PARTIAL-open |  |
| 0x00461b40 | `CUIManager_SetNetworkType_461b40` | ui-manager-network-type-and-maps.md | - | N/A-in-port | network |
| 0x00461c84 | `not` | ui-manager-network-type-and-maps.md | - | N/A-in-port | not code |
| 0x00461e80 | `BreakFromLobby_461e80` | ui-manager-network-type-and-maps.md | - | N/A-in-port | network |
| 0x00461ef0 | `BreakFromSession_461ef0` | ui-manager-network-type-and-maps.md | - | N/A-in-port | network |
| 0x00461fc0 | `StartGame_461fc0` | ui-manager-network-type-and-maps.md | menu_commands.c run_command | FIXED | skirmish only; an empty map starts nothing (recorded) |
| 0x004623f0 | `sub_4623f0` | ui-manager-network-type-and-maps.md | - | N/A-in-port | network |
| 0x00462460 | `sub_462460` | ui-manager-network-type-and-maps.md | - | N/A-in-port | network |
| 0x00462520 | `sub_462520` | ui-manager-network-type-and-maps.md | - | N/A-in-port | network |
| 0x00462590 | `GetMapList_462590` | ui-manager-network-type-and-maps.md | menu_commands.c fill_map_list | FIXED | text-table order, white, selection or SetNetMap(first), scroll; thumb geometry follows the draw |
| 0x00462d90 | `sub_462d90` | ui-manager-network-type-and-maps.md | menu.c list thumb | DIFFERENT-open |  |
| 0x00463690 | `ReEnterLobby_463690` | ui-manager-network-type-and-maps.md | - | N/A-in-port | network |
| 0x00463d00 | `SendInGameMsgTo_463d00` | ui-manager-network-type-and-maps.md | - | N/A-in-port | network |
| 0x004653c0 | `RefreshChatList_4653c0` | ui-refresh-value-commands.md | - | N/A-in-port | network chat |
| 0x00465440 | `RefreshValueS1_465440` | ui-refresh-value-commands.md | menu_commands.c refresh_value | FIXED | typed read, unsigned clamps incl. page limits |
| 0x00465510 | `RefreshValueS2_465510` | ui-refresh-value-commands.md | menu_commands.c refresh_value | FIXED |  |
| 0x004655e0 | `RefreshValueS4_4655e0` | ui-refresh-value-commands.md | menu_commands.c refresh_value | FIXED |  |
| 0x004656b0 | `RefreshValueU1_4656b0` | ui-refresh-value-commands.md | menu_commands.c refresh_value | FIXED | multi-state box state; the fatal out-of-range error is not reproduced (state left) |
| 0x00465800 | `RefreshValueU2_465800` | variable-commands.md | menu_commands.c refresh_value | FIXED |  |
| 0x004658e0 | `RefreshValueU4_4658e0` | variable-commands.md | menu_commands.c refresh_value | FIXED |  |
| 0x004659b0 | `RefreshValueBF_4659b0` | variable-commands.md | menu_commands.c refresh_value | FIXED | check box and toggle |
| 0x00465a40 | `SetValueS1AtEnd_465a40` | variable-commands.md | menu_commands.c run_at_end | FIXED | list low byte, bar value, checked box atoi(arg2) |
| 0x00465ac0 | `SetValueS2AtEnd_465ac0` | variable-commands.md | menu_commands.c run_at_end | FIXED |  |
| 0x00465b40 | `SetValueS4AtEnd_465b40` | variable-commands.md | menu_commands.c run_at_end | FIXED |  |
| 0x00465bc0 | `SetValueU1AtEnd_465bc0` | variable-commands.md | menu_commands.c run_at_end | FIXED |  |
| 0x00465c40 | `SetValueU2AtEnd_465c40` | variable-commands.md | menu_commands.c run_at_end | FIXED |  |
| 0x00465cc0 | `SetValueU4AtEnd_465cc0` | variable-commands.md | menu_commands.c run_at_end | FIXED |  |
| 0x00465d40 | `SetValueBFAtEnd_465d40` | variable-commands.md | menu_commands.c run_at_end | FIXED | check boxes only |
| 0x00465dd0 | `SetStringAtEnd_465dd0` | variable-commands.md | menu_commands.c run_at_end | FIXED | edit boxes only |
| 0x00465e60 | `SetValueS1To_465e60` | variable-commands.md | menu_commands.c set_value_to | FIXED | atol, kind table only, width cut, callback |
| 0x00465ef0 | `SetValueS2To_465ef0` | variable-commands.md | menu_commands.c set_value_to | FIXED |  |
| 0x00465f80 | `SetValueS4To_465f80` | variable-commands.md | menu_commands.c set_value_to | FIXED |  |
| 0x00466010 | `SetValueU1To_466010` | variable-commands.md | menu_commands.c set_value_to | FIXED |  |
| 0x004660a0 | `SetValueU2To_4660a0` | variable-commands.md | menu_commands.c set_value_to | FIXED |  |
| 0x00466130 | `SetValueU4To_466130` | variable-commands.md | menu_commands.c set_value_to | FIXED |  |
| 0x004661c0 | `SetValueBFTo_4661c0` | variable-commands.md | menu_commands.c set_flag_to | FIXED | TRUE/FALSE/TOGGLE, other words nothing; callbacks (crates text) |
| 0x00466320 | `SetValueECTo_466320` | variable-commands.md | menu_commands.c set_enum_to | FIXED | U4 only, stored without the callback; unknown constant nothing |
| 0x004663d0 | `SetStringTo_4663d0` | variable-commands.md | menu_commands.c set_string_to | FIXED |  |
| 0x00466460 | `SetFromUIValueS1To_466460` | variable-commands.md | menu_commands.c set_from_ui_value | FIXED | callback gets the selection with only its low byte decremented |
| 0x00466520 | `SetFromUIValueS2To_466520` | variable-commands.md | menu_commands.c set_from_ui_value | FIXED |  |
| 0x004665e0 | `SetFromUIValueS4To_4665e0` | variable-commands.md | menu_commands.c set_from_ui_value | FIXED |  |
| 0x004666a0 | `SetFromUIValueU1To_4666a0` | variable-commands.md | menu_commands.c set_from_ui_value | FIXED | plus multi-state boxes; gNetWorms callback refreshes the worms text |
| 0x00466780 | `SetFromUIValueU2To_466780` | variable-commands.md | menu_commands.c set_from_ui_value | FIXED |  |
| 0x00466840 | `SetFromUIValueU4To_466840` | variable-commands.md | menu_commands.c set_from_ui_value | FIXED | quirk kept: U1 names select the U4 entry of the same index |
| 0x00466910 | `SetFromUIBFValueTo_466910` | variable-commands.md | menu_commands.c set_flag_from_ui | FIXED | check box or toggle |
| 0x004669d0 | `SetFromUIECValueTo_4669d0` | variable-commands.md | menu_commands.c run_command | FIXED | empty |
| 0x004669e0 | `SetFromUIStringTo_4669e0` | variable-commands.md | menu_commands.c set_string_from_ui | FIXED | list row or edit text |
| 0x00466ad0 | `SetValueS1SpecialFrom_466ad0` | variable-commands.md | menu_commands.c set_value_from | FIXED |  |
| 0x00466b90 | `SetValueS1Special_466b90` | variable-commands.md | menu_commands.c menu_command_value_changed | FIXED |  |
| 0x00466c10 | `SetValueS2SpecialFrom_466c10` | variable-commands.md | menu_commands.c set_value_from | FIXED |  |
| 0x00466ce0 | `SetValueS2Special_466ce0` | variable-commands.md | menu_commands.c menu_command_value_changed | FIXED |  |
| 0x00466d60 | `SetValueS4SpecialFrom_466d60` | variable-commands.md | menu_commands.c set_value_from | FIXED |  |
| 0x00466e20 | `SetValueS4Special_466e20` | variable-commands.md | menu_commands.c menu_command_value_changed | FIXED |  |
| 0x00466ea0 | `SetValueU1SpecialFrom_466ea0` | variable-commands.md | menu_commands.c set_value_from | FIXED |  |
| 0x00466f60 | `SetValueU1Special_466f60` | variable-commands.md | menu_commands.c menu_command_value_changed | FIXED | callbacks run (unit count, tech level, opponents) |
| 0x00466fe0 | `SetValueU2SpecialFrom_466fe0` | variable-commands.md | menu_commands.c set_value_from | FIXED |  |
| 0x004670b0 | `SetValueU2Special_4670b0` | variable-commands.md | menu_commands.c menu_command_value_changed | FIXED | gLimitedModelPct callback (100 at most) |
| 0x00467130 | `SetValueU4SpecialFrom_467130` | variable-commands.md | menu_commands.c set_u4_from | FIXED | quirk kept: the source loop runs on into the string table |
| 0x004671f0 | `SetValueU4Special_4671f0` | variable-commands.md | menu_commands.c menu_command_value_changed | FIXED |  |
| 0x00467270 | `SetValueBFSpecialFrom_467270` | variable-commands.md | menu_commands.c set_value_from | MISSING->ADDED | also SetValueECSpecialFrom (quirk) |
| 0x00467330 | `SetValueBFSpecial_467330` | variable-commands.md | menu_commands.c set_flag_to | MISSING->ADDED | also SetValueECSpecial (quirk) |
| 0x00467490 | `SetStringSpecial_467490` | variable-commands.md | menu_commands.c set_string_to | MISSING->ADDED |  |
| 0x00467520 | `SetStringSpecialFrom_467520` | variable-commands.md | menu_commands.c set_string_from | MISSING->ADDED |  |
| 0x00467620 | `GetValueS1_467620` | variable-commands.md | menu_commands.c get_max_init | FIXED | 0 for an unknown name; the debug message is not printed |
| 0x004676e0 | `GetValueS2_4676e0` | variable-commands.md | menu_commands.c get_max_init | FIXED |  |
| 0x004677a0 | `GetValueS4_4677a0` | variable-commands.md | menu_commands.c get_max_init | FIXED |  |
| 0x00467860 | `GetValueU1_467860` | variable-commands.md | menu_commands.c get_max_init | FIXED |  |
| 0x00467920 | `GetValueU2_467920` | variable-commands.md | menu_commands.c get_max_init | FIXED |  |
| 0x004679e0 | `GetValueU4_4679e0` | variable-commands.md | menu_commands.c get_max_init | FIXED |  |
| 0x00467aa0 | `GetEnumValue_467aa0` | variable-commands.md | menu_variables.c menu_enum_find | FIXED | 24 names; unknown 0 |
| 0x00467b50 | `GetString_467b50` | variable-commands.md | menu_variables.c menu_variable_read_string | FIXED | string table only |
| 0x00467c10 | `CheckIfValueS1_467c10` | variable-commands.md | menu_commands.c check_if_value | FIXED | check boxes only (sets checked); other widgets answer false and end the list |
| 0x00467cf0 | `CheckIfValueS2_467cf0` | variable-commands.md | menu_commands.c check_if_value | FIXED |  |
| 0x00467dd0 | `CheckIfValueS4_467dd0` | variable-commands.md | menu_commands.c check_if_value | FIXED |  |
| 0x00467eb0 | `CheckIfValueU1_467eb0` | variable-commands.md | menu_commands.c check_if_value | FIXED | multi-state boxes take the variable; fatal out-of-range not reproduced |
| 0x00468070 | `CheckIfValueU2_468070` | variable-commands.md | menu_commands.c check_if_value | FIXED |  |
| 0x00468150 | `CheckIfValueU4_468150` | variable-commands.md | menu_commands.c check_if_value | FIXED |  |
| 0x00468230 | `CheckIfValueBF_468230` | variable-commands.md | menu_commands.c check_if_flag | FIXED | TRUE/FALSE only |
| 0x004683d0 | `CheckIfValueEC_4683d0` | variable-commands.md | menu_commands.c check_if_enum | FIXED |  |
| 0x00468500 | `GetStringIfValueS1Init` | ui-variables.md | menu_commands.c string_if_value | FIXED | edit box: string variable; text box: text id |
| 0x00468640 | `GetStringIfValueS2Init` | ui-variables.md | menu_commands.c string_if_value | FIXED |  |
| 0x00468780 | `GetStringIfValueS4Init` | ui-variables.md | menu_commands.c string_if_value | FIXED |  |
| 0x004688c0 | `GetStringIfValueU1Init` | ui-variables.md | menu_commands.c string_if_value | FIXED |  |
| 0x00468a00 | `GetStringIfValueU2Init` | ui-variables.md | menu_commands.c string_if_value | FIXED |  |
| 0x00468b40 | `GetStringIfValueU4Init` | ui-variables.md | menu_commands.c string_if_value | FIXED |  |
| 0x00468c80 | `GetStringIfValueBFInit` | ui-variables.md | menu_commands.c string_if_value | FIXED |  |
| 0x00468dc0 | `GetStringIfValueECInit` | ui-variables.md | menu_commands.c string_if_value | FIXED |  |
| 0x00468f50 | `SetLanguageTo` | ui-manager-services.md | menu_commands.c run_command | DIFFERENT-kept | request ignored by the application; the original reloads text.uii, fatal with retail data (awaiting decision) |
| 0x00469160 | `ConnectToWWChat` | ui-manager-services.md | - | N/A-in-port | network |
| 0x004691a0 | `JumpIfSelected` | ui-manager-services.md | menu_commands.c | EXACT |  |
| 0x004691e0 | `EnterText` | ui-variables.md | menu_commands.c enter_text | FIXED | list rows, string variable (ZERO), check box caption; unknown variable shows "" (original copies from address 0) |
| 0x004694e0 | `LoadUIIcons` | ui-manager-services.md | - | MISSING-open | network list icons; hand cursors not checked |
| 0x00469820 | `FreeUIIcons` | ui-manager-services.md | - | MISSING-open |  |
| 0x00469870 | `NextMusicTrack` | ui-manager-services.md | main.c, audio.c | EXACT |  |
| 0x004698a0 | `PickMusicTrack` | ui-manager-services.md | audio.c | PARTIAL-open | sorted names; guard against endless loop |
| 0x00469b10 | `TrackForHouse` | ui-manager-services.md | audio.c | EXACT |  |
| 0x0046a100 | `LoadBinaryUIData` | uib-tables.md | game_data.c, uib.c | EXACT |  |
| 0x0046a9d0 | `ReadBinaryString` | uib-tables.md | ui_script.c, uib.c | EXACT |  |
| 0x0046aa40 | `ResetMissionIfNoCD` | ui-manager-services.md | - | N/A-in-port | CD |
| 0x0046aa70 | `CheckCDForGame` | ui-manager-services.md | - | N/A-in-port | CD |
| 0x0046aba0 | `CUIObject_ctor` | cuiobject-base.md | menu.c build_widget | PARTIAL-open | redraw flags stored but unused (full redraw every frame) |
| 0x0046ac40 | `CUIObject_dtor` | cuiobject-base.md | menu.c free_page | EXACT |  |
| 0x0046ac50 | `sub_46ac50` | cuiobject-base.md | menu.c list_row_height | FIXED | font 0's height (the font argument is not read, quirk kept) |
| 0x0046ac70 | `RunCommands_46ac70` | run-commands.md | menu_commands.c menu_run_commands, run_command, run_at_end | FIXED | prologue in both passes, fall-throughs, case 116, AtEnd switch, queue-if-idle; the network option lock needs a session (N/A) |
| 0x0046bfa0 | `RunSpecialCommands_46bfa0` | special-and-init-commands.md | menu_commands.c menu_command_value_changed | FIXED | all cases incl. BF/EC/String; CopyUserToEditBoxes is online |
| 0x0046c420 | `RunInitCommand_46c420` | special-and-init-commands.md | menu_commands.c menu_command_immediate | FIXED | all init cases; GetValueBFInit has none; network lists N/A |
| 0x0046cfe4 | `no` | special-and-init-commands.md | - | N/A-in-port | not code |
| 0x0046d04e | `no` | special-and-init-commands.md | - | N/A-in-port | not code |
| 0x0046d052 | `no` | special-and-init-commands.md | - | N/A-in-port | not code |
| 0x0046d190 | `CUIObject_DoRefreshCommands_46d190` | ui-object-refresh-and-hit-test.md | menu_commands.c refresh_widget | FIXED | RefreshValue S1..BF; lobby/online/chat cases network |
| 0x0046d320 | `CUIObject_DoDoubleClickCommands_46d320` | ui-object-refresh-and-hit-test.md | - | N/A-in-port | network only |
| 0x0046d390 | `CUIObject_DoAlterHandicap_46d390` | ui-object-refresh-and-hit-test.md | - | N/A-in-port | network |
| 0x0046d3e0 | `CUIObject_HitTest_46d3e0` | ui-object-refresh-and-hit-test.md | menu.c inside | PARTIAL-open | same rectangle; no 8-bit transparent-pixel test (types 0,1,4,8) |
| 0x0046d4d0 | `CButton_ctor_46d4d0` | button.md | menu.c build_widget | EXACT | picture size up then down |
| 0x0046d710 | `CButton_dtor_46d710` | button.md | - | EXACT |  |
| 0x0046d7b0 | `CButton_Flash_46d7b0` | button.md | menu_commands.c ForceButtonDown | EXACT | 500 ms |
| 0x0046d7e0 | `CButton_ChangefUpImage_46d7e0` | button.md | - | MISSING-open | lobby/options callers |
| 0x0046d8f0 | `CButton_ChangefDownImage_46d8f0` | button.md | - | MISSING-open | lobby/options callers |
| 0x0046da00 | `CButton_SetFontColours_46da00` | button.md | - | MISSING-open | lobby callers |
| 0x0046da20 | `CButton_SetPressed_46da20` | button.md | menu.c mouse_up | EXACT |  |
| 0x0046da60 | `CButton_TrackMouse_46da60` | button.md | menu.c hover | EXACT |  |
| 0x0046dae0 | `CButton_Draw_46dae0` | button.md | menu.c draw_button | FIXED | bevel box without a down picture; shift needs commands; the disabled font colour remains (port only, open) |
| 0x0046de10 | `CToggleButton_ctor_46de10` | toggle-button.md | menu.c build_widget | DIFFERENT-open | second caption ignored |
| 0x0046e050 | `CToggleButton_dtor_46e050` | toggle-button.md | - | EXACT |  |
| 0x0046e0f0 | `CToggleButton_SetPressed_46e0f0` | toggle-button.md | menu.c mouse_up | EXACT |  |
| 0x0046e130 | `CToggleButton_TrackMouse_46e130` | toggle-button.md | - | MISSING-open | hover only for buttons |
| 0x0046e1b0 | `CToggleButton_Draw_46e1b0` | toggle-button.md | menu.c draw_button | DIFFERENT-open | down look while state; caption |
| 0x0046e5b0 | `CGroupBox_ctor_46e5b0` | group-box.md | menu.c build_widget | DIFFERENT-open | picture size not applied |
| 0x0046e6f0 | `CGroupBox_dtor_46e6f0` | group-box.md | - | EXACT |  |
| 0x0046e760 | `CGroupBox_SetfBackImageName_46e760` | group-box.md | menu_commands.c | PARTIAL-open | size not taken |
| 0x0046e870 | `CGroupBox_Draw_46e870` | group-box.md | menu.c draw_page | EXACT |  |
| 0x0046e910 | `CListBox_ctor_46e910` | list-box.md | menu.c build_widget | PARTIAL-open | rows h / fh fixed; empty slot as a "" row; arrows not CButtons |
| 0x0046eda0 | `CListBox_dtor_46eda0` | list-box.md | menu.c free_page | EXACT |  |
| 0x0046ef10 | `CListBox_SetfEntryArraySize_46ef10` | list-box.md | menu.c menu_list_add | DIFFERENT-open | fixed 128 x 96 cap |
| 0x0046f080 | `CListBox_ModifyEntryString_46f080` | list-box.md | - | N/A-in-port | network |
| 0x0046f130 | `CListBox_ModifyEntryColour_46f130` | list-box.md | - | N/A-in-port | lobby/chat |
| 0x0046f1a0 | `CListBox_ModifyEntryData_46f1a0` | list-box.md | - | N/A-in-port | lobby |
| 0x0046f1f0 | `CListBox_AddEntry_46f1f0` | list-box.md | menu.c menu_list_add | PARTIAL-open | thumb at draw; no cropped DropOldest |
| 0x0046f3e0 | `CListBox_AddWrappedEntry_46f3e0` | list-box.md | menu.c menu_list_add_wrapped | DIFFERENT-open | w-22 and <=; long words not cut |
| 0x0046f8f0 | `CListBox_DelEntry_46f8f0` | list-box.md | menu_commands.c DeleteGame | PARTIAL-open | list rebuilt |
| 0x0046fbc0 | `CListBox_DropOldestEntries_46fbc0` | list-box.md | - | N/A-in-port | chat lists only |
| 0x0046fe60 | `CListBox_ClearEntries_46fe60` | list-box.md | menu.c menu_list_clear | DIFFERENT-open | port resets selected |
| 0x0046fed0 | `CListBox_SetCurrentRow_46fed0` | list-box.md | menu.c list_click | DIFFERENT-open | same row no-op, RefreshPageValues(0), multi-select |
| 0x0046ffc0 | `CListBox_OnMouseDown_46ffc0` | list-box-input.md | menu.c list_click | DIFFERENT-open | arrows on press; track drag vs page; cropped/emptySlot |
| 0x004705c0 | `CListBox_DragThumb_4705c0` | list-box-input.md | menu.c list_drag_thumb | DIFFERENT-open | no grab offset; min 12 vs 5; rounding |
| 0x00470830 | `CListBox_TrackArrowButtons_470830` | list-box-input.md | - | MISSING-open | no armed look |
| 0x00470880 | `CListBox_OnMouseUp_470880` | list-box-input.md | - | MISSING-open | scroll on press instead |
| 0x00470ac0 | `CListBox_Draw_470ac0` | list-box-draw.md | menu.c draw_listbox | PARTIAL-open | row metrics, inset, EmptySlot, 36-pixel gate fixed; scroll bar colours, arrow buttons, region picture open |
| 0x00472eb4 | `not` | list-box-draw.md | - | N/A-in-port | not code |
| 0x00472f00 | `CCheckBox_ctor_472f00` | check-box.md | menu.c build_widget | DIFFERENT-open | picture size not applied |
| 0x00473110 | `CCheckBox_dtor_473110` | check-box.md | - | EXACT |  |
| 0x004731b0 | `CCheckBox_Draw_4731b0` | check-box.md | menu.c draw_checkbox | EXACT |  |
| 0x00473320 | `CMultiStateBox_ctor_473320` | check-box.md | menu.c build_widget | PARTIAL-open | 7 colour slots; picture size not applied |
| 0x00473450 | `CMultiStateBox_dtor_473450` | check-box.md | - | EXACT |  |
| 0x004734c0 | `CCheckBox_OnClick_4734c0` | check-box.md | menu.c mouse_down | EXACT |  |
| 0x004734d0 | `CMultiStateBox_Draw_4734d0` | check-box.md | menu.c draw_multistate | FIXED | border only without a picture |
| 0x00473580 | `CEditBox_ctor_473580` | text-and-edit-box.md | menu.c build_widget | EXACT | buffer 200 vs 0x320 |
| 0x00473620 | `CEditBox_dtor_473620` | text-and-edit-box.md | - | EXACT |  |
| 0x00473690 | `CEditBox_CursorLeft_473690` | text-and-edit-box.md | menu.c key_text | EXACT |  |
| 0x004736c0 | `CEditBox_CursorRight_4736c0` | text-and-edit-box.md | menu.c key_text | EXACT |  |
| 0x00473700 | `CEditBox_Delete_473700` | text-and-edit-box.md | menu.c edit_delete_at_cursor | EXACT |  |
| 0x004737b0 | `CEditBox_Backspace_4737b0` | text-and-edit-box.md | menu.c edit_backspace | EXACT |  |
| 0x00473890 | `CEditBox_InsertChar_473890` | text-and-edit-box.md | menu.c edit_insert | EXACT |  |
| 0x00473950 | `CEditBox_Draw_473950` | text-and-edit-box.md | menu.c draw_editbox | PARTIAL-open | cursor drawn after the text |
| 0x00473db0 | `CTextBox_ctor_473db0` | text-and-edit-box.md | menu.c build_widget | PARTIAL-open |  |
| 0x00473e60 | `CTextBox_dtor_473e60` | text-and-edit-box.md | - | EXACT |  |
| 0x00473ed0 | `CTextBox_Draw_473ed0` | text-and-edit-box.md | menu.c draw_textbox | PARTIAL-open | edges, inset, underline fixed; the port wraps at draw time (AddTextBox split open) |
| 0x004743f0 | `CValueBar_ctor_4743f0` | value-bar.md | menu.c build_widget | PARTIAL-open | page limits and start clamp fixed; region picture size not applied |
| 0x00474760 | `CValueBar_dtor_474760` | value-bar.md | - | EXACT |  |
| 0x00474810 | `CValueBar_AutoRepeat_474810` | value-bar.md | - | MISSING-open | 200 ms steps |
| 0x00474a00 | `CValueBar_OnMouseDown_474a00` | value-bar.md | menu.c mouse_down | DIFFERENT-open | jump vs grab/step |
| 0x00474d90 | `CValueBar_OnDrag_474d90` | value-bar.md | menu.c value_bar_from_mouse | DIFFERENT-open | no grab offset; rounding |
| 0x00474f70 | `CValueBar_Draw_474f70` | value-bar.md | menu.c draw_valuebar | PARTIAL-open | number box and max 0 fixed; pressed-thumb bevel open |
| 0x00475240 | `CAnimation_ctor_475240` | animation.md | menu.c build_widget | PARTIAL-open | fps 0 -> 10 (original fatal) |
| 0x004754e0 | `CAnimation_dtor_4754e0` | animation.md | - | EXACT |  |
| 0x00475570 | `CAnimation_SetMode_475570` | animation.md | menu.c menu_animation_set_mode | FIXED | same mode does nothing |
| 0x004755a0 | `CAnimation_SetFrame_4755a0` | animation.md | - | EXACT |  |
| 0x004755c0 | `CAnimation_StartMode_4755c0` | animation.md | menu.c menu_animation_set_mode | FIXED |  |
| 0x00475610 | `no` | animation.md | - | N/A-in-port | not code |
| 0x00475630 | `CAnimation_DoAnimation_475630` | animation.md | menu.c advance_animation | FIXED | all modes; still advances on covered pages (IsUncovered open) |
| 0x0047599d | `no` | animation.md | - | N/A-in-port | not code |
| 0x004759d0 | `CAnimation_Draw_4759d0` | animation.md | menu.c draw_animation | PARTIAL-open | no hideAtEnd |
| 0x00475ab0 | `CMovie_ctor_475ab0` | movie-widget.md | menu.c build_widget | PARTIAL-open | stem via text.uib |
| 0x00475c00 | `CMovie_dtor_475c00` | movie-widget.md | - | N/A-in-port | application side |
| 0x00475c70 | `CMovie_Draw_475c70` | movie-widget.md | menu.c menu_movie_finished | EXACT |  |
| 0x00475d00 | `ReadLine_475d00` | strings-and-samples.md | - | N/A-in-port | text mode dead |
| 0x00475d30 | `CutAtNewline_475d30` | strings-and-samples.md | - | N/A-in-port | text mode dead |
| 0x00475d50 | `GetIntToken_475d50` | strings-and-samples.md | menu.c parse_pair | EXACT |  |
| 0x00475da0 | `GetToken_475da0` | strings-and-samples.md | menu.c split_tokens, ui_script.c | EXACT | isspace vs space/tab |
| 0x00475e90 | `CountTokens_475e90` | strings-and-samples.md | menu_commands.c menu_command_parse | EXACT |  |
| 0x00475f10 | `FindColour_475f10` | strings-and-samples.md | menu.c menu_colour | EXACT |  |
| 0x00475f90 | `FindTextId_475f90` | strings-and-samples.md | menu_commands.c find_text_id | FIXED | last match wins, 0 when none |
| 0x00475ff0 | `GetTextString_475ff0` | strings-and-samples.md | menu.c menu_text | EXACT |  |
| 0x00476040 | `FindPageIndex_476040` | strings-and-samples.md | menu.c page_file | DIFFERENT-open | case-insensitive, unknown refused |
| 0x004760c0 | `FindSampleId_4760c0` | strings-and-samples.md | audio.c | DIFFERENT-open | unknown -1 (original 0 = S_LMG) |
| 0x00476140 | `GetSampleFile_476140` | strings-and-samples.md | audio.c | EXACT |  |
| 0x00476170 | `GetVarS1_476170` | strings-and-samples.md | menu_variables.c menu_variable_read | FIXED | typed tables |
| 0x00476200 | `GetVarS2_476200` | strings-and-samples.md | menu_variables.c menu_variable_read | FIXED |  |
| 0x00476290 | `GetVarS4_476290` | strings-and-samples.md | menu_variables.c menu_variable_read | FIXED |  |
| 0x00476320 | `GetVarU1_476320` | strings-and-samples.md | menu_variables.c menu_variable_read | FIXED |  |
| 0x004763b0 | `GetVarU2_4763b0` | strings-and-samples.md | menu_variables.c menu_variable_read | FIXED |  |
| 0x00476440 | `GetVarU4_476440` | strings-and-samples.md | menu_variables.c menu_variable_read | FIXED |  |
| 0x004764d0 | `GetVarBF_4764d0` | strings-and-samples.md | menu_variables.c menu_variable_read | FIXED |  |
| 0x00476560 | `GetEnumConstant_476560` | strings-and-samples.md | menu_commands.c enum_constant | EXACT |  |
| 0x004765e0 | `GetVarPtrS1_4765e0` | strings-and-samples.md | menu_commands.c get_value_init | FIXED |  |
| 0x00476660 | `GetVarPtrS2_476660` | strings-and-samples.md | menu_commands.c get_value_init | FIXED |  |
| 0x004766e0 | `GetVarPtrS4_4766e0` | strings-and-samples.md | menu_commands.c get_value_init | FIXED |  |
| 0x00476760 | `GetVarPtrU1_476760` | strings-and-samples.md | menu_commands.c get_value_init | FIXED |  |
| 0x004767e0 | `GetVarPtrU2_4767e0` | strings-and-samples.md | menu_commands.c get_value_init | FIXED |  |
| 0x00476860 | `GetVarPtrU4_476860` | strings-and-samples.md | menu_commands.c get_value_init | FIXED |  |
| 0x004768e0 | `GetVarPtrString_4768e0` | strings-and-samples.md | menu_variables.c menu_variable_find | FIXED |  |
| 0x00476960 | `SendUIMessage_476960` | strings-and-samples.md | - | N/A-in-port | network |
| 0x00476990 | `PumpNetMessages_476990` | strings-and-samples.md | - | N/A-in-port | network |
| 0x00476b50 | `HandleUIMessage_476b50` | player-list.md | - | N/A-in-port | network lobby only |
| 0x004780a0 | `SetValue_4780a0` | variable-callbacks.md | - | N/A-in-port | tournament callback and the player list (network) |
| 0x00478150 | `SetRepeatTrack_478150` | variable-callbacks.md | menu_variables.c run_callback | FIXED | byte store |
| 0x00478160 | `SetTournamentGame_478160` | variable-callbacks.md | menu_variables.c run_callback | N/A-in-port | internet pages only; the port stores the flag |
| 0x00478370 | `sub_478370` | variable-callbacks.md | - | N/A-in-port | network |
| 0x00478380 | `SetSerialComPort_478380` | variable-callbacks.md | menu_variables.c run_callback | N/A-in-port | SerLobby.uil only; the port stores the value |
| 0x004783f0 | `SetNetUnitCount_4783f0` | variable-callbacks.md | menu_variables.c run_callback | FIXED | internet guard, store when changed |
| 0x00478420 | `SetNetTechLevel_478420` | variable-callbacks.md | menu_variables.c run_callback | FIXED |  |
| 0x00478450 | `SetNetOpponents_478450` | variable-callbacks.md | menu_variables.c run_callback | FIXED | CantChangeAI message of tournament internet games not shown (network) |
| 0x004784b0 | `SetNetWorms_4784b0` | variable-callbacks.md | menu_variables.c run_callback | FIXED | RefreshWormsText after a change |
| 0x004784e0 | `SetNetStartingCredits_4784e0` | variable-callbacks.md | menu_variables.c run_callback | FIXED | 16-bit |
| 0x00478510 | `SetNetMapVariable_478510` | variable-callbacks.md | menu_variables.c menu_variable_write_string | FIXED | unreachable with the shipped pages |
| 0x00478560 | `SetNetCrates_478560` | variable-callbacks.md | menu_variables.c run_callback | FIXED | RefreshCratesText after a change |
| 0x00478590 | `SetNetPlayerName_478590` | variable-callbacks.md | menu_variables.c menu_variable_write_string | FIXED | member rename is network |
| 0x00478640 | `SetgNetPlayerSide_478640` | variable-callbacks.md | menu_variables.c run_callback | FIXED | previous side kept (0x7908b0); lobby part network |
| 0x00478880 | `SetNetPlayerColour_478880` | variable-callbacks.md | menu_variables.c run_callback | FIXED | skirmish: stored unchecked; lobby part network |
| 0x00478ed0 | `MapListTakeSelection_478ed0` | map-list.md | menu_commands.c map_list_take_selection | FIXED | gNetMap from the text key, gNetMapDesc, chosenMap, empty list, row 1 when none; network tail N/A |
| 0x004793f0 | `ListBoxEnsureSelection_4793f0` | map-list.md | menu_commands.c list_ensure_selection | MISSING->ADDED | StaySelected at parse time |
| 0x00479520 | `ListBoxEnsureSelection_479520` | map-list.md | menu_commands.c list_ensure_selection | MISSING->ADDED | StaySelectedSpecial |
| 0x00479650 | `LoadMenuImage_479650` | players-and-colours.md | src/data/ui_image.c | DIFFERENT-open | always tga then bmp then -8.bmp; original tga only at depth 16 outside a mission, else bmp; no error.bmp fallback |
| 0x004797c0 | `GetPlayerHouse_4797c0` | players-and-colours.md | - | N/A-in-port | network player ids |
| 0x00479880 | `GetPlayerColour_479880` | players-and-colours.md | - | N/A-in-port | network |
| 0x00479920 | `GetPlayerColourNumber_479920` | players-and-colours.md | - | N/A-in-port | network |
| 0x00479980 | `IsHostPlayer_479980` | players-and-colours.md | - | N/A-in-port | network |
| 0x004799bc | `not` | players-and-colours.md | - | N/A-in-port | not code |
| 0x004799d0 | `GetPlayerGroup_4799d0` | players-and-colours.md | - | N/A-in-port | network |
| 0x00479a10 | `GetPlayerHandicap_479a10` | players-and-colours.md | - | N/A-in-port | network |
| 0x00479a40 | `GetPlayerName_479a40` | players-and-colours.md | - | N/A-in-port | network |
| 0x00479a60 | `MakePlayerId_479a60` | players-and-colours.md | - | N/A-in-port | network |
| 0x00479cb0 | `GetUniqueGroupID_479cb0` | players-and-colours.md | - | N/A-in-port | network host lobby |
| 0x00479d30 | `GetColourSelected_479d30` | players-and-colours.md | - | N/A-in-port | network |
| 0x00479e00 | `MapFileExists_479e00` | map-list.md | menu_commands.c map_file_exists | EXACT | the port's GetMapList uses the same test |
| 0x00479e60 | `IsMapAvailable_479e60` | map-list.md | - | N/A-in-port | only the network player list calls it |
| 0x00479ee0 | `SetGameBitsPerPixel_479ee0` | players-and-colours.md | menu_variables.c run_callback | FIXED | changed flag toggled (quirk kept) |
| 0x0047a320 | `IsWindowsNTMachine` | player-slots.md | - | N/A-in-port | Windows version test; the port takes the no-DirectPlay main menu (ADR 0004) |
| 0x0047a430 | `DisableStartButton` | player-slots.md | - | N/A-in-port | returns at once on SKIRMISH; lobby pages only otherwise |
| 0x0047aa70 | `HasSaveInSlot0_47aa70` | game-options.md | menu.c jump_target | DIFFERENT-open | uses the cached slots, not S0/P0 of the current gGameType |
| 0x0047ab60 | `RetryCDInDrive_47ab60` | game-options.md | menu_commands.c run_command | FIXED | the CD is always found: BackMenu queued |
| 0x0047ab90 | `NoCDSoQuit_47ab90` | game-options.md | menu_commands.c run_command | EXACT | gGameState 5 |
| 0x0047ad90 | `DrawMenuFrame_47ad90` | game-options.md | main.c | N/A-in-port | the platform frame (present, pacing) is the application's |
| 0x0047b260 | `EditBoxEmpty_47b260` | game-options.md | menu_commands.c run_command | FIXED | a missing box counts as empty and ends the list |
| 0x0047b2a0 | `ForceButtonDown_47b2a0` | game-options.md | menu_commands.c run_command | FIXED | only from an edit box; FindButton |
| 0x0047b380 | `SetNetMap_47b380` | map-list.md | menu_commands.c set_net_map | MISSING->ADDED | map_<name> text or NoMapSelected; the UI manager starts with an empty name |
| 0x0047b4c0 | `WigNetError_47b4c0` | game-options.md | - | N/A-in-port | network |
| 0x0047b4f0 | `RefreshCratesText_47b4f0` | game-options.md | menu_variables.c menu_refresh_crates_text | MISSING->ADDED |  |
| 0x0047b680 | `RefreshWormsText_47b680` | game-options.md | menu_variables.c menu_refresh_worms_text | MISSING->ADDED |  |
| 0x004933e0 | `IsCurrentPage` | page-name-test-and-game-speed.md | menu.c menu_top | EXACT |  |
