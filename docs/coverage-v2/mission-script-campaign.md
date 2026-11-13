# Coverage v2: mission script and campaign (area 6)

Comparison of the port with `engine-spec-v2/06-mission-script-campaign/`
(`load-mission.md`, `mission-file.md`, `check-events.md`,
`side-status.md`, `setup.md`), 2026-11-13. One row per function of the
area's `scope.tsv`. Status words: **EXACT** (same branches, constants,
order, draws and fields), **FIXED** (differed, now as the transcription),
**MISSING->ADDED**, **DIFFERENT-kept** (with the reason; every such
point is in `docs/KNOWN-DIFFERENCES.md`), **N/A-in-port**.

## Summary

| Status | Functions |
|--------|----------:|
| EXACT | 4 |
| FIXED | 4 |
| MISSING->ADDED | 0 |
| DIFFERENT-kept | 0 (only fatal / out-of-range paths, listed per row) |
| N/A-in-port | 0 |
| **Total** | **8** |

## Functions

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x45d430 | LoadMission | `src/main.c:333` `campaign_paths_for_stem`, `src/main.c:968` `start_from_menu`, `src/main.c:372` `start_mission` | FIXED | Only the compiled `_<STEM>.MIS` is read (byte `0x4e6cc0` is 1; the port's fallback to `<STEM>.MIS` removed); mission number `(uint8_t)atoi(name + 1)` (`0x45d7a5`); an unknown first letter keeps gSideId (`0x45d81c`). Skirmish reads `maps/_PRAC.MIS` with the chosen map (`0x45d48a`). Kept: the `test` name path (`0x45d4c9`, no menu passes it), the briefing film / LOADING page (area 8), the CD check; a missing map is fatal in the original, the port reports and stays in the menu; a missing `_PRAC.MIS` runs the bare map (port only). |
| 0x437500 | LoadObjectives | `src/data/mission_file.c:13` `mission_parse`, `src/core/world.c:244` `world_start`, `src/core/skirmish.c` `apply_options` | FIXED | The twelve blocks at the offsets of `mission-file.md`. Fixed: a file longer than 68 066 bytes is read for its first 68 066 (`_TESTH`, `_TESTO`), the event record has 21 unit slots (`+0x2f..+0x43`) and signed condition slots; the skirmish tail (`0x437a5b..0x437ac6`) now gives **every** side the tech level and credits, every side but the player's 7000 / 10500 / 14000, and restores the menu houses (side 0 the player's, the others their index); the campaign keeps the houses as side colours (`0x437afd`). Kept: the dead text parser (N/A, `0x437525..0x437874`); a short file is refused (the original's unchecked reads keep old memory); the message-list block `0x1072e` is zero in every file and cleared at once by `0x40cde0`, so it is not read. |
| 0x43b5f0 | CheckEvents | `src/core/campaign.c:362` `campaign_check_events`, `:303` `run_mission_script`, `:139` `campaign_condition`, `:331` `decide_skirmish` | FIXED | Fixed: the event test compares the condition's result byte with the raw negate byte (`0x43b987`), so a negate byte other than 0 / 1 never blocks; slots are signed bytes (`movsx`, `0x43b97f`). Exact: side refresh `(ticks & 15) >> 1` / `ticks & 1`, all conditions before any event, the ten condition types (INTERVAL, TIMER unsigned with the four operators, CASUALTIES with the integer percentage times the float 0.01 compared strictly, REVEALED on the whole shroud byte, HARVESTED of the local side), the automatic outcome with the stalemate masks 0xfd / 0xfe and the refreshed-side comparison (original defect, kept). The CASUALTIES product runs in double; the x87 with the C runtime's 53-bit precision control rounds the same. Kept (KNOWN-DIFFERENCES): unknown condition type (fatal `0x43b91a`) answers 0; TIMER `% 0` (fault `0x43b877`) answers 0; a slot outside the count reads 0 instead of stack garbage; side bytes of 8 or more are guarded. |
| 0x43bb80 | ExecuteEvent | `src/core/campaign.c:251` `campaign_execute_event` | EXACT | All 21 cases as transcribed: DEPLOY / REINFORCE through the first free delivery entry (`delivery_add`, `src/core/delivery.c:58`) with the event's deploy action and the carrier kind, REINFORCE only with a primary starport; ALLEGIANCE with `0x457a20` for 0 / 2; BESERK `+0x1e`, SETBUILDRATE `+0x1d2c`, SETATTACKBUILDINGRATE `+0xf14`; SETCASH into the starting-cash table; SETTECH byte; WIN / LOSE latches; REVEAL; SHOWTIMER / HIDETIMER; SHOWMESSAGE (S_CHATMSG then the text id); ADDUNITS with FindCellSpiral radius 12 and the unchecked result; SETFLAG into condition `+0xf`. Kept (KNOWN-DIFFERENCES): the four rejected types and types above 20 end the original; 'Too many deliveries' (`0x43bbe8`) ends it; unit counts are bounded by the 21 slots. |
| 0x43cd00 | UpdateSideStatus | `src/core/campaign.c:85`, `:42` `refresh_units`, `:73` `refresh_base` | EXACT | Unit half: airborne and class-5 units skipped, force 3 before the walk, with a base every counted unit clears it to 0 and the infantry / vehicle tests are skipped, the MCV counted as armed (`special_ids[15]` = `0x6cec27`); base half: any building of a class other than 0xe. The return value is unused by every caller and not modelled. |
| 0x437390 | RefreshAllSideStatus | `src/core/campaign.c:91` `campaign_refresh_all` | EXACT | `k = 0..15`: side `k >> 1`, half `k & 1`; called by `world_begin_mission` at GameLoop's place (`0x430bf0`). The saved-game load keeps the refreshed tables in the saved world. |
| 0x43cef0 | UncloakLastUnits | `src/core/campaign.c:374` `campaign_expose_cloaked_remnant` | EXACT | Side `ticks & 7`, no base, airborne and sandworms skipped, the first cloaked unit uncloaked only when no counted unit is visible (`Uncloak_487800` = `unit_decloak`). |
| 0x4526b0 | SetupMission | `src/core/world.c:190` `world_resolve_specials`, `:161` `world_place_map_objects`, `src/core/skirmish.c:184` `skirmish_setup` | FIXED | Fixed: campaign objects are placed in one pass in map order, buildings and units mixed (`0x452ac9`; the port placed all buildings first, which changed the pool slots); values 60..62 store the slab codes only when their TILEDATA entry is not -1 (`0x4529ae`); skirmish: all opponent records lose byte `+1`, records 1..7 copy record 0, the computer sides draw `rand % 3` houses then flags (`0x452cfa`, `0x452df1`); the MCV is the last class-6 template of the first 60 and goes through its group (`0x776d91`); the TECHPOS bytes are unit **groups** (the port read them as template indexes), entry `level * 10 + k` runs on into the next level for counts above 10; with no free flag a side keeps the previous flag; all eight sides stay in use (the port switched unused sides off). Exact: the scan (spice 0x319 / 0x216000, thick 0x2ed / 0x416000, blooms with `2000 + rand % 1000` in map order and 0x217000, flags), the spice tile fitting over the whole map, the farthest-flag search with `(int)sqrt` and unsigned compares, the spiral radius 6 with unchecked results, the worm pass inside the per-side loop with the running count (original defect, kept). Added (2026-11-13): the concrete slabs of modified data (codes 0xc8..0xca) laid through `0x43dc40` for side 7 with its CONCRETE version and the masks 0x33 / 0x777 / 0xffff (`0x452b32..0x452bae`). Kept: the fatal paths (value 3, ninth flag, flag count, no worm, no MCV, more than 8 players, 'Illegal side!') and the unbounded object list. |

## Errata for engine-spec-v2 found in this area

None. Two notes for readers: `check-events.md` names the CASUALTIES
float `g_4c63a4` as 0.01f and the code multiplies the integer percentage
by it; `setup.md` step 3 calls the TECHPOS bytes "the unit group", which
the port had read as template indexes.

## What remains

* The concrete slabs of values 60..62 (`0x43dc40`) for modified
  TILEDATA.BIN only.
* The random seed of a mission (`0x42ef10`, KNOWN-DIFFERENCES "the random
  seed of a mission"): an owner's decision.
