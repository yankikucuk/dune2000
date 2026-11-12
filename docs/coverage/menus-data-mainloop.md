# Coverage audit: menus-data-mainloop

Scope: widget engine and every menu page (globe skipped), VQA playback, start-up, state machine and main loop, settings persistence, data readers, text; plus the classification of the whole binary's uncited functions that no other area owns. Read-only audit, 2026-11-12. Original: `DUNE2000.DAT` (`build/text.asm`), port at `~/Developer/projects/dune2000/src`.

Method: the call graph from `main` `0x432650`, the menu loop `0x42a460`, `GameLoop` `0x4303c0` and the `CUIManager` / `CInterface` code (`0x41db10..0x42a460`, `0x459660..0x47b8c0`), plus every `uncited.tsv` entry of at least 200 bytes in the address ranges of these modules. Key branches were read in the disassembly; the rest were classified from strings, callers and size. The rows cover the cited functions and the uncited functions of 200 bytes or more. Small accessors under 200 bytes are not listed one by one.

## 1. Summary

| Status | Functions | Bytes |
|---|---|---|
| EXACT | 13 | 4,128 |
| PARTIAL | 50 | 61,101 |
| DESCRIBED (incl. format readers checked only against the shipped files) | 209 | 142,415 |
| MISSING | 14 | 10,864 |
| UNVERIFIED (not identified) | 9 | 3,758 |
| N/A (network, DirectX/Win32, CD check, CRT, text-form development loaders) | 274 | 202,406 |
| **Total** | **569** | **424,672** |

The N/A share is large because the text-form loaders (`*.dat`, text `.mis`, `.uii`, BMP-to-`.RES` builders) are development paths: retail reads the binary forms (`byte 0x4e6cd4 = 1`, `byte 0x4e6cc0 = 1`, `.uib` tables present). The port also reads only the binary forms.

## 2. Function-by-function table

Cited functions (any size) and uncited functions of 200 bytes or more in this area. N/A blocks of pure network, VQAPlay and CRT code are collapsed into range rows.

| Address | Bytes | Status | Notes | Port file (cites) |
|---|---|---|---|---|
| `0x4010b0` | 288 | N/A | VQA audio stream handle on DirectSound (MovieCode\Ahandle.cpp); port plays movie sound through SDL | - |
| `0x401280` | 272 | N/A | VQA audio stream handle on DirectSound (MovieCode\Ahandle.cpp); port plays movie sound through SDL | - |
| `0x4013f0` | 448 | N/A | VQA audio stream handle on DirectSound (MovieCode\Ahandle.cpp); port plays movie sound through SDL | - |
| `0x401740` | 416 | N/A | VQA audio stream handle on DirectSound (MovieCode\Ahandle.cpp); port plays movie sound through SDL | - |
| `0x4018e0` | 304 | N/A | VQA audio stream handle on DirectSound (MovieCode\Ahandle.cpp); port plays movie sound through SDL | - |
| `0x40a500` | 336 | N/A | DirectSound / DirectDraw set-up and surfaces (Ddstuff.cpp) | - |
| `0x40ae20` | 256 | N/A | DirectSound / DirectDraw set-up and surfaces (Ddstuff.cpp) | - |
| `0x40b0c0` | 208 | N/A | DirectSound / DirectDraw set-up and surfaces (Ddstuff.cpp) | - |
| `0x412d70` | 224 | N/A | Win32 warning / fatal reporters, file and timer helpers, resource.cfg path reader | - |
| `0x413270` | 208 | N/A | Win32 warning / fatal reporters, file and timer helpers, resource.cfg path reader | - |
| `0x413340` | 384 | N/A | Win32 warning / fatal reporters, file and timer helpers, resource.cfg path reader | - |
| `0x4134c0` | 240 | N/A | Win32 warning / fatal reporters, file and timer helpers, resource.cfg path reader | - |
| `0x413ac0` | 208 | N/A | Win32 warning / fatal reporters, file and timer helpers, resource.cfg path reader | - |
| `0x413b90` | 240 | N/A | Win32 warning / fatal reporters, file and timer helpers, resource.cfg path reader | - |
| `0x415310` | 368 | DESCRIBED | Graphlib/Image loaders (fonts .fnt/.fpl/font.bin, TGA, BMP, TImage creation) | - |
| `0x415480` | 240 | DESCRIBED | Graphlib/Image loaders (fonts .fnt/.fpl/font.bin, TGA, BMP, TImage creation) | - |
| `0x415810` | 1088 | DESCRIBED | Graphlib/Image loaders (fonts .fnt/.fpl/font.bin, TGA, BMP, TImage creation) | - |
| `0x415eb0` | 224 | DESCRIBED | Graphlib/Image loaders (fonts .fnt/.fpl/font.bin, TGA, BMP, TImage creation) | - |
| `0x415f90` | 320 | DESCRIBED | Graphlib/Image loaders (fonts .fnt/.fpl/font.bin, TGA, BMP, TImage creation) | - |
| `0x4160d0` | 160 | DESCRIBED | GL_StringWidth (font advances) | data/font.h |
| `0x4162e0` | 496 | DESCRIBED | Graphlib/Image loaders (fonts .fnt/.fpl/font.bin, TGA, BMP, TImage creation) | - |
| `0x416570` | 528 | DESCRIBED | Graphlib/Image loaders (fonts .fnt/.fpl/font.bin, TGA, BMP, TImage creation) | - |
| `0x416780` | 432 | DESCRIBED | Graphlib/Image loaders (fonts .fnt/.fpl/font.bin, TGA, BMP, TImage creation) | - |
| `0x4169d0` | 496 | DESCRIBED | Graphlib/Image loaders (fonts .fnt/.fpl/font.bin, TGA, BMP, TImage creation) | - |
| `0x416c00` | 256 | DESCRIBED | Graphlib/Image loaders (fonts .fnt/.fpl/font.bin, TGA, BMP, TImage creation) | - |
| `0x416d00` | 944 | DESCRIBED | Graphlib/Image loaders (fonts .fnt/.fpl/font.bin, TGA, BMP, TImage creation) | - |
| `0x4170b0` | 208 | DESCRIBED | Graphlib/Image loaders (fonts .fnt/.fpl/font.bin, TGA, BMP, TImage creation) | - |
| `0x4172f0` | 512 | DESCRIBED | Graphlib/Image loaders (fonts .fnt/.fpl/font.bin, TGA, BMP, TImage creation) | - |
| `0x417550` | 976 | DESCRIBED | Graphlib/Image loaders (fonts .fnt/.fpl/font.bin, TGA, BMP, TImage creation) | - |
| `0x41db10` | 5728 | PARTIAL | CInterface ctor - globe / main-menu post-processing done; page clip rectangle from the menus.uib flag, score dispatch by game type (0x4258f0 practice score) and lobby set-up missing | - |
| `0x41f170` | 1088 | DESCRIBED | page destructor; port frees its own structures (CNV_BINARY / lobby branches N/A) | - |
| `0x41f650` | 224 | PARTIAL | mouse move; port keeps the down look while held outside the button (original only while inside, 0x46da60) | - |
| `0x41f730` | 576 | PARTIAL | mouse up (release outside page -> QuitMenu done; input gate only on the globe) | - |
| `0x41f970` | 688 | PARTIAL | mouse down (edit focus, check / multistate at once done; down look rule differs) | - |
| `0x41fc90` | 384 | DESCRIBED | AddBackground (UI_gfx image, NONE) | - |
| `0x41fe10` | 288 | PARTIAL | AddButton (the box comes from the pictures through the CButton ctor) | interface/menu.c |
| `0x41ff30` | 304 | DESCRIBED | AddToggleButton | - |
| `0x420060` | 256 | DESCRIBED | AddGroupBox | - |
| `0x420160` | 336 | DESCRIBED | AddListBox | - |
| `0x4202b0` | 272 | DESCRIBED | AddCheckBox | - |
| `0x4203c0` | 256 | DESCRIBED | AddMultiStateBox | - |
| `0x4204c0` | 272 | DESCRIBED | AddEditBox | - |
| `0x4205d0` | 1584 | PARTIAL | split-line text boxes - port wraps at draw time instead of creating extra boxes; "too long" error not modelled | interface/menu.c |
| `0x420c00` | 320 | DESCRIBED | AddValueBar | - |
| `0x420d40` | 256 | DESCRIBED | AddAnimations | interface/globe.h,interface/menu.h |
| `0x420e40` | 240 | DESCRIBED | AddMovie | interface/menu.c |
| `0x420f30` | 736 | DESCRIBED | remove widget (post-processing) | - |
| `0x421210` | 1200 | EXACT | LoadScript keyword match order and skipping (ui_script.c) | data/ui_script.c,data/ui_script.h |
| `0x4216c0` | 224 | DESCRIBED | BACKGROUND block | - |
| `0x4217a0` | 1184 | DESCRIBED | BUTTON block loader (attribute order from spec table) | - |
| `0x421c40` | 1264 | DESCRIBED | TOGGLEBUTTON block | - |
| `0x422130` | 704 | DESCRIBED | GROUPBOX block | - |
| `0x4223f0` | 1600 | DESCRIBED | LISTBOX* block | - |
| `0x422a30` | 848 | DESCRIBED | CHECKBOX block | - |
| `0x422d80` | 1072 | DESCRIBED | MULTISTATEBOX block | - |
| `0x4231b0` | 1008 | DESCRIBED | EDITBOX block (msgEdit/pageEdit chat binding N/A) | - |
| `0x4235a0` | 1088 | DESCRIBED | TEXTBOX* block | - |
| `0x4239e0` | 1248 | DESCRIBED | VALUEBAR block | - |
| `0x423ec0` | 560 | DESCRIBED | ANIMATION block | - |
| `0x4240f0` | 688 | PARTIAL | MOVIE block (mve_lost per side done) | - |
| `0x4243a0` | 656 | PARTIAL | AddCommand (table, immediate split; 10-command limit kept) | interface/menu_commands.h |
| `0x424630` | 1280 | PARTIAL | CInterface::Draw - kind order kept; dirty-flag redraw replaced by full redraw | interface/menu.c,interface/menu.h |
| `0x424b30` | 288 | MISSING | forced redraw of upper pages (port redraws every page every frame) | - |
| `0x424c50` | 640 | PARTIAL | Escape/Enter; missing the score (finish count), credits (RemoveMenu) and globe special cases, the 0x79403b reset | - |
| `0x424ed0` | 640 | PARTIAL | special keys - Tab focus cycle only; no edit cursor (Left/Right), Delete, Backspace-at-cursor, score/credits Tab | interface/menu.c |
| `0x425150` | 224 | UNVERIFIED | draw helper called from CInterface::Draw (0x4249a7) | - |
| `0x425230` | 336 | UNVERIFIED | helper of page open / close (0x45b399, 0x45b578) | - |
| `0x425380` | 592 | MISSING | CreateCredits (known) | - |
| `0x425630` | 704 | MISSING | credits scroller (known) | - |
| `0x425930` | 1088 | PARTIAL | CreateScore - pictures and bars by house; enemy picked differently (record +0x100 of the campaign table in the original) | interface/score.h |
| `0x425dc0` | 4032 | MISSING | multiplayer / practice score table (TitlePracticeScore, per-player columns) | - |
| `0x426d80` | 528 | DESCRIBED | score statistics gathering | - |
| `0x426ff0` | 240 | DESCRIBED | hs.dat load | - |
| `0x427140` | 2864 | PARTIAL | score count-up - 40 ms per point instead of one point per menu frame; Escape/Tab finish missing | interface/score.c |
| `0x427da0` | 5424 | PARTIAL | high-score insert / table widgets - insert rule and hs.dat exact; widget positions are the port's own | interface/score.c,interface/score.h |
| `0x4293d0` | 528 | N/A | network caller only (0x48f121) | - |
| `0x4295e0` | 992 | DESCRIBED (own format, ADR 0002) | SaveGame | - |
| `0x4299c0` | 1664 | DESCRIBED (own format, ADR 0002) | LoadGame | - |
| `0x42a040` | 576 | DESCRIBED (own format) | LoadSave helper | - |
| `0x42a280` | 304 | DESCRIBED (own format) | LoadSave helper | - |
| `0x42a460` | 912 | PARTIAL | menu loop - LANGUAGE flag, intro choice done (but via IntroSeen file); missing 16-bit forcing of the menus, LOADING page before GameLoop | - |
| `0x4303c0` | 8848 | PARTIAL | GameLoop - tick from schedule done; missing LOADING/ABORTING pages, INGAME_SKIRMISH choice, MVE_<HOUSE>_END / MVE_LOSE / REPLAY_MISSION navigation, per-second tick cap 0x431826, FastSave | - |
| `0x432650` | 384 | PARTIAL | main - state switch replaced by one SDL loop; init order differs; state 0/3/4 warnings not modelled | main.c |
| `0x4373b0` | 336 | DESCRIBED | mission file name %c%dV%d.mis | - |
| `0x437500` | 1584 | DESCRIBED | LoadObjectives binary branch (format-verified); text branch N/A | - |
| `0x437b30` | 208 | N/A | text-form [MISSION] reader (retail reads the binary .MIS, byte 0x4e6cc0 = 1) | - |
| `0x437c00` | 8572 | N/A | text-form opponent section reader (binary .MIS in retail) | - |
| `0x439ef0` | 3216 | N/A | text-form LoadEvents (binary .MIS in retail) | - |
| `0x43ab80` | 2576 | N/A | text-form event / [MISSION] line parser (binary .MIS in retail) | - |
| `0x43bf50` | 2336 | DESCRIBED | VARS.BIN reader (bin branch); text branch N/A | - |
| `0x43c870` | 1168 | DESCRIBED | TECHPOS.BIN reader (bin branch) | - |
| `0x441f40` | 560 | N/A | debug log writer (WriteFile, "Movie cached") | - |
| `0x4421c0` | 1040 | DESCRIBED | PlayMovie (VQAPlay set-up) -> port play_movie | main.c |
| `0x442610` | 496 | DESCRIBED | movie frame draw callback (stretch blit 0x4483b0); port scales in the platform layer | - |
| `0x4429f0` | 240 | UNVERIFIED | reset helper called by LoadGame and the GameLoop epilogue | - |
| `0x442ae0` | 636 | PARTIAL | InitNetwork latency defaults (campaign / skirmish copy 0x4ddcdc; frig.txt override not read) | - |
| `0x442db0` | 240 | N/A | lock-step network order queues, pulses and sync (single-player runs orders locally, see area table for the clock) | - |
| `0x443080` | 624 | N/A | lock-step network order queues, pulses and sync (single-player runs orders locally, see area table for the clock) | - |
| `0x4433c0` | 672 | N/A | lock-step network order queues, pulses and sync (single-player runs orders locally, see area table for the clock) | - |
| `0x443660` | 496 | N/A | lock-step network order queues, pulses and sync (single-player runs orders locally, see area table for the clock) | - |
| `0x443920` | 384 | PARTIAL | schedule rebuild - thresholds and table exact; float vs double, LMPS/latency kept; the 0x510534 branch absent | core/game_clock.c,core/game_clock.h |
| `0x443aa0` | 80 | EXACT | schedule read | core/game_clock.h |
| `0x443b40` | 368 | N/A | lock-step network order queues, pulses and sync (single-player runs orders locally, see area table for the clock) | - |
| `0x443cb0` | 416 | N/A | lock-step network order queues, pulses and sync (single-player runs orders locally, see area table for the clock) | - |
| `0x443e50` | 368 | N/A | lock-step network order queues, pulses and sync (single-player runs orders locally, see area table for the clock) | - |
| `0x443fc0` | 208 | N/A | lock-step network order queues, pulses and sync (single-player runs orders locally, see area table for the clock) | - |
| `0x4441b0` | 832 | N/A | lock-step network order queues, pulses and sync (single-player runs orders locally, see area table for the clock) | - |
| `0x444500` | 784 | N/A | lock-step network order queues, pulses and sync (single-player runs orders locally, see area table for the clock) | - |
| `0x444810` | 1872 | N/A | lock-step network order queues, pulses and sync (single-player runs orders locally, see area table for the clock) | - |
| `0x444f60` | 768 | N/A | lock-step network order queues, pulses and sync (single-player runs orders locally, see area table for the clock) | - |
| `0x448fb0` | 256 | DESCRIBED | AddTImageToResource | - |
| `0x4490b0` | 1408 | N/A | AddTImagesToResource (builds .RES from BMP files, development path) | - |
| `0x449630` | 384 | DESCRIBED | SetTImage palette checks | - |
| `0x4497b0` | 1296 | UNVERIFIED | resource helper (no strings) | - |
| `0x449d60` | 576 | DESCRIBED | LoadTImageResource (mouse .R8/.R16) | - |
| `0x449fa0` | 1008 | DESCRIBED | LoadUIGraphics UI_<lang>.R8/.R16 | data/ui_resource.h |
| `0x44a3e0` | 2304 | N/A | UI resource built from BMP/TGA (development path) | - |
| `0x44ace0` | 272 | EXACT | house colour palette blocks | data/palette.h,main.c,render/shade.c |
| `0x44adf0` | 400 | MISSING-UNVERIFIED | GetColourTables (bin\Colours / colours.txt) - port derives colour constants itself | - |
| `0x44b370` | 1040 | N/A | selection / stealth BMP resource builder (development path) | - |
| `0x44b780` | 576 | DESCRIBED | cursor resource load | - |
| `0x44b9c0` | 832 | N/A | mission-select BMP resource builder (development path) | - |
| `0x44bdf0` | 640 | DESCRIBED | .R16/.TGA/.BMP resource choice | - |
| `0x44c070` | 272 | DESCRIBED | parse_int TRUE/FALSE | - |
| `0x44c1a0` | 336 | N/A | text-table tokeniser (text path) | - |
| `0x44c2f0` | 240 | N/A | text-table tokeniser (text path) | - |
| `0x44c3e0` | 528 | N/A | text-path helper | - |
| `0x44c5f0` | 736 | N/A | text-path helper | - |
| `0x44c8d0` | 4048 | N/A | text unit-type parser (retail reads Templates.bin) | - |
| `0x44d8a0` | 3456 | N/A | text bullet parser (Templates.bin in retail) | - |
| `0x44e6c0` | 1456 | N/A | text explosion parser (Templates.bin in retail) | - |
| `0x44ec70` | 272 | DESCRIBED | name lookup helper | - |
| `0x44ed80` | 736 | DESCRIBED | ReadDataTypes TILEDATA.BIN (bin branch) | - |
| `0x44f060` | 13904 | DESCRIBED | Setup / LoadGraphics - retail branch reads Templates.bin, DATA.R8/.R16 (format-verified); text branch N/A | - |
| `0x453370` | 1296 | N/A | FreeGraphics (memory release) | - |
| `0x453920` | 480 | PARTIAL | DoPaletteStuff (8-bit palette, shade tables) | render/shade.h |
| `0x453b00` | 256 | DESCRIBED | gamepal.bmp / Palette.bin load | - |
| `0x453ca0` | 880 | DESCRIBED | ReadSmokeData BUILEXP.BIN | - |
| `0x454010` | 1440 | DESCRIBED | ReadArmour ARMOUR.BIN | - |
| `0x4545b0` | 768 | DESCRIBED | SPEED.BIN reader | - |
| `0x457a80` | 352 | DESCRIBED | SOUND.RS directory reader (format-verified) | - |
| `0x459610` | 48 | PARTIAL | input gate set - only the globe drives it (known) | interface/globe.c,interface/globe.h,interface/menu |
| `0x459640` | 32 | PARTIAL | input gate read (known) | interface/menu.h,main.c |
| `0x459660` | 1184 | PARTIAL | CUIManager ctor - tables, GameSave dir, music dir; no dune2000.cfg load, no hand/icon images | - |
| `0x459b00` | 560 | MISSING | CUIManager dtor -> SaveConfig (dune2000.cfg written at exit) | - |
| `0x45a000` | 880 | N/A | hover tooltip box; only network pages have a "tooltip" text box | - |
| `0x45a370` | 208 | N/A | in-game key/mouse routing of in-game pages from WndProc (0x49fd8b); port routes input itself | - |
| `0x45a560` | 832 | PARTIAL | UI update - main-menu eye/logo timers done; per-frame track rotation 0x469870 in menus missing; transitions 0x45a9e0 missing; lobby parts N/A | - |
| `0x45a8a0` | 320 | DESCRIBED | full redraw of all pages | - |
| `0x45a9e0` | 736 | MISSING | page entering transitions (menus.uib flag: blend over 8 frames / timed), 16-bit only | - |
| `0x45acc0` | 608 | MISSING | transition blend | - |
| `0x45af20` | 368 | MISSING | transition step | - |
| `0x45b090` | 464 | MISSING | transition step | - |
| `0x45b2a0` | 464 | PARTIAL | close page (music on MAINMENU / SCORE close) | interface/menu.h |
| `0x45b470` | 480 | PARTIAL | close page; last page -> quit | interface/menu.c |
| `0x45b650` | 752 | PARTIAL | open page; CD check N/A; MVE_ prefix input gate missing | interface/menu.h |
| `0x45b940` | 112 | EXACT | queue navigation | interface/menu.h |
| `0x45ba20` | 2416 | PARTIAL | navigation - QuitAndJumpTo SCORE/LOADMISSION put GLOBE/CREDITS under SCORE_SINGLE in the original, port opens only GLOBE; QuitAndJumpTo always adds MAINMENU in the port; CONFIRM_ABORT_MP N/A | interface/menu.c |
| `0x45c460` | 448 | DESCRIBED | AddStringInList from a button | - |
| `0x45cb30` | 416 | DESCRIBED | ParseEndCommands | - |
| `0x45ccd0` | 400 | DESCRIBED | refresh-command runner | - |
| `0x45ce60` | 304 | DESCRIBED | UICheckSaveGame | - |
| `0x45cf90` | 1184 | PARTIAL | UISaveGame - no free-space check (N/A), own format | interface/menu_commands.c |
| `0x45d430` | 1152 | PARTIAL | LoadMission - globe path handled in globe.c; the LOADMISSION list path starts the mission at once (no MVE_<HOUSE><n> / PRECAP) and clears gUseCampaignSelection | interface/globe.c |
| `0x45d8b0` | 688 | PARTIAL | UILoadGame - header-only restart points not supported | - |
| `0x45db60` | 352 | PARTIAL | GetGameSaves - every slot shown as full (White) | - |
| `0x45dd70` | 832 | N/A | CopyToEditBox_All (modem phone book) | - |
| `0x45e0b0` | 368 | N/A | CopyUserToEditBoxes (login names) | - |
| `0x45e220` | 544 | DESCRIBED | DeleteGame | - |
| `0x45e450` | 384 | PARTIAL | UI sample / mission voice player (BUTTON click, MISSIONWON/FAILED) | - |
| `0x45e5d0` | 64 | DESCRIBED |  | audio/audio.h,interface/menu_commands.c |
| `0x45e610` | 224 | DESCRIBED | PlayCDTrack | interface/menu_commands.c |
| `0x45e6f0` | 480 | PARTIAL | GetCDTracks - sorted list (known) | interface/menu_commands.c |
| `0x45e8d0` | 384 | DESCRIBED | music list helper | - |
| `0x45ea50` | 288 | UNVERIFIED | command 0x46cfc5 helper | - |
| `0x45eb70` | 160 | DESCRIBED | StopCDTrack | interface/menu_commands.c |
| `0x45ec60` | 784 | N/A | colours.uii text fallback (tables shipped) | - |
| `0x45ef70` | 912 | N/A | text.uii fallback | - |
| `0x45f300` | 928 | N/A | menus.uii fallback | - |
| `0x45f6a0` | 608 | N/A | samples.uii fallback | - |
| `0x45f900` | 2080 | DESCRIBED | LoadCampaignInformation (campaign.uib) | - |
| `0x460120` | 336 | N/A | network / lobby | - |
| `0x460270` | 224 | N/A | network / lobby | - |
| `0x460350` | 640 | N/A | network / lobby | - |
| `0x4605d0` | 240 | N/A | network / lobby | - |
| `0x4606c0` | 1168 | N/A | network / lobby | - |
| `0x460b50` | 240 | N/A | network / lobby | - |
| `0x460c40` | 288 | N/A | network / lobby | - |
| `0x460d90` | 896 | MISSING | LoadConfig dune2000.cfg | - |
| `0x461110` | 464 | MISSING | SaveConfig dune2000.cfg | - |
| `0x4612e0` | 848 | DESCRIBED | ResetDDraw image reload (port keeps both depths) | - |
| `0x461b40` | 324 | N/A | network / lobby | - |
| `0x461ca0` | 480 | N/A | network / lobby | - |
| `0x461ef0` | 208 | N/A | network player list helper | - |
| `0x461fc0` | 1072 | PARTIAL | StartGame - skirmish branch only (network N/A) | interface/menu_commands.c |
| `0x462590` | 736 | PARTIAL | GetMapList - file system order, map_<stem> rows | interface/menu_commands.c |
| `0x462870` | 1312 | N/A | network / lobby | - |
| `0x462e30` | 336 | N/A | network / lobby | - |
| `0x462f80` | 1808 | N/A | network / lobby | - |
| `0x463710` | 1520 | N/A | network / lobby | - |
| `0x463d00` | 544 | N/A | SendInGameMsgTo | - |
| `0x463fc0` | 5120 | N/A | network / lobby | - |
| `0x465440` | 208 | DESCRIBED | variable registry accessor (generic int map; no width / sign clamping) | - |
| `0x465510` | 208 | DESCRIBED | variable registry accessor / Init helper (generic map) | - |
| `0x4655e0` | 208 | DESCRIBED | variable registry accessor / Init helper (generic map) | - |
| `0x4656b0` | 336 | DESCRIBED | multistate SetfCurrentState (range check) | - |
| `0x465800` | 224 | DESCRIBED | variable registry accessor / Init helper (generic map) | - |
| `0x4658e0` | 208 | DESCRIBED | variable registry accessor / Init helper (generic map) | - |
| `0x4661c0` | 352 | DESCRIBED | SetValueBFTo TRUE/FALSE/TOGGLE | - |
| `0x4666a0` | 224 | DESCRIBED | variable registry accessor / Init helper (generic map) | - |
| `0x466840` | 208 | DESCRIBED | variable registry accessor / Init helper (generic map) | - |
| `0x4669e0` | 240 | DESCRIBED | variable registry accessor / Init helper (generic map) | - |
| `0x466c10` | 208 | DESCRIBED | variable registry accessor / Init helper (generic map) | - |
| `0x466fe0` | 208 | DESCRIBED | variable registry accessor / Init helper (generic map) | - |
| `0x467330` | 352 | DESCRIBED | BF parse | - |
| `0x467520` | 256 | DESCRIBED | variable registry accessor / Init helper (generic map) | - |
| `0x467c10` | 224 | DESCRIBED | variable registry accessor / Init helper (generic map) | - |
| `0x467cf0` | 224 | DESCRIBED | variable registry accessor / Init helper (generic map) | - |
| `0x467dd0` | 224 | DESCRIBED | variable registry accessor / Init helper (generic map) | - |
| `0x467eb0` | 448 | DESCRIBED | CheckIfValueU1 | - |
| `0x468070` | 224 | DESCRIBED | variable registry accessor / Init helper (generic map) | - |
| `0x468150` | 224 | DESCRIBED | variable registry accessor / Init helper (generic map) | - |
| `0x468230` | 416 | DESCRIBED | CheckIfValueBF | - |
| `0x4683d0` | 304 | DESCRIBED | SetValueECTo | - |
| `0x468500` | 320 | DESCRIBED | variable registry accessor / Init helper (generic map) | - |
| `0x468640` | 320 | DESCRIBED | variable registry accessor / Init helper (generic map) | - |
| `0x468780` | 320 | DESCRIBED | variable registry accessor / Init helper (generic map) | - |
| `0x4688c0` | 320 | DESCRIBED | variable registry accessor / Init helper (generic map) | - |
| `0x468a00` | 320 | DESCRIBED | variable registry accessor / Init helper (generic map) | - |
| `0x468b40` | 320 | DESCRIBED | variable registry accessor / Init helper (generic map) | - |
| `0x468c80` | 320 | DESCRIBED | variable registry accessor / Init helper (generic map) | - |
| `0x468dc0` | 400 | DESCRIBED | GetStringIfValueECInit | - |
| `0x468f50` | 528 | MISSING | SetLanguageTo (request ignored; LANGUAGE page not shown in retail either) | - |
| `0x4691e0` | 304 | DESCRIBED | EnterText (ZERO) | - |
| `0x469310` | 288 | N/A | CreateWigNet | - |
| `0x4694e0` | 832 | N/A | lobby icons (hand1..3, icon_*) | - |
| `0x469870` | 48 | PARTIAL | track-ended check - port only rotates in missions | audio/audio.c,audio/audio.h,main.c |
| `0x4698a0` | 624 | PARTIAL | random next track - port uses its own LCG and a fixed list instead of the game rand and the directory listing | - |
| `0x469b10` | 368 | EXACT | TrackForHouse | audio/audio.c,audio/audio.h |
| `0x469c80` | 1152 | DESCRIBED | .uib table loader | - |
| `0x46a100` | 1488 | DESCRIBED | .uib table loader | - |
| `0x46a6d0` | 288 | N/A | .uid listing (development) | - |
| `0x46a7f0` | 400 | N/A | ConvertToBinary (development) | - |
| `0x46a9d0` | 112 | EXACT | ReadBinaryString | data/ui_script.c |
| `0x46aab0` | 240 | N/A | CD label test (ADR 0004) | - |
| `0x46ac70` | 4912 | PARTIAL | Execute - own state change and stored list; lobby ids N/A | interface/menu.c,interface/menu.h |
| `0x46bfa0` | 1152 | PARTIAL | value-change pass | interface/menu_commands.h |
| `0x46c420` | 3012 | PARTIAL | immediate commands; `GetValue<T>Init` clamps the variable itself into a value bar's range (`0x46c880` U1) | interface/menu_commands.c,interface/menu_commands. |
| `0x46d052` | 318 | UNVERIFIED | immediate-command tail | - |
| `0x46d190` | 400 | PARTIAL | refresh commands | interface/menu_commands.h |
| `0x46d3e0` | 240 | DESCRIBED | hit test (PtInRect) | - |
| `0x46d4d0` | 576 | PARTIAL | CButton ctor; the up picture's size, then the down picture's, replaces the script's `w h` (`0x46d62e`, `0x46d6cd`) | interface/menu.c |
| `0x46d7e0` | 272 | DESCRIBED | ChangefUpImage | - |
| `0x46d8f0` | 272 | DESCRIBED | ChangefDownImage | - |
| `0x46dae0` | 816 | PARTIAL | CButton::Draw - no 1-pixel text shift / font index, down look rule differs | - |
| `0x46de10` | 576 | DESCRIBED | CToggleButton ctor | - |
| `0x46e1b0` | 1024 | DESCRIBED | toggle draw | - |
| `0x46e5b0` | 320 | DESCRIBED | CGroupBox ctor | - |
| `0x46e760` | 272 | DESCRIBED | SetfBackImageName | - |
| `0x46e910` | 1168 | DESCRIBED | CListBox ctor | - |
| `0x46eda0` | 368 | DESCRIBED | list box helper | - |
| `0x46ef10` | 368 | DESCRIBED | SetfEntryArraySize | - |
| `0x46f1f0` | 496 | DESCRIBED | AddEntry | - |
| `0x46f3e0` | 1296 | DESCRIBED | word-wrapped list entries | interface/menu.h |
| `0x46f8f0` | 720 | DESCRIBED | DelEntry | - |
| `0x46fbc0` | 672 | DESCRIBED | drop-first entry | - |
| `0x46fed0` | 240 | DESCRIBED | list helper | - |
| `0x46ffc0` | 1536 | DESCRIBED | list box click (lobby branches N/A) | - |
| `0x4705c0` | 624 | DESCRIBED | list scrolling (thumb size / drag rules are the port's) | - |
| `0x470880` | 576 | DESCRIBED | list scrolling | - |
| `0x470ac0` | 9204 | DESCRIBED | CListBox::Draw (9 KB, lobby player list N/A; aiBar limit by map not modelled) | - |
| `0x472f00` | 528 | DESCRIBED | CCheckBox ctor | - |
| `0x4731b0` | 368 | EXACT | CCheckBox::Draw | interface/menu.c |
| `0x473320` | 304 | DESCRIBED | CMultiStateBox ctor | - |
| `0x4737b0` | 224 | MISSING | edit-box Backspace at cursor (port deletes the last character only) | - |
| `0x473950` | 1120 | DESCRIBED | CEditBox::Draw (port blink 250 ms, no cursor position) | - |
| `0x473ed0` | 1312 | DESCRIBED | CTextBox::Draw | - |
| `0x4743f0` | 880 | PARTIAL | CValueBar ctor (knob w/5) | interface/menu.c |
| `0x474810` | 496 | DESCRIBED | value bar draw | - |
| `0x474a00` | 912 | DESCRIBED | value bar mouse down (lobby branches N/A) | - |
| `0x474d90` | 480 | DESCRIBED | value bar drag | - |
| `0x474f70` | 720 | DESCRIBED | value bar / text draw | - |
| `0x475240` | 672 | DESCRIBED | CAnimation ctor (frames = strip width / widget width) | - |
| `0x475570` | 48 | EXACT | SetAnimationState | interface/globe.c |
| `0x475630` | 877 | PARTIAL | DoAnimation - modes from the switch; timing by port clock | interface/menu.c,interface/menu.h |
| `0x4759d0` | 224 | DESCRIBED | CAnimation::Draw | interface/menu.h |
| `0x475ab0` | 336 | PARTIAL | CMovie ctor (mve_lost per side; *_mntg_e variants not checked) | interface/menu.c |
| `0x475c70` | 144 | PARTIAL | CMovie::Draw - film plays, commands run at end; inactive-window pause and 0x7908f8 flag not modelled | interface/menu.h |
| `0x475da0` | 240 | DESCRIBED | token helper | - |
| `0x475f10` | 128 | EXACT | colour name lookup (case-sensitive) | interface/menu.c |
| `0x475f90` | 96 | EXACT | lookup_text | data/uib.h,interface/tooltip.c |
| `0x475ff0` | 80 | EXACT | GetTextString | interface/tooltip.c |
| `0x4760c0` | 128 | EXACT | lookup_sound | data/uib.h,interface/globe.h |
| `0x476990` | 448 | UNVERIFIED | called from CInterface::Draw (0x4247b8) | - |
| `0x476b50` | 5456 | N/A | multiplayer game-options page refresh (5.4 KB) | - |
| `0x478160` | 528 | N/A |  | - |
| `0x478640` | 576 | N/A |  | - |
| `0x478880` | 720 | N/A | network name edit | - |
| `0x478b50` | 256 | N/A | network / lobby | - |
| `0x478c50` | 304 | N/A | network / lobby | - |
| `0x478d80` | 336 | N/A | network / lobby | - |
| `0x478ed0` | 1312 | N/A | HOST_INFO map info | - |
| `0x4793f0` | 304 | UNVERIFIED | immediate command helper (0x46c4be) | - |
| `0x479520` | 304 | UNVERIFIED | value-change helper (0x46bff2) | - |
| `0x479650` | 368 | DESCRIBED | UI_gfx .tga/.bmp picture load | - |
| `0x479a60` | 592 | N/A | network colour table | - |
| `0x479d30` | 208 | N/A | network / lobby | - |
| `0x479f80` | 656 | N/A | network / lobby | - |
| `0x47a210` | 272 | N/A | network / lobby | - |
| `0x47a320` | 96 | N/A | IsWindowsNTMachine | interface/menu.c |
| `0x47a430` | 512 | N/A | network / lobby | - |
| `0x47a630` | 240 | N/A | network / lobby | - |
| `0x47a720` | 416 | N/A | network / lobby | - |
| `0x47a8c0` | 432 | N/A | network / lobby | - |
| `0x47aba0` | 496 | N/A | network / lobby | - |
| `0x47ad90` | 240 | PARTIAL | menu frame (Flip-paced; port fixed 60 fps sleep) | - |
| `0x47ae80` | 200 | N/A | network / lobby | - |
| `0x47af60` | 480 | N/A | CheckForCD modal loop | - |
| `0x47b380` | 320 | DESCRIBED | map description lookup map_%s | - |
| `0x47b4f0` | 400 | N/A | network / lobby | - |
| `0x47b680` | 576 | N/A | network / lobby | - |
| `0x488180` | 1152 | DESCRIBED | VQ table unpack (Unvqtblc) | - |
| `0x488600` | 1072 | DESCRIBED | VQ table unpack (Unvqtblc) | - |
| `0x488a30` | 496 | DESCRIBED | VQ table unpack (Unvqtblc) | - |
| `0x488c20` | 1136 | EXACT | VQ block commands (vqa.c) | data/vqa.c,data/vqa.h |
| `0x489090` | 1056 | DESCRIBED | VQA class | - |
| `0x489550` | 336 | DESCRIBED | VQA class | - |
| `0x4896d0` | 736 | DESCRIBED | VQA class constructor | - |
| `0x489a20` | 352 | DESCRIBED | VQA open | - |
| `0x489b80` | 240 | DESCRIBED | VQA class | - |
| `0x489e00` | 816 | PARTIAL | VQA play loop - pauses while the window is inactive (0x489f4b); port keeps playing | - |
| `0x48a2c0` | 380 | DESCRIBED | VQA class | - |
| `0x48a5a0`..`0x49f930` | 97 functions, 78400 bytes | N/A | Westwood Online chat / ladder and DirectPlay (WigNet) sessions; network play | - |
| `0x49f930` | 1984 | N/A | window procedure (Win32); note WM_ACTIVATEAPP flag 0x7941a0 only pauses movies and gates surface restore | - |
| `0x4a0320` | 928 | N/A | WinMain (Win32 / DirectDraw / COM) | - |
| `0x4a06c0` | 224 | N/A | palette object | - |
| `0x4a07a0` | 1328 | N/A | DirectDraw mode set-up | - |
| `0x4a0dd0` | 288 | N/A | movie file I/O wrapper (Wnd_file.cpp) | - |
| `0x4a0fa0` | 208 | N/A | movie file I/O wrapper (Wnd_file.cpp) | - |
| `0x4a2dd0` | 435 | N/A | CD drive check (CDFS label, file count) | - |
| `0x4a2fdc` | 304 | N/A | CD drive check (CDFS label, file count) | - |
| `0x4a312c`..`0x4ac540` | 54 functions, 33444 bytes | DESCRIBED | Westwood VQAPlay library (string-less: stream reader, loader, audio / frame timing); replaced by src/data/vqa.c and main.c play_movie; no branch-level comparison | - |
| `0x4ac66c` | 383 | DESCRIBED | SOS / Westwood IMA ADPCM codecs; replaced by src/data/aud.c | - |
| `0x4ac800` | 248 | DESCRIBED | SOS / Westwood IMA ADPCM codecs; replaced by src/data/aud.c | - |
| `0x4aca50` | 292 | DESCRIBED | SOS / Westwood IMA ADPCM codecs; replaced by src/data/aud.c | - |
| `0x4acb74` | 432 | DESCRIBED | SOS / Westwood IMA ADPCM codecs; replaced by src/data/aud.c | - |
| `0x4acd60`..`0x4bb000` | 74 functions, 35867 bytes | N/A | Microsoft C runtime and the stripped logger; CRT | - |

## 3. Findings ranked by player-visible impact

### High

1. **The end-of-mission flow does not follow the original.** `GameLoop` sets the pending navigation itself (`0x431b37..0x431e2b`):
   - campaign win: `gMissionNumber++`, then `QuitAndJumpToMenu SCORE`;
   - campaign win of mission 9: mission 10 and `QuitAndJumpToMenu MVE_<HOUSE>_END` (`AMisEnd.uil`: the end film, then `QuitAndJumpToMenu SCORE`);
   - campaign loss: `S_MISSIONFAILED`, `0x510410 = 1`, then `QuitAndJumpToMenu MVE_LOSE` (`lost.uil`: film `mve_lost<house>`, then `QuitAndJumpToMenu LOADMISSION`);
   - skirmish loss: the `REPLAY_MISSION` page (Yes = `RestartGame`, No = `QuitAndJumpToMenu LOADMISSION`).
   
   `QuitAndJumpToMenu` then builds the stack in `0x45c03b..0x45c19b`: for the campaign `SCORE` and `LOADMISSION` targets it is `MAINMENU`, then `GLOBE` (or `LOADMISSION`, or `CREDITS` after mission 9), with `SCORE_SINGLE` on top; skirmish gives `MAINMENU` + `SCORE`.
   
   The port's `finish_mission` (`src/main.c:909-942`) opens `MAINMENU` + `SCORE_SINGLE` / `SCORE` directly. So there is no lose film, no end film, no replay question, and a lost campaign mission shows the defeat score at once. Because `score_1.uil`'s `continue` is `BackMenu`, the player then lands on the **main menu instead of the globe** for the next mission (or the credits after mission 9). The port's own `NAV_QUIT_AND_JUMP` (`src/interface/menu.c:703-723`) also leaves out the `SCORE_SINGLE` page on top.
2. **The skirmish score screen is missing.** For `gGameType != 0` the `SCORE` page is built by `0x4258f0` (background `scoreMP`, the `dune` animation removed) and `0x425dc0` (4,032 B: per-player rows with `Inflicted` / `Received` / `Lost` / `Destroyed` / `Harvested`, title `TitlePracticeScore`). The port runs the campaign score logic on `score.uil` (`src/interface/score.c:147-190`), whose text boxes do not exist there.
3. **`dune2000.cfg` is neither read nor written.** `LoadConfig` `0x460d90` runs from the `CUIManager` constructor (`0x4599ce`); `SaveConfig` `0x461110` runs from its destructor `0x459b00` at exit. Between them they keep:
   - the first-run flag `0x4e1c58`;
   - the skirmish units, tech, credits, opponents, crates and worms;
   - the player name, side and colour, and two 100-byte strings;
   - `0x4e3088`, the scroll step, the game speed, the bit depth and both volumes;
   - five network fields.
   
   The port starts from fixed defaults every run (`src/interface/menu.c:593-614`). It records the first run with its own `GameSave/IntroSeen` marker (`src/main.c:1105-1124`, port-only).
4. **Menus are always shown in 16-bit colour in the original.** On entry the menu loop sets the display depth `0x4e6cd8 = 16` and calls `ResetDDraw` when it was 8 (`0x42a460..0x42a485`). `GameLoop` restores `gGameBitsPerPixel` (`0x4303fa..0x430414`). So with 8-bit chosen, only the game screen and the pages opened over it are 8-bit. The port draws the top-level menus in 8-bit with a median-cut palette (`src/main.c:549-554`, `src/interface/menu_palette.c:48-126`). This is the ADR 0004 "Colour in 8-bit mode" substitution; it is not needed and can be made exact.

### Medium

5. **The wrong in-game menu page in skirmish.** `0x4315e1..0x431619` opens `INGAME_MP` (network), `INGAME_SKIRMISH` (`gGameType == 1`) or `INGAME`. `InGameSK.uil` has no `Briefing` button and jumps to `MP_OPTIONS`. The port always opens `INGAME` (`src/main.c:1198`), so skirmish shows a Briefing button (to `RECAP`) and the campaign options page.
6. **No `LOADING` or `ABORTING` page.** When the state turns 2, the menu loop closes the pages and shows `LOADING` (`loading.uil`: "Loading" plus the key list `KeylistTitle`, `Key1..`) until the load ends (`0x42a6b8..0x42a790`). The `GameLoop` epilogue shows `ABORTING` (`0x430a69`, 3.1). The port has neither.
7. **No page transitions.** `0x45a9e0` with `0x45acc0` / `0x45af20` / `0x45b090` fades a newly opened page in, by the first `menus.uib` flag (`+0x120`). Mode 2 blends over 8 frames (step 4 up to 0x20); modes 0 and 1 are timed. This runs in 16-bit only and not in state 2. The port switches pages at once.
8. **Edit-box keys and page keys** (`0x424ed0`, `0x424c50`):
   - Left / Right move an edit cursor (`0x473690`, `0x4736c0`);
   - Backspace (`0x4737b0`) and Delete (`0x473700`) edit at the cursor and run the value-change pass;
   - Escape or Tab on the score page finishes the count (`0x50ede0` / `0x50ede4`), and on the credits page queues `RemoveMenu`;
   - on the globe, Escape and Tab are ignored until the reveal ends (`0x50c560`).
   
   The port only appends and deletes at the end and cycles focus with Tab (`src/interface/menu.c:928-985`). Escape on the score page leaves at once through `BackMenu`.
9. **Frame pacing and the game clock.** The original menu and game loops are paced only by `Flip(DDFLIP_WAIT)`. Their ticks come from the 100-entry schedule (`0x443920` exact in the port). The main loop also skips a tick once the ticks of this second reach the target (`0x431826..0x431836`); the port has no such cap (`src/core/game_clock.c:57-68`). With the port's fixed 60 fps (`src/main.c:44`), the default speed 75 % gives step 3, i.e. 34 ticks per 100 frames = 20.4 ticks/s instead of 20. `SetGameSpeed` `0x4438a0` sends an order (`0x443cb0`, applied through the queue); the port rebuilds at once (`src/main.c:945-955`). The score count-up advances one point per menu frame (`0x427140`); the port uses 40 ms per point (`src/interface/score.c:10`).
10. **Menu music.** The UI update calls `0x469870` every frame (`0x45a57c`), in the menus as well as in a mission. When a track ends it picks a random house-filtered track (`0x4698a0`: the game's `rand` `0x4302d0` over the `*.aud` files the directory lists). The port loops the menu track (`src/main.c:1022-1025`). Its in-mission rotation uses its own LCG and a hard-coded list (`src/audio/audio.c:355-370`). Whether `0x78e140` is raised for the menu track was not traced (**unverified**).

### Low

11. The `LOADMISSION` list path (`LoadMission` command, `src/interface/menu_commands.c:560-565`) starts the mission at once and clears `gUseCampaignSelection`. In the original (`0x45d430`, 3.1) it opens `MVE_<HOUSE><n>` and then the `PRECAP` briefing. Retail reaches this list only with `gUseCampaignSelection = 0`.
12. **Button look** (`CButton::Draw` `0x46dae0`, mouse move `0x41f650` / `0x46da60`). The down picture shows only while the button is pressed and the pointer is inside; the port keeps it while held anywhere (`src/interface/menu.c:1313`). The original also offsets the pressed text and uses the widget's font index `+0x775`.
13. **Button box replaced by the picture size** (`src/interface/menu.c:249-256`). *Correction (2026-11-13):* this is the original's behaviour, not port-only: the CButton constructor writes the up picture's width and height over the widget's (`+0x10`, `+0x14`, `0x46d62e..0x46d637`) and then the down picture's (`0x46d6cd..0x46d6d6`); CToggleButton does the same (`0x46df7c`, `0x46e01b`).
14. **Save slots.** `GetGameSaves` `0x45db60` colours full saves `White` and header-only restart points (written by `UISaveGame` outside state 2, `0x45d386`) in the default colour. `UILoadGame` `0x45d8b0` restores a header-only save and jumps to the globe. The port treats every slot as full (`src/main.c:760-771`).
15. **Movie playback.** The VQA player waits while the window is inactive (`0x489f4b`); the port keeps playing. The film is drawn through the stretch blit `0x442610` / `0x4483b0`; the port scales in SDL.
16. `SetLanguageTo` `0x468f50` is parsed, but `MENU_REQUEST_LANGUAGE` is ignored in `src/main.c:978-1046`. Retail never shows the `LANGUAGE` page (`byte 0x4d9cd8` ships as 1), so this matters only for the French / German data.
17. **The skirmish `aiBar` maximum.** The list-box draw `0x470ac0` (around `0x472c33`) limits the `aiBar` value bar by the selected map. The port clamps only when the game starts (`src/core/skirmish.c:129-131`), so the bar can show more opponents than the map allows (**unverified** for the skirmish page; the first block is head-to-head).

### No difference found

- The main-menu eye and logo animations (`0x45a612..0x45a6ab`: eyes every 300 s, logo every 20 s, mode 4) match `src/interface/menu.c:1032-1062`.
- Pause: the original stops ticking while an in-game page is open in single player (`0x43169d..0x4316b0`). `byte 0x510524` is never set. The port also stops ticking while a page is open.
- Focus loss: `WM_ACTIVATEAPP` (`0x49f9a0`) only gates surface restore and the VQA loop. The game keeps running, as in the port.
- Hover tooltips (`0x45a000`): only the network pages `CGameSes`, `HGameSes` and `IntLobby` have a `tooltip` text box.

## 4. Port-only behaviour (awaiting decision under decision 10)

- `GameSave/IntroSeen` marker instead of the `dune2000.cfg` first-run flag (`src/main.c:1105-1124`).
- Data / missions / music / movies discovery via environment variables and the bundle (`src/main.c:167-233`). This stands in for `resource.cfg` (`0x413340`): a platform need.
- Fixed 60 fps loop with `platform_sleep_ms` (`src/main.c:44`, `1148-1151`).
- 8-bit median-cut menu palette (`src/interface/menu_palette.c`, ADR 0004).
- `QuitAndJumpToMenu` always opens `MAINMENU` first (`src/interface/menu.c:703-709`). The original does that only for the `SCORE` / `LOADMISSION` / `HOUSESELECTION` / `ABORT_MP_GAME` targets.
- `LoadMission` clears `gUseCampaignSelection` and starts at once (`src/interface/menu_commands.c:560-565`).
- Widget geometry chosen by the port:
  - list-box thumb (at least 12 px) and drag rule (`src/interface/menu.c:829-850`);
  - edit cursor blinking every 250 ms (`src/interface/menu.c:1414`);
  - value-bar number box (`src/interface/menu.c:1439-1446`);
  - score tick of 40 ms (`src/interface/score.c:10`);
  - high-score table and credits positions (ADR 0004).
- Movie skip on Escape, Enter or a click (`src/main.c:1080`). The original's skip flag `0x79403b` is set by Escape; whether Enter or a click skip was not traced.
- `menu_constant` also accepts `ON` / `OFF` and bare numbers (`src/interface/menu.c:95-97`).
- Development options `--dump`, `--self-test`, `--self-test-skirmish` and `--save` with F5 / F8 (already listed).

## 5. Corrections to `docs/KNOWN-DIFFERENCES.md`, ADR 0004 and the spec

- KNOWN-DIFFERENCES "unverified — menu widget keys": `0x424ed0` has no list-box arrow keys. Left / Right move the edit-box cursor; Backspace / Delete edit at the cursor; Tab has the score / credits / globe cases above, then cycles focus. The status becomes **open** (finding 8).
- KNOWN-DIFFERENCES "unverified — Escape after the mission ended … widget command `0xdb`": `0xdb` = 219 = `QuitMenu`, queued through `0x45b9b0` at `0x431667`. It closes the top page.
- ADR 0004 "Animations without a mode" is outdated. The constructor leaves `AnimStopped`, and `0x45a612` drives the eyes and logo with mode 4. The port already does this (`src/interface/menu.c:344-349`, `1032-1062`).
- ADR 0004 "Colour in 8-bit mode": the original never shows top-level menus in 8-bit (finding 4).
- ADR 0004 "Code-built page parts": the positions are in the code (`0x427da0` high-score widgets, `0x425380` credits). They can be read instead of chosen.
- ADR 0004 "Tooltip colours in 16-bit mode": the frame buffer now has a 5:5:5 plane, so the exact colours are possible.
- Spec 11.2.5:
  - "a hovered button with a down image shows it" should read "a pressed button whose pointer is inside" (`+0x798` pressed, `+0x79c` down look set by `0x46da60` only for pressed buttons).
  - `QuitAndJumpToMenu SCORE` / `LOADMISSION` in the campaign also opens `SCORE_SINGLE` on top of `GLOBE` / `LOADMISSION` / `CREDITS` (`0x45c0af`, `0x45c175`).
  - The `GLOBE` branch also clears `0x510410`.
- Spec 11.6 "losing also opens it": the score page comes after the `MVE_LOSE` film, through `QuitAndJumpToMenu LOADMISSION` (above).
- Spec 6.1: state 0 is not handled by `main`; it falls into the "invalid game state" warning (`0x43274a`). The intro films are pages of state 1.

## 6. Whole-binary classification of uncited functions (200 bytes or more)

All 574 entries of `uncited.tsv` with 200 bytes or more, by owner:

| Owner (by module address range) | Entries | Bytes |
|---|---|---|
| this area (table in section 2, incl. N/A rows) | 503 | 344,099 |
| ingame-interface-render-audio (`0x40b2b0..0x412d70`, `0x417920..0x41db10`, `0x42a7f0..0x4303c0`, Miles `0x457cc0..0x459578`) | 32 | 23,114 |
| units-combat / buildings-economy (`0x4327d0..0x4373b0`, `0x43cd00..0x441e40`, orders / route `0x445370..0x448fb0`, units `0x47b9d0..0x488180`, `0x4a1330..0x4a2dd0`, side `0x4548b0..0x457a80`; `0x47b8c0` is called from unit code) | 26 | 10,679 |
| opponent (`0x401a30..0x40a470`) | 13 | 4,064 |

Classification of this area's 503 rows: the network / lobby / DirectPlay / Westwood Online rows (`0x48a5a0..0x49f930` plus the lobby handlers inside `0x459660..0x47b8c0`), DirectX / Win32 (`0x40a470..0x40b2b0`, `0x49f930..0x4a1330`, `0x459578`), CD checks (`0x4a2dd0..0x4a312c`, `0x46aab0`, `0x47af60`), the CRT (`0x4acd60..`) and the text-form development loaders are N/A. They are marked so row by row in section 2. Nine rows stay UNVERIFIED (unnamed helpers: `0x425150`, `0x425230`, `0x4429f0`, `0x4497b0`, `0x45ea50`, `0x46d052`, `0x476990`, `0x4793f0`, `0x479520`). None of them carries a string or caller that points at gameplay. No game function was left without an owner.

Ambiguous rows this area resolved:
- `0x442610` and `0x4483b0` / `0x4485a3` / `0x4487a7` are the movie draw callback and its stretch blit, not network code.
- `0x441e40` / `0x441f40` are a debug log writer.
- `0x442ae0..0x445260` are the lock-step order queues and sync. In single player their only effect is the order latency `0x4ddca0` (owned by units-combat through `0x445370`) and the `SetGameSpeed` order (finding 9).

## 7. Fix status (2026-11-12)

Each finding of section 3 after the fix round, with the commits' subjects.
Open items are also in `docs/KNOWN-DIFFERENCES.md`.

| # | Finding | Status |
|---|---|---|
| 1 | End-of-mission flow, `QuitAndJumpToMenu` stack | **done** ("follow the original mission-end flow…", "show the LOADING and ABORTING pages…"). Correction to the finding: `QuitAndJumpToMenu LOADMISSION` does **not** open `SCORE_SINGLE`; `0x45c19b` jumps past the open, so a lost campaign mission returns to the globe without a score page. `QuitMenu` (`0xdb`) closes every page. |
| 2 | Skirmish score screen | **done** ("build the practice score table…"); the unshown totals are left out (KNOWN-DIFFERENCES). |
| 3 | `dune2000.cfg` | **done** (`src/interface/config.c`); `IntroSeen` removed. The CUIManager defaults are 6 units, tech 7, 4000 credits, no opponents. *Correction (2026-11-13):* the port's value bars only showed the clamped value, so a new file's 0 opponents reached the skirmish set-up and the automatic outcome (`0x43b9c0`) won the game at once (Start led straight to `SCORE_SINGLE`); `GetValueU1Init` clamps the variable itself (`0x46c880`), making it the `aiBar` minimum 1. Fixed; `--self-test-skirmish` drives the page through the game loop. The new file's player name is the text of key `NONAME` (`0x45993d..0x4599b4`, before LoadConfig); the port had left it empty, so the skirmish name box showed only its cursor. Fixed (`config_default_player_name`). |
| 4 | Menus always 16-bit | **done**; ADR 0004 revised, median-cut palette removed, the globe draws 16-bit only. |
| 5 | `INGAME_SKIRMISH` | **done**; in-game pages also close on a click outside them (`0x45a370`). |
| 6 | `LOADING` / `ABORTING` | **done**; pages with `+0x28` clear keep the queued navigation (`0x41dca8`). Both pages are black in retail: their `.uil` lost the `TEXTBOX` headers. |
| 7 | Page transitions | **done** (`src/interface/menu_transition.c`). |
| 8 | Edit-box and page keys | **done**; the edit cursor is a steady two-pixel underline (no blink). |
| 9 | Frame pacing and game clock | tick cap and the speed order **done**; score count one point per frame **done**; the fixed 60 fps loop stays (awaiting decision). |
| 10 | Menu music | **open**, owned by the in-game interface / audio work. |
| 11 | `LoadMission` list path | **done**. |
| 12 | Button look | **done** (pressed and inside, `ForceButtonDown` flag, text one pixel down); the `+0x774` condition unverified. |
| 13 | Button box set to the picture size | **corrected 2026-11-13**: removing the override was wrong and shifted every picture button's text (skirmish Start / Cancel / Load about 5 px right and 2 px up); the original's constructor sizes the box from the pictures, the down picture last. Restored as `apply_button_picture_size`. |
| 14 | Save slots / restart points | **open**. |
| 15 | Movie playback (inactive window, stretch blit) | **open**. |
| 16 | `SetLanguageTo` | **open** (retail never shows the page). |
| 17 | `aiBar` maximum | **open, unverified**. |
| – | Credits scroller (`0x425380`, `0x425630`) | **done** (`src/interface/credits_page.c`). |
| – | High-score widgets (`0x427da0`) | **done**: built from widgets after the count, six rows (the scratch record), an edit box for the new row's name stored through `gHighScore<n>` and saved when the page closes (`0x425d70`). |
| – | PARTIAL / DESCRIBED widget engine and data readers (section 2) | **open** beyond the functions above: the remaining rows were not re-ported in this round. |

Port-only behaviour of section 4 resolved: `IntroSeen`, the 8-bit menu
palette, `QuitAndJumpToMenu`'s unconditional
`MAINMENU`, `LoadMission`'s immediate start, the edit cursor blink and
the score's 40 ms tick and click-to-finish, and the port's own
high-score and credits positions. Still port-only (awaiting decision):
the 60 fps loop, the data discovery, the film skip keys, `menu_constant`'s
`ON` / `OFF` / numbers and the development options.
