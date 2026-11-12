# Coverage audit: buildings-economy

Read-only audit of the dune2000 port against DUNE2000.DAT (v1.03). Three parts:
A building life cycle, B production / credits / power / starport, C world tick,
clock, random numbers, mission script and outcome, campaign flow, specials, shroud,
radar, saves, map loading, skirmish set-up. Every row was read in text.asm; jump
tables were read from the PE with tools/rd.py. Shipped mission data was surveyed with
tools/mis.py and tools/ev.py over ~/Developer/experiments/dune/source/MISSIONS
(survey in mis_survey.txt).

## 1. Summary

| Status | Functions | Bytes (sum of listed sizes) |
|---|---|---|
| EXACT | 47 | 13,972 |
| PARTIAL | 54 | 28,577 |
| DESCRIBED | 6 | 10,832 |
| MISSING (incl. save/load replaced by the port's format) | 6 | 3,056 |
| N/A (text-form parsers, dev-build campaign.txt, main state machine, pointer conversion) | 6 | 18,108 |

The counts are approximate: the rows inside GameLoop and ProcessOrder have no size of their own.

## 0. Fix status (2026-11-12)

The findings below were re-read in text.asm and fixed in the commits named
here; what is not done is listed in docs/KNOWN-DIFFERENCES.md.

Ranked list (section 3):

| # | Status | Where |
|---|---|---|
| 1 SETFLAG | done | campaign.c `campaign_execute_event` (0x43bec2) |
| 2 SHOWMESSAGE id, S_CHATMSG | done | mission_file.c `message_id` (+0x44), campaign.c `show_message` |
| 3 TIMER operators | done | campaign.h `TimerOperator`, campaign.c `timer_condition` (unsigned) |
| 4 CASUALTIES | done | campaign.c `casualties_condition` |
| 5 automatic outcome only in skirmish | done | campaign.c `campaign_check_events` / `decide_skirmish` (categories, stalemate rule); hostile_seen removed |
| 6 mission-end navigation | not mine | menus agent; core exposes `Campaign.ended` and the countdown |
| 7 units without a yard | done | production.c `production_recompute_buildable` |
| 8 sticky building icons | done | `Side.building_available` (+0x24718) |
| 9 refunds of lost icons | done | production.c `refund_lost_icons`; port-only refund-0 drop removed |
| 10 side status schedule | done | campaign.c (tick & 15) >> 1, mode tick & 1, dying counted, `campaign_refresh_all` at start |
| 11 0x43cef0 | done | `campaign_expose_cloaked_remnant` |
| 12 ALLEGIANCE 0x457a20 | done | campaign.c `drop_targets_on_side` |
| 13 crates | partly | hide-crate reveal helper `shroud_reveal_side` exists; the crate pick-up itself is the units-combat agent's (KNOWN-DIFFERENCES "crates") |
| 14 initial shroud | done | world.c `world_begin_mission` -> shroud.c `shroud_reveal_side` (0x487730); circle at the view centre removed |
| 15 sale end | done | building.c `building_update` (0x432fb0 ends the tick) |
| 16 take-over of foreign units | done | building.c `take_over_units_on_cell` (UnitOnTile approximation recorded) |
| 17 capture | done | building.c `building_capture`; the 0x4a2390 selection call is interface work |
| 18 turret state 4 / 5 fallback | done | building.c `building_attack_unit`, `building_attack_building` |
| 19 starport price freeze | done | production.c `production_starport_tick` |
| 20 LOWMONEY / real pools | done | production.c `production_local_announcements`, `credits_real`; interval difference recorded |
| 21 drip cancellation | done | credits.c `cancel_opposite_drips` |
| 22 DEATHPREPPING | done | production.c `announce_death_prepping` |
| 23 save format | awaiting decision | KNOWN-DIFFERENCES, ADR 0002 entry |
| 24 INTERVAL | done | campaign.c `interval_condition` |
| 25 per-tick rand, tick order, smoke and stock draws | done | world.c `world_tick`, building.c `smoke`, production.c stock loop |
| 26 end countdown MTPS, map reveal on win, tick cap | done | campaign.c `campaign_arm_end_countdown`, game_clock.c cap and MTPS |
| 27 bloom puff, puff count 4, spread jitter | done | specials.c, world.c `resolve_bloom` |
| 28 remaining items | see below | |

Part A: A1 done, A2 done (0x435fe0 centre), A3 done, A4 done, A5 done,
A6 n/a, A7 done, A8 done (only the index is cleared), A9 partly (+0x24784
renamed `buildings_created` and counted; ReachedUnitLimit open), A10 done,
A11 done, A12 done, A13 done, A14 done, A15 done, A16 open (MCV deploy in
unit.c), A17 done, A18 done, A19 done. Port-only list: the repeat-sell
refusal, the order-38 completeness check, the repair fallback, the state
reset to IDLE and the SOLD/SILENT barrel gate are gone; the remaining
guards are recorded as divisions by zero or bounds checks.

Part B: 1, 2, 3 done; 4 done; 5 done; 6 done; 7 done; 8 done; 9 open;
10 open; 11 done; 12 done; 13 done (dropped at queue time); 14 open
(upgrade cancel compares type with template); 15 done (refund of the
total, defect kept); 16: silo overflow and repair flag done, high-tech
count and float32 slices: slices done, high-tech count open. Purchase
cell 0, 0 and the +0x262a4 byte: cell done, byte not modelled (no reader).

Part C: 1-5 done, 6 menus agent, 7-9 done, 10 crates (units-combat),
11 done, 12 done, 13 awaiting decision, 14-19 done, 20 done (SETCASH;
SETTECH already wrote 0x6b1328), 21 done (eliminations from the first
tick, every side), 22 done. Setup's 32 renderer draws and the skirmish
colour and house order are open.

Spec errata found while fixing (spec not edited): 3.4 TIMER coding and
the SHOWMESSAGE / SETFLAG fields; 3.7 CASUALTIES; 3.7 / 6.11 the
automatic outcome only in skirmish and network, the countdown re-armed
every undecided tick with MTPS, the map reveal only in network games,
the status refresh schedule; 6.5 the drip cancellation moving real
money; 6.6 units without a yard, sticky building availability (tech-9
yard test, a first dependency of -1 fails), the starport price freeze
and stock draws, LOWMONEY on real pools; 6.3 +0x24784 is buildings
created; 7.3.3 no concrete under a captured yard, the reveal centre;
7.3.4 the tick ends after 0x432fb0; 7.3.5 re-election by type id and the
last-starport cancellation.

## 3 (first). Findings ranked across all three parts

HIGH
1. SETFLAG targets the wrong condition (0x43bec2: condition[event+0x0f].value = event+0x08; port uses event->x, campaign.c:171-175). In all 252 shipped SETFLAG events it overwrites condition 0, so flag chains and "once only" guards break. Example: A1V1 never replaces a lost harvester, and guarded messages repeat every tick.
2. SHOWMESSAGE shows text id 0. The id is the dword at event+0x44 (0x43be88); the port reads +0x11 (mission_file.c:37, campaign.c:155). This affects all 146 mission messages, and S_CHATMSG is not played.
3. TIMER operators 0 and 3 are swapped (parse 0x43a3f9 / 0x43ab5c, evaluate 0x43bb64: 0 '>', 1 '<', 2 '=', 3 '%'). In the port (campaign.c:72-79) the 79 shipped "%"-timers fire every tick after their period and the 7 '>'-timers fire periodically. The spec table is wrong too.
4. CASUALTIES uses the wrong formula. The original (0x43b799..0x43b806) tests int(lost*100/killed)*0.01 > ratio, strictly, and with no kills compares lost against the ratio. The port (campaign.c:80-83) fires almost at once. Affects O7V1, O8V1 and O9V1/V2.
5. Campaign missions get the automatic win/lose. In the original CheckEvents runs it only in skirmish and network games and returns before it in campaign (0x43b9bf). The port runs it everywhere (campaign.c:181-202, 235), with a port-only hostile_seen gate.
6. Mission-end navigation is wrong. The port always opens SCORE (main.c:933-941). The original shows MVE_LOSE after a campaign loss, REPLAY_MISSION after a skirmish loss, and MVE_<HOUSE>_END after the mission 9 win (0x431b37..0x431e26).
7. Losing the construction yard removes all unit icons in the port (production.c:160). The original's unit pass still runs (0x4550c9).
8. Building icons stay available in the original while a yard stands (+0x24718, 0x454f12, 0x45507c). The port drops them when a prerequisite building dies.
9. When an icon disappears, the original refunds cost*progress/0x5a00 for the building record and for unit slots (0x4551c3..0x4552b2). The port refunds nothing (production.c:551-553) and keeps building units that are no longer available.

MEDIUM
10. Side status refresh: every side every 16 ticks, units and buildings on alternate ticks (0x43b5f4..0x43b624), plus 0x437390 at start and after load. The port refreshes each side every 128 ticks and every side each tick for the first 128 ticks (campaign.c:207-211). The port also skips dying objects.
11. 0x43cef0 is MISSING. A side with no base and only cloaked ground units has one decloaked; without this the mission can be unwinnable.
12. ALLEGIANCE does not call 0x457a20 (drop targets aimed at a side that became friendly or neutral; used by 28 events).
13. Crates: the explode crate is not implemented. Pick-up explosions and sounds are missing. The unit crate ignores MyVersionOfUnit. The hide crate does not re-reveal the own units and base (0x486e70, 0x487730).
14. Initial shroud: the port reveals a radius-7 circle at the view centre (port-only, main.c:428) plus one eighth of the units. The original reveals around every own unit and building (0x487730).
15. Sale end: the port zeroes the death countdown and removes the building in the same tick (building.c:778-782; original 0x432fb0 then return). The KNOWN-DIFFERENCES survivor entry is only partly true.
16. A new building does not take over foreign units standing on its cells (0x435880 → 0x456200; stale comment at building.c:281).
17. Capture (0x4565f0) differs in several ways: concrete is laid under a captured yard, the 0x4329c0 step is missing, spice is moved directly instead of through the drips, and the target and type counter are handled differently.
18. Turret state 4 (0x47f8b0) is not ported; state 4 and state 5 never fall back to state 2.
19. Starport prices are not frozen while an order is open (0x456cf7).
20. LOWMONEY rules differ (0x42eca4, 0x43eab1). Purchase and repair money tests count pending drips (credits_total) where the original uses real pools.
21. UpdateCashDrip cancellation moves real money between pools in the original (0x455790..0x4557d8). The port only shrinks the drips, so silos do not cap that income.
22. DEATHPREPPING is never announced (0x455328).
23. Saved games use the port's own format (ADR 0002), which is not listed in KNOWN-DIFFERENCES. The post-load steps of 0x4299c0 are not run.

LOW (selection)
24. INTERVAL fires one tick late in the original, so its period is timer+1 (0x43b70b).
25. The port draws an extra rand() every tick (world.c:333; the original only in network games). The palace and screen-shake calls run after ModelTickAll instead of before. Smoke emitters draw fewer rands and starport stock draws extra ones, so the random stream never lines up with the original.
26. The end countdown uses 25 instead of the measured MTPS. The map is revealed on a win outside network games (port-only). The tick cap 0x6b23d0 is not tested.
27. Bloom puff side is tick&7 and its y has no +16 in the original. Blooms start with puff count 4. Spread jitter draws y before x.
28. Plus the remaining items in parts A, B and C below: order 38 S_BUILDCONC heard from every side; MCV deploy hp and stray flags; set-primary keeps 0x10; re-election by type id; the last-starport loss cancels frigate deliveries; REINFORCE is dropped at queue time without a primary starport; skirmish colour reroll vs shuffle; SETCASH writes the starting-cash table.


## 2-5. Part A: building life cycle

```
Sub-area A: building record and life cycle (buildings-economy audit)
Port: /Users/excodes/Developer/projects/dune2000/src/core/building.c (+ orders.c, production.c, unit.c parts)
Method: text.asm read branch by branch for every function below; jump tables read from the PE.

== 1. Function table ==
addr | size | name | status | port file:line | notes
0x43dde0 | 1664 | ModelAddBuilding | PARTIAL | building.c:337-435 | see A1, A2, A6, A9; rest (record init, concrete hp formula, flag 0x8000, build-up test 0x70d5d8[tpl], primary slot jump table 0x43e410, yard one-shot anim, refinery harvester delivery, TidyMap, skirt) matches
0x43dc40 | 416 | LayConcrete | EXACT | building.c:162-187 | mask bit order, per-cell 0x435fe0 reveal before the tests, 0x13f8 / bit15 / bit11 / row 0 tests, +9 = 0 then rand%3 -> 0x28b/0x29f/0x2b3, owner bits 17..19 + 0x800 all match
0x435770 | 272 | GetBuildingOnConcreteCount | PARTIAL | building.c:190-203 | original also zeroes concrete wear (+9) on every FOOTPRINT (+0x50) cell; port does not. Port skips off-map cells (original has no bounds check)
0x435880 | 784 | claim cells | PARTIAL | building.c:267-294 | MISSING: foreign units standing on a solid cell (0x4a1e70 / 0x4a20a0 loop) are counted as lost (+0x24a08, +0x24a10[tpl]) and handed to the owner with 0x456200(..., keep=0). Port comment "handed over by the combat milestone" is stale: nothing does it. Flag write (& 0xffff7ff8 | side | 0x10), bit-28 drive-on cells (pad all but (1,1), heavy (0,2), light (2,1)), wall-origin bit 10 match
0x435fe0 | 96 | building shroud reveal | EXACT (as used in LayConcrete) | building.c:172 | reveal at (x + tpl[+0x87]>>6, y + tpl[+0x86]>>6), radius +0x0e. ModelAddBuilding's call is NOT reproduced: see A2
0x483a80 | 1648 | building tick | PARTIAL | building.c:738-860 | see A3, A4, A5, A7, A8; build-up, activity animation (counter reset, 0x20 one-shot, hp >= max/2), reload, decay (0x8000, hp > max/2, tick&15), age ((tick ^ index)&7, 0x1000 reset), target drop rules (unit null kept, state 17, 0x200004, carried non-air; building state 17; other kinds) match
0x483f96 | (in 0x483a80) | dying state | PARTIAL | building.c:706-736, 595-611 | barrel BARRELHIT: original has no SOLD/SILENT gate (port adds one); re-election 0x4568c0 is called always (port only when flag 0x80, equivalent since 0x4568c0 only acts on slots holding the index); see A4
0x484c70 | 960 | DestroyBuilding | EXACT | building.c:534-592 | sound at top-left tile, shake 10, 2*solid explosions (rand&3 col, rand&3 row until solid, rand&31 x, rand&31 y, rand&31 hold), debris (rand % 0x6cec49, rand&15+8, vx/vy ((rand&31)-16)<<13, z (rand&3)<<16, vz (-2-(rand&1))<<16, bullet flag 0x400), +0x3b=30, 0x2000 when noSurvivors, state 17, deselect: all in the same order. Port-only: early return when already dying (callers gate on +0x3b anyway)
0x47fa70 | 512 | SpawnSurvivors | EXACT | building.c:496-524, 477-494 | 0x200 / 0x2000 gates, 0x80000 set first, first template with unit +0x21 byte, count min(4, cost0/3/infantryCost), shared 20 attempts, success on attempt 20 not spawned, cell test 0x3e8, ModelAddUnit(side, inf, x, y, dx, dy, 0, 0). Port-only guard for infantry cost <= 0
0x47fc70 | 336 | survivor destination | EXACT | building.c:458-475 | rows max(y-1,0)..min(y+2,h-1) excl., cols likewise, 0x3f8 / 0x2000 test, write then rand&1, "changed" result
0x432fb0 | 32 | sold -> state 17 + 0x20000 | PARTIAL | building.c:778-782 | see A4 (port also zeroes the death countdown and does not end the tick)
0x4568c0 | 1056 | primary re-election + starport loss | PARTIAL | building.c:437-450, 600-606 | see A10, A11
0x457660 | 96 | first building of a type id (excluding index) | PARTIAL | folded into building.c:437-450 | original selects by TYPE ID (+0x88) and accepts a dying (state 17) building; port selects by kind and skips dying ones
0x435b90 | 128 | release wrapper | PARTIAL | building.c:595-611 | original decrements +0x245c1[type] here, i.e. at capture time for a captured building; port decrements when the old record is removed (1-2 ticks later). Skirt removal: match
0x435c10 | 448 | release cells | PARTIAL | building.c:304-335 | footprint: bit 15 back unless 0x400000, bit 10 cleared; solid: & 0xefffffef, | 0xe000 unless 0x400000; tidy 0x436360: match. Radar: original paints every released solid cell with the drive-on colour (16-bit 0x50f130, 8-bit 0x50ff6c), port recomputes the terrain colour (radar_set_pixel)
0x4361a0/0x4361d0 | 48/64 | wall-origin bit test | EXACT | building.c:214-217 | in-map test + bit 10
0x436210 | 260 | TidyMap | EXACT | building.c:205-219 | N=1 S=2 W=4 E=8; frame table read from jump table 0x436314: {0,3,4,5,2,12,13,9,1,11,15,8,6,7,10,14} = port WALL_FRAME
0x436360 | 160 | re-tidy 3x3 | EXACT (equivalent) | building.c:221-228 | original skips the centre and needs bit 10 on the neighbour; port re-tidies the centre too (same frame) and finds walls by solid mask: same result
0x436e40 | 288 | lay skirt | EXACT | building.c:245-264 | 0x269/0x289 (w2), 0x263/0x283 (w3), +row*20+col, rows y+h/32-2..
0x436f60 | 336 | remove skirt | EXACT | building.c:245-264 | 0x28b on concrete, else 0x4daca8[rand&7]
0x4327d0 | 240 | DoRepairs | PARTIAL | production.c:641-666 | see A12
0x43e910 | 208 | Sell | PARTIAL | building.c:862-880, orders.c:446-454 | see A13
0x43e9e0 | 32 | toggle repair | EXACT | orders.c:441-444 | xor 0x01, no other test
0x432fd0 | 976 | set primary (order 32) | PARTIAL | orders.c:428-440 | for yard, light, heavy, hi-tech, AT hi-tech and barracks the old primary loses 0x80 AND 0x10 (and bl,0x6f); WOR, starport, palaces lose only 0x80. Port clears only 0x80 -> old factory keeps its busy flag / activity animation
0x44018c | (ProcessOrder case 19) | order 38 place building | PARTIAL | production.c:279-300, orders.c:457-460 | see A14
0x43f160 | 208 | footprint free test | EXACT | building.c:85-98 | in-map + no 0x3f8 over footprint +0x50
0x4565f0 | 720 | capture | PARTIAL | building.c:882-938 | see A15
0x483380.. (state 30, in UpdateUnit) | - | MCV deploy building | PARTIAL | unit.c:1294-1332 | see A16
0x42b130 | 160 | MCV 3x3 area test | PARTIAL | building.c:100-111 | original refuses any 3x3 row < 1 (cmp edx,0x54095c): an MCV on map row 1 cannot deploy; port allows it
0x40fda0 / 0x410410 | 784 / 112 | cursor placement (near test) | EXACT for the near-own-building/concrete part (rows/cols +-2, row 0 ignored, footprint mask) | interface/interface.c:137-187 | cell part and 0x4100b0 not re-read (interface auditor's area)
0x47ea70 | 880 | building guard | not audited in depth (combat) | building.c:639-685 | phase test in the tick: original requires template +0x0c (primary weapon) != 0xff, port tests +0x0f is_turret: identical on shipped Templates.bin (only templates 23-25, 29-31 have either)
0x47f8b0 | 208 | building attack unit (state 4) | DESCRIBED | building.c:843-845 -> building_guard | see A7
0x47f980 | 240 | building attack building (state 5) | PARTIAL | building.c:689-704 | return 0 -> SetState 2 not modelled (see A7)
0x47f370 | 96 | building attack tile (state 6) | PARTIAL (combat) | building.c:849-855 | dead in v1.03 (no setter) per spec
0x4863a0 | 32 | building SetState | EXACT (inline) | various | refuses once 17; port guards each writer

== 2. Findings ranked by player-visible impact ==

HIGH
(none found in this sub-area)

MEDIUM
A4. Sale end during a death countdown, and the normal sale removal tick (0x483cc7..0x483cf5, 0x432fb0; port building.c:778-782).
  Original: flag 8 without 0x20000 -> 0x432fb0 sets state 17 + 0x20000 and the tick RETURNS; the death countdown (+0x3b) is untouched, so a building destroyed during its sell animation keeps counting down (explosions, survivors at 25) and is still refunded at removal.
  Port: sets SOLD and forces death_countdown = 0 and continues the same tick, so state_dying removes it at once. Effects: (a) every sale removes the building one tick earlier than the original; (b) a building destroyed mid-sale whose sell counter reaches 1 first is removed immediately, skipping the rest of its death countdown and the second survivor batch.
  => docs/KNOWN-DIFFERENCES.md entry "second survivors after a sale" ("The port does the same") is only true when the death countdown reaches 25 before the sale ends.
A1. Foreign units on newly claimed cells are not handed over (0x435880 loop 0x43592d..0x435a14, calls 0x456200; port building.c:281 comment). Seen when a captured repair pad / factory has an enemy unit on its drive-on cells, or a pre-placed building overlaps a unit: original converts the unit to the new owner and counts it as lost; port leaves it.
A15. Capture (0x4565f0; port building.c:882-938):
  - ModelAddBuilding is called with noExtras=1, which in the original also suppresses LayConcrete for a captured construction yard (0x43deb8); port's building_spawn ignores noExtras for concrete, so capturing a yard lays new concrete (tiles change, rand drawn).
  - Original calls 0x4329c0 (cash drip step + silo capacity for every side) inside the capture: an extra drip step / S_MONEYTICK that tick; port does not.
  - Spice transfer: original AddSpice(captor) and TakeCredits(victim) (booked on the victim's drips, refused as a whole if unaffordable); port subtracts victim->spice directly.
  - The copied record keeps the old target (+0x2c/+0x3c) and only then SetState 2; port clears the target. The 0x4a2390 call for a selected building is not modelled.
  - Victim's +0x245c1[type] is decremented at capture time in the original (0x435b90), port at removal.
A7. Building state 4 (0x47f8b0) is not ported: port runs building_guard in state 4. Original: target unit must be kind 1 and not state 17; range test uses the unit's tile +0x4a/+0x4b and its AIR flag (0x40) as the 4th argument of 0x47f420; out of range -> return 0 -> building state 2; reloading -> wait. Port: pixel/32 tile, air flag always false, and when the ordered target is out of range it searches for a new target and stays in state 4 (so it searches every tick, not on its phase tick). State 5 (0x47f980): a false return also drops to state 2 in the original; port stays in state 5. The air-flag argument is also passed as false in the port's guard path (combat auditor should confirm in 0x47ea70).

LOW
A2. Shroud reveal of a new building (0x43e28c -> 0x435fe0(tpl, x, y)): centre is (x + width_px/64, y + height_px/64). Port uses the solid-mask midpoint x + (far_x - x)/2: for 2-tile-wide/high buildings the circle is one tile up/left of the original's.
A3. Smoke emitters (0x483d6a..0x483eb7): the original draws TWO rands per emitter every pass (period test, then the 1/128 clear test) regardless of the emitter bit, hp or timer. Port skips the second draw when the bit is clear (continue), when hp > max/2 (short-circuit) or when timer >= 50. Only the RNG stream differs (everything after the smoke in the tick sees other numbers).
A5. Sell-survivor trigger order: original decrements the sell counter first and sets 0x40000 after the target check (0x483c17), then spawns (0x483c78) and clears 0x40000; port tests counter/3 == frame before the decrement, so survivors leave one tick later and the sell-branch RNG draws move relative to the target check.
A8. Port resets a building to state IDLE when its target is dropped (building.c:831); the original only clears +0x2c (state handlers then fall back). Port-only.
A9. ModelAddBuilding: "ReachedUnitLimit" message (0x43e3de, 0x40cf30) not shown; side +0x24784 (buildings ever created, read only by the debug overlay 0x40d5ca) not incremented - see spec correction below.
A10. 0x4568c0 / 0x457660 re-election: by template TYPE ID, first match excluding the dying index, dying buildings accepted; port by kind, dying skipped. Differs only with several same-kind buildings dying together.
A11. Losing the last starport (0x456ba0..0x456bc7): original also clears +0x262a5 and cancels every queued kind-2 (frigate) delivery (active byte = 0), i.e. paid starport purchases and pending REINFORCE events are lost. Port only refunds unpurchased picks (production_starport_refund); queued frigate deliveries survive.
A12. DoRepairs (0x4327d0): affordability uses the real pools spice+cash (0x43285d); port credits_total() includes both drips. When a repair brings hp to max the original clears flag 0x01 at once (0x432891); port clears it on the next pass (8 ticks). Port-only fallback BUILDING_REPAIR_VALUE when the var is <= 0.
A13. Sell (0x43e910): no refusal for an already selling / removing building (a second sell restarts the counter); immediate removal (no frames) does not deselect; the SELL voice is played inside 0x43e910 only after the entered/dying checks pass and only for the local side and non-walls. Port: refuses repeat sells (port-only), deselects in both cases, and orders.c:451 announces MESSAGE_SELL even when building_sell refused (entered or dying building).
A14. Order 38 (case 19, 0x44018c): original uses the order's template directly, does not check that the build record is complete or matches, clears the record BEFORE ModelAddBuilding (a unit-limit failure loses the building), plays S_BUILDCONC only for the local side. Port: requires record type == order type and progress complete (port-only), keeps the record on spawn failure, and plays S_BUILDCONC for every side (production.c:288 has no local-side test) -> the player hears the opponent's concrete.
A16. MCV deploy (0x48346a..0x483587): building hp = (float)(unitHp / unitMaxHp) * template max hp (template +0x00, overriding the concrete adjustment), truncated by 0x4acdb0; port multiplies the already concrete-adjusted hp in integers. The original's `or edi, 0x600000` at 0x483575 is on the MCV UNIT flags; the port additionally ORs 0x600000 (HAS_SKIRT | NO_CONCRETE) into the new BUILDING's flags (unit.c:1327) - a misreading; inert today because those runtime bits are never read (template flags are used), but wrong data in the record and in saves. MCV on map row 1: see 0x42b130.
A17. Set primary (0x432fd0) does not clear 0x10 on the old primary for yards/factories/barracks (table above).
A18. Cell release radar colour (0x435c10): original paints the drive-on colour on every released solid cell; port shows the terrain colour.
A19. 0x435770 also resets concrete wear (+9) on the new building's footprint; port does not, so worn slabs under a new building keep their wear.

== 3. Port-only behaviour ==
- building.c:541 early return in building_destroy when already dying.
- building.c:729 barrel damage gated on !SOLD && !SILENT (original: none).
- building.c:767 activity rate 0 -> 1 guard; building.c:387 solid==0 guard; building.c:508 infantry cost guard; capture capacity 0 guard (original divides by zero).
- building.c:831 state reset to IDLE on target drop.
- building.c:868 refusal of a repeated sell.
- production.c:285 completeness/type check on order 38; record kept on spawn failure.
- production.c:654 BUILDING_REPAIR_VALUE fallback.
- unit.c:1327 HAS_SKIRT|NO_CONCRETE written into the deployed yard's flags.
- unit.c:1311 deploy failure returns (original loops warning "Cannot find correct construction yard" for ever).
- building.c:92/169/198/254/313 map-bounds checks the original lacks (no visible effect on legal positions).

== 4. Corrections ==
- docs/KNOWN-DIFFERENCES.md, "second survivors after a sale ... The port does the same": not fully - the port zeroes the death countdown when the sale completes (building.c:781), so the second batch is lost whenever the sale ends before the countdown reaches 25 (A4).
- Spec 6.3: side +0x24784 is "buildings ever created" (incremented by ModelAddBuilding 0x43de19 and again by state 23 capture 0x482509; read only by the debug overlay 0x40d5ca next to +0x24780 units created), not "buildings captured". Port side.h:99 inherits the wrong name.
- Spec 7.3.3 step 2: LayConcrete for a construction yard only when noExtras == 0 (0x43deb8); step 3: 0x435770 also zeroes byte +9 on footprint cells; step 6: the reveal is x + tpl[+0x87]/64, y + tpl[+0x86]/64.
- Spec 7.3.5: 0x4568c0 elects by type id (+0x88) via 0x457660, accepts dying buildings, and on the last starport also clears +0x262a5 and every kind-2 delivery; 0x435c10 paints released cells with the drive-on radar colour.
- Spec 7.2.2 order 32: old primary loses 0x10 as well for slots 0..5.
- Spec 7.3.4 step 6: after 0x432fb0 the tick returns at once (0x483cef).
- Port comment building.c:281 ("handed over by the combat milestone") is stale.
```

## 2-5. Part B: production, credits, power, starport

```
Sub-area B: production, credits, power, starport (buildings-economy audit)
Port files: src/core/production.c (P), credits.c (C), side.c (S), delivery.c (D)
Original read in text.asm branch by branch; data via tools/rd.py and Templates.bin.

FUNCTION TABLE
addr | size | name | status | port file:line | notes
0x42e650 | 2240 | ProductionTick | PARTIAL | P:544-639 | building/unit/upgrade slices, completion voices and the four local messages match in formula; differences: (1) port drops a building record whose type left the buildable set with refund 0 (P:551-553), the original never tests this here (the refund happens in 0x454d70, see below); (2) held unit slot: original clears factory flag 0x10 and does nothing (0x42e820/0x42eef6), port sets BUILDING_FACTORY_BUSY before the hold test (P:577) so a held unit keeps its factory animating; also a complete record on hold never spawns in the original, port spawns it; (3) spawn: original clears the slot right after ModelAddUnit whatever it returns (0x42edbf, 0x42eea3: unit lost and paid when the pool is full), port keeps the slot until a unit exists (P:604); (4) LOWMONEY is raised here only when the local side's REAL spice+cash == 0, flag 0x50eff0, re-armed at >= 100 (0x42eca4..0x42ed0e); port raises it when any build slice payment fails (also with money left but less than the slice) and re-arms only after a successful payment (P:220-227); (5) NEWOPTIONS is decided here once per tick by comparing the building icon count +0x260b4 with +0x260b8 OR the unit icon count +0x261ac with +0x261b0 (0x42eb8a..0x42ebec); port announces inside the recompute when buildings+units total grew (P:187) - a lost unit icon plus a gained building icon is silent in the port, voiced in the original; (6) slice rounding: original accumulates the paid fraction as a float32 running total (+0x26524, fst dword) and truncates with _ftol; port keeps a double remainder (P:216-218) - a slice can differ by 1 credit at rounding edges; (7) loops sides < side count 0x7942d0 (inactive included); port active sides only.
0x42e550 | 128 | palace item charging | PARTIAL | P:325-337 | original walks the unit ICON list +0x261b4 in icon order (template order of the buildable pass) and calls 0x43cf80 for kinds 9/10/4/12; port walks buildable_unit[] by type id: slot assignment order can differ. Runs before ModelTickAll in the original (tick order is the parent's item).
0x43cf80 | 576 | order 39 unit pick | PARTIAL | P:339-376 | money tests use REAL spice+cash (0x43d03b, 0x43d154); port uses credits_total incl. drips (C credits.h:33) - a pick right after spending (drip pending) holds+LOWMONEY in port, builds in original, and vice versa with pending income. Resume voice (0x43d182) is played for palace items too (no kind test on that path); port suppresses it (P:353). Full queue: original warns and runs past slot 10 (defect), port refuses.
0x42afb0 | 256 | CanUnitBeBuilt | EXACT | P:308-323 |
0x43d1c0 | 288 | order 40 unit cancel | EXACT | P:378-393 | 8-slot search reproduced.
0x43da00 | 304 | order 36 building pick | PARTIAL | P:233-254 | money test on real pools (0x43da45) vs port credits_total incl. drips. Record stores the template index in the original, the type id in the port (equivalent while the house version is stable).
0x43db30 | 272 | order 37 building cancel | PARTIAL | P:262-277 | refund cost taken from the record's own template (0x43dbc6); port looks it up through buildable_building[type] and refunds nothing when the type is no longer buildable (P:271-274).
0x43ed70 | 320 | order 45 upgrade pick | PARTIAL | P:395-417 | real-pool money test vs credits_total.
0x43eeb0 | 240 | order 46 upgrade cancel | PARTIAL | P:419-434 | original defect not reproduced: the refund reads the upgrade level at +0x24544[TEMPLATE index] (edi = template, 0x43eee2), not at the type, so the refund is priced at cost[0x24544[tpl]+1] (normally cost[1]); port uses the type's real level. Not in KNOWN-DIFFERENCES.
0x42b0b0 | 128 | can upgrade | EXACT | P:766-774 |
0x454d70 | 1536 | BuildableSet | PARTIAL (major) | P:141-190 | (a) units are evaluated WITHOUT a construction yard: the yard flag (a building with tech byte +0x10 == 9, i.e. the yards) only zeroes and skips the building pass (0x454f0a, 0x454ffa); the unit pass 0x4550c9 always runs. Port returns before both passes (P:160): losing the yard removes every unit icon; (b) building availability +0x24718[template] is STICKY while a yard exists: it is zeroed only at CreateSide (0x454b2a) and when there is no yard (0x454f12); the pass only sets 1 (0x45507c). Port rebuilds from scratch (P:153-158), so losing a prerequisite (windtrap, barracks, ...) removes building icons the original keeps; (c) builds whose icon left the list are refunded cost*progress/0x5a00 to cash and cleared: building record (0x4551c3..0x455216, level-0 cost) and every unit slot of a lost unit icon (0x455260..0x4552b2); port has no refund here: the building record is cleared later with refund 0 (P:551-553) and unit slots of a lost icon keep building; (d) DEATHPREPPING voice for the local side when the Death Hand template 0x6cec2b appears in the unit icons (0x4552ca..0x455358): MISSING (MESSAGE_DEATH_PREPPING is defined, never raised); (e) also computes the side base box +0x262e8..+0x262eb (0x454e27..0x454ff4: building tiles extended by 2, clamped; unit tiles when the box min is 0,0) - see corrections; (f) thumper/kind-14 worms-option test sits inside the multiplayer-only branch (0x455148), port tests it for every template (P:179); (g) house masks from every building in the list (dying ones included); port drops types whose count reached 0 (P:128).
0x455560 | 64 | clear icon lists | N/A in this form | P:153-158 | port keeps type-indexed arrays instead of icon lists.
0x4555a0 / 0x4555f0 | - | add building / unit icon | DESCRIBED | P:169,181 | icon order = template order in the original; port has no ordered list (sidebar order is the interface's business).
0x455370 | 288 | MyVersionOfBuilding | PARTIAL | building.c:50 | last matching house else first: matches; flag 1 first returns a template of the type already in the icon list (0x4553b2..0x4553df); port ignores the flag (same result in practice).
0x455490 | 208 | MyVersionOfUnit | EXACT (same rule) | building.c:65 |
0x42a840 | 80 | speed percent | EXACT | C:92, P:29 | network handicap branch not ported (network deferred).
0x42a890 | 80 | cost percent | EXACT | C:86 |
0x42aa90 | 48 | unit cost | EXACT | P:34 |
0x42aac0 | 64 | building cost | EXACT | P:39 |
0x42a9f0 | 160 | building build factor | EXACT | P:71 | counts kind-2 buildings in the list (dying included); port uses buildings_of_type.
0x42a8e0 | 272 | unit build factor | PARTIAL | P:79-117 | the extra high-tech count is one-way: only factory type == special 0x6cec1e (11) also counts type 0x6cec1d (12) (0x42a950..0x42a961); port counts the other high-tech type in both directions (P:84-97). Only matters with both kinds owned (capture).
0x42ab00 | 1056 | factory lookup | EXACT | P:445-542 | route table, mask test, exit test and list fallback match; port bounds-checks the exit tile.
0x455640 | 112 | TakeCredits | EXACT | C:10 |
0x4556b0 / 0x4556d0 | 32+32 | AddSpice / AddCash | EXACT | C:25,30 |
0x4556f0 | 560 | UpdateCashDrip | PARTIAL | C:48-63 | opposite-signed drips: the original MOVES real money between the pools (0x455790..0x4557d8: e.g. cash drip -a, spice drip +b: real cash -= min, real spice += min) so pending income lands in the silo-limited spice pool; port only shrinks both drips (C:50-55), leaving more as cash, which silos do not cap. S_MONEYTICK is queued once per non-zero pool (twice when both move), port once. Cash moves before spice (order irrelevant).
0x4329c0 | 192 | silo capacity (+drip for all 8 sides) | PARTIAL | C:65-84, world.c:350-351 | overflow with a NEGATIVE spice drip: original sets drip += spice - capacity (0x432a54) keeping spice+drip, port leaves the drip (C:80-82). Runs for all 8 sides; port active only.
0x455920 | 256 | power | EXACT | P:711-737 |
0x4328c0 | 256 | power for 8 sides + voices | EXACT | P:684-709 | ratio stored for the 8 sides (port: active ones); +0x245b4 is written by the power bar draw in the original, by the tick in the port (same values).
0x42a7f0 | 80 | side owns kind | EXACT | P:669 |
0x4327d0 | 240 | DoRepairs | PARTIAL | P:641-666 | affordability on REAL pools (0x43285d), port incl. drips; the TakeCredits result is ignored, hp is added anyway (0x432877); at full hp after a pass the flag is cleared at once (0x432891), port one pass (8 ticks) later; port falls back to 12 when the var is <= 0 (port-only); side = tick&7 also when it equals the side count (ja).
0x456ce0 | 304 | starport prices / stock | PARTIAL | P:776-804 | (a) when the price timer reaches 0 while ANY starport item is ordered (+0x24268[0..59] != 0) the routine returns at once: prices frozen, stock timer not run (0x456cf7..0x456d00); port missing - prices change under an open order and unpick refunds the new price; (b) stock: rand is drawn only for offers with stock < 5 (0x456db4 before 0x4302d0); port draws for every offer, then tests (P:798) - extra RNG draws; (c) var == 0 divides by zero in the original, port guards (shipped values never 0).
0x4576c0 | 544 | ISideList (offers, upgrade slots, reset) | PARTIAL | P:743-764 | offers in TEMPLATE order of the first template with +0x25 per type id, then MyVersionOfUnit(type,0); port in type-id order testing +0x25 on the house version. Upgrade slots hold the house-version TEMPLATE (0x457862), port holds type ids. Also zeroes counts, stock and prices (port relies on world_start's zeroed side).
0x43ea00 | 256 | order 41 starport pick | PARTIAL | P:813-825 | LOWMONEY voice for the local side when TakeCredits fails (0x43eab1..0x43eae9): MISSING in port.
0x43eb00 | 112 | order 42 unpick | EXACT | P:827-835 |
0x43eb70 | 400 | order 43 purchase | PARTIAL | P:849-871 | (a) no primary starport: original calls 0x4579e0 = AddCash(total) and zero total only - counts and stock stay (0x43eb9e); port unpicks everything (returns stock, clears counts); (b) delivery x,y = 0 (target chosen at arrival), port stores the starport tile at purchase (D launch uses the dock at arrival anyway); (c) total +0x24540 is not reset on purchase (spec 6.6 defect), port keeps starport_order_total too but its refund (P:837) never uses it, so the repeat refund on a later starport loss is not reproduced; (d) +0x262a4 = 0 at entry not modelled.
0x43ed10 | 96 | order 44 cancel | EXACT | P:844 |
0x4579e0 | 48 | starport refund | DESCRIBED | P:837-842 | original refunds the stored total and clears only the total; port refunds per item and returns stock (see 0x43eb70).
0x43bb9f / 0x43bbba | (in 0x43bb80) | DEPLOY / REINFORCE queueing | PARTIAL | campaign.c:102-116, D:57-79 | REINFORCE is dropped when the side has no primary starport (+0x260a6 == 0xffff, 0x43bbab); port queues it and at due time refunds open starport picks and drops it (D:200-204) - a starport built meanwhile gets the frigate in the port only. Full table: original runs past slot 10 (defect), port refuses.
0x456e10 | (deliveries) | slot handling / timing | not re-audited beyond add path | D:175 | parent / units auditor.
0x454c40 | 32 | starting cash | EXACT | world.c:254 |
0x4548b0 | 912 | CreateSide | PARTIAL | S:5-28 | stat/flag resets (+0x245b4 = 0xffff etc.) partly in world_start; not re-verified field by field.
0x454c60 / 0x454c80 / 0x454cd0 | 32/80/160 | pool pop / link / free | EXACT | S:30-74 | LIFO free list both sides.

FINDINGS RANKED BY PLAYER-VISIBLE IMPACT
HIGH
1. Losing the construction yard removes all unit production in the port (P:160); the original keeps unit icons (0x4550c9 runs regardless of the yard). Factories stay usable in the original.
2. Building icons are sticky in the original while a yard stands (+0x24718 only cleared at side creation / no yard, 0x454f12, 0x45507c); the port drops them when a prerequisite building dies (P:153-182).
3. No refund when a build's icon disappears: original refunds cost*progress/0x5a00 for the building record and for every unit slot of a lost icon (0x4551c3..0x4552b2); port clears the building record with refund 0 (P:551-553) and keeps building lost units.
MEDIUM
4. Starport prices frozen while an order is open (0x456cf7): missing; prices can move between pick and unpick, unpick refunds the new price (P:776-835).
5. LOWMONEY rules differ: original = local REAL pools exactly 0, one-shot flag 0x50eff0 re-armed at >= 100, plus on starport pick failure; port = any failed build slice, no starport-pick message (P:220-227, P:813-825).
6. Pick/repair money tests use real pools in the original, pools + drips in the port (0x43d03b, 0x43da45, 0x43ede1, 0x43285d vs credits_total).
7. UpdateCashDrip cancellation moves real money into spice (silo-capped) in the original (0x455790..0x4557d8); port cancels drips only (C:50-55), so with full silos the port keeps income the original would destroy.
8. DEATHPREPPING never announced (0x455328): MISSING.
LOW
9. Held unit keeps its factory animating in the port (P:577 vs 0x42eef6); completed-but-held unit spawns in the port only.
10. Unit slot cleared even when ModelAddUnit fails in the original (0x42edbf); port retries.
11. Starport stock draws rand only for offers below 5 (0x456db4): port draws extra numbers (RNG stream drift).
12. NEWOPTIONS compares building and unit icon counts separately (0x42eb8a); port compares their sum.
13. REINFORCE without a primary starport is dropped at queue time (0x43bbab); port drops at due time.
14. Upgrade-cancel refund level read at the template index (0x43eee2), original defect not reproduced and not recorded.
15. Purchase without a starport keeps counts/stock and refunds only the total (0x43eb9e, 0x4579e0); the repeat-refund defect of the never-reset total is not reproduced.
16. Silo overflow with negative spice drip (0x432a54); repair flag cleared one pass later (0x432891); one-way high-tech factory count (0x42a950); float32 running total for slices (0x42e709).

PORT-ONLY BEHAVIOUR
- P:551-553 clearing a building record whose type is not buildable, refund 0.
- P:654 BuildingRepairValue fallback 12 when the var is <= 0.
- P:788 guard against starport variation 0 (original divides by zero) - not recorded in KNOWN-DIFFERENCES.
- P:375, D:78 refusing a full unit queue / delivery table (original overruns its tables) - not recorded.
- P:837-842 refund that returns stock and clears counts (original refunds the total only).
- side->low_money_announced per side (original one global flag 0x50eff0 for the local side).

CORRECTIONS TO KNOWN-DIFFERENCES / SPEC
- KNOWN-DIFFERENCES "unverified - the side's base box (+0x262e8..0x262eb)": the original updates it in BuildableSet 0x454d70 (0x454e27..0x454ff4): min/max over buildings of tileX-2 .. tileX+width/32+2 and bottomTile-height/32-2 .. bottomTile+2, clamped to the map; when the minimum is (0,0) it is rebuilt from the unit tiles (x..x+1, y..y+1). +0x262e8 = top y, +0x262e9 = bottom y, +0x262ea = left x, +0x262eb = right x. It is therefore refreshed on every BuildableSet call (building added/removed, upgrade, start), not every tick.
- FR NON STEALTH entry: confirmed by 0x42ab00 (type tests 0x42ab33..0x42ac44).
- Spec 6.6 "without a construction yard nothing is buildable" is wrong for units (only buildings); spec does not say that building availability is sticky.
- Spec 6.5 UpdateCashDrip "opposite-signed drips cancel" omits that the cancellation transfers real money between the cash and spice pools.
- Spec 6.6 starport: add the price freeze while an order is open and that stock rand is drawn only below 5.
- Spec 7.2.2 order 46: the generator passes the template (0x42e1a4), order 45 the type (0x42c936); the cancel's refund level indexes +0x24544 by template.
```

## 2-5. Part C: world, mission script, campaign flow, specials, shroud, saves

```
PART C: world tick, clock, random numbers, mission script, outcome, campaign flow, specials, shroud, radar, saves, map loading, skirmish set-up

Function rows (addr | size | name | status | port file:line | notes)
0043183c | (in GameLoop) | one model tick | PARTIAL | src/core/world.c:330-372 | per-tick rand() 0x4302d0 is drawn only when network flag byte 0x794154 is set (0x43186b); the port draws it every tick (world.c:333) and never uses it. Order: original runs 0x42e550 (palace items) and 0x42e500 (screen shake, draws rand) BEFORE ModelTickAll 0x432a80; the port runs them after model tick, repairs, power and the shroud pass (world.c:355-362). 0x43cef0 not called (MISSING). Elimination 0x4342e0 runs after the phase-side work in the original, inside the event check in the port. Particles 0x445770 at frame end (0x431e59) in the original.
00432a80 | 32 | ModelTickAll | PARTIAL | world.c:343-352 | original: orders, ModelTick, DoRepairs, power (all sides), drip+capacity (all sides) as separate passes; port interleaves repairs/power/drip/capacity per side (no RNG involved, effectively equivalent).
004303c0 | 8848 | GameLoop prologue/epilogue | DESCRIBED | src/main.c:330-431, 909-942 | rebuilt around SDL; initial reveal differs (see 00487730); mission-end navigation differs (see 00431990).
00432650 | 384 | main (state machine) | N/A | src/main.c | replaced by the SDL main loop.
00431990.. | (in GameLoop) | win/lose handling and mission end | PARTIAL | src/core/campaign.c:236-243, src/main.c:909-942 | countdown = SinglePlayerDelay x measured MTPS (word 0x6b2398) set every tick while undecided; port uses constant 25. Campaign loss -> MVE_LOSE (0x431dd0), skirmish loss -> REPLAY_MISSION (0x431dff, or restart when 0x79413c), win of mission 9 -> MVE_<HOUSE>_END with mission byte 10 (0x431b37..0x431b89); the port always opens SCORE / SCORE_SINGLE. Map reveal 0x434260 at the end only in network games (0x431aee, inside the 0x794154 branch); the port reveals on every win (campaign.c:240).
0043b5f0 | 1424 | CheckEvents | PARTIAL | campaign.c:204-244 | see findings 1-6.
0043bb80 | 976 | event executor | PARTIAL | campaign.c:112-179 | SETFLAG / SHOWMESSAGE / ALLEGIANCE / REINFORCE / SETCASH differ (findings).
0043cd00 | 336 | side status flags | PARTIAL | campaign.c:27-48 | mode 1 = units, mode 0 = buildings, called for side (tick&15)>>1, mode tick&1; no dying-state filter in the original (port skips dying units and buildings); category bits 0x6b0db8 not modelled.
00437390 | 32 | refresh all side status | MISSING | - | port refreshes every side every tick during the first 128 ticks instead (campaign.c:209-211, port-only); not called after load either.
0043cef0 | 128 | expose a cloaked last unit | MISSING | - | side tick&7 with no base: when every ground unit is cloaked (bit 2) and at least one exists, the first one is decloaked (0x487800). Without it a side left with only cloaked units can never be found.
004342e0 | 64 | elimination order | PARTIAL | campaign.c:228-234 | original assigns to every side (active or not) without base and units from the first tick; port: active sides only, only after tick 128.
004342b0 | 48 | assign elimination index | EXACT | campaign.c:232 |
00457a20 | 96 | drop targets on a side | MISSING | - | called by ALLEGIANCE when the new value is 0 or 2.
00436700 | 480 | MapTick (blooms, crates) | PARTIAL | src/core/specials.c:117-161 | bloom puff explosion: side argument is tick&7 (0x43684e; the active-side search result is unused), y is y*32 with no +16 (0x436844); port uses next active side and the tile centre. Crate creation gate uses 0x540ba8 only (see crates).
00436450 | 64 | add random crate | PARTIAL | specials.c:49-66 | lifetime 0x1388 = 5000 matches; count 0x540ba8 = NumberOfCrates x players when CratesPerPlayer (0x4325fb..0x43263d); port ignores CratesPerPlayer (0 in shipped VARS.BIN, so no visible effect).
00436490 | 224 | random crate cell and type | EXACT | specials.c:49-64 | draws x, y, roll in the same order; thresholds 0x4dafd0.
00436570 | 144 | add special entry | EXACT (spot) | specials.c:31-47 |
00436ba0 | 512 | spread spice (bloom burst) | PARTIAL | specials.c:87-110 | pixel jitter: original draws the y jitter first, then x (0x436d03, 0x436d1e); port x first. Start side = 4th argument, which MapTick never pushes (stale stack, original defect); port starts at the local side.
00436da0 | 160 | bloom reset | EXACT | specials.c:74-85 |
00486e70 | 1440 | crate / bloom pick-up | PARTIAL | specials.c:201-261 | type 1 (explode: EX 0x6cec52 + bullet 0x6cec2f via 0x485530) not implemented; pick-up explosions/sounds for cash 0x6cec4e, reveal 0x6cec4d, hide 0x6cec4f, stealth 0x6cec50 missing; unit crate draws rand%24 as a TYPE id mapped through MyVersionOfUnit 0x455490 (0x487122..0x48712c), port uses it as a template index with no house version; hide crate re-reveals own units and buildings through 0x487730 (0x4870e2), port only re-shrouds.
00487410 | 144 | stealth crate | DESCRIBED | specials.c:241-255 | from spec text; not compared.
00436040 | 288 | RevealShroud | EXACT (spot) | src/core/shroud.c reveal_circle | radius >= 8 warns and runs on in the original; port clamps to 7.
004349d0 | 752 | shroud edges | EXACT (spot) | shroud.c recompute_edges | table verbatim; radar copy condition equivalent.
00434260 | 80 | reveal whole map | EXACT | shroud.c reveal_all | original writes 0, port variant<<4 (nibble tests make it equivalent).
00434cc0 | 208 | unit shroud pass | EXACT | src/core/unit.c:2268-2286 |
00487730 | 144 | full reveal for a side | MISSING | src/main.c:428-430 | original: 8 unit passes + reveal around every own building at mission start, after a load and after the hide crate. Port at start: one radius-7 circle around the view centre (port-only) + one eighth of the units.
00435fe0 | 96 | building reveal | EXACT (spot) | src/core/building.c:418 |
0044b040/0044b090/0044b220/0044b0f0/0044b190 | 80/96/336/160/144 | radar set-up, colours, rebuild, set pixel | EXACT (spot) | src/core/radar.c | colour priority building > spice (0x700000) > sand > drive-on > rock checked.
004295e0 | 992 | SaveGame | MISSING (substituted) | src/core/save_game.c | port writes its own image (magic D2KSAVE, sizeof(World)); ADR 0002, not listed in KNOWN-DIFFERENCES.
004299c0 | 1664 | LoadGame | MISSING (substituted) | save_game.c:21-33, main.c:839 | original clears win/lose, re-runs 0x437390, 0x487730, resets shown power 0xffff; port restores the raw image.
0042a280 / 0042a040 | 304 / 576 | pointer <-> index conversion | N/A | - | port uses indexes.
00437500 | 1584 | LoadObjectives (.MIS) | EXACT (layout) | src/data/mission_file.c:13-63 | trailing 0x2b4 message ring (0x1072e) ignored; zero in every shipped mission. Multiplayer overrides 0x437a5b..0x437acf done in skirmish.c.
00437b30 / 00437c00 / 00439ef0 / 0043ab80 | 208 / 8572 / 3216 / 2576 | text-form mission parser | N/A | - | retail reads the compiled .MIS only. (Parse table 0x43ab48/0x43ab5c gives the TIMER operator coding, see finding 3.)
004343a0 | 1584 | LoadMapData | DESCRIBED | src/data/map_file.c | binary path equivalent; size > 128 only warns in the original, port rejects; text GetMissionSetup path N/A.
004526b0 | 2928 | place map objects / specials | PARTIAL | world.c:125-215, skirmish.c | bloom entries are created with puff count 4 (push 4 at 0x4527f8), port 0; skirmish colour pick and house draw order differ (see skirmish).
0045f900 | 2080 | LoadCampaignInformation (text) | N/A | - | retail reads campaign.uib; port campaign_parse (mission_file.c:86-117) matches the 260-byte record.
0043c870 | 1168 | vars reader | EXACT (layout) | src/data/game_tables.c:43-77 | offsets agree with 0x6b1378 uses (0x6b13b0, 0x6b13b9, 0x6b13ba).
skirmish set-up (0x432484..0x432642, 0x452c98..0x4531a6) | - | houses, colours, flags, units | PARTIAL | src/core/skirmish.c:31-183 | colours: original rerolls rand&7 per player until not 4/7 and unique (0x4324e8..0x4325dc); port Fisher-Yates shuffle (different RNG draw count/order). Computer houses rand%3 at 0x452cfa after copying the opponent record; port draws them before the flag pick but after the colour shuffle. Computer cash 7000/10500/14000 by difficulty matches 0x437aa6..0x437ac0.
00443920 | 384 | rebuild tick schedule | PARTIAL | src/core/game_clock.c:30-55 | 0x6b23d0 = (int)rate is the per-second tick cap tested before every tick (0x431826..0x431836); the port counts ticks_this_second but never tests it. Otherwise equivalent (float vs double accumulation).
00443aa0 | 80 | read schedule | EXACT | game_clock.c:57-68 | network pulse wait N/A.
004438a0 | 128 | SetGameSpeed | N/A | - | network order wrapper; speed set from the options page.
004302d0 / 004ae050 | 16 / 16 | rand / srand | EXACT | src/core/rng.h | seed from time() (0x42ff65) vs platform ms: both non-deterministic.
0044f060 (part) | - | Setup random tables | PARTIAL | world.c:39-41 | original draws 64 for 0x789050 then 32 more for 0x4fc9e0/0x4fb930 (0x44f327..0x44f373); port draws the 64 only (renderer tables belong to graphics).

Ranked findings
HIGH
1. SETFLAG writes the wrong condition. 0x43bec2: condition[event +0x0f (side byte)].value = event +0x08. Port uses event->x (campaign.c:171-175, commented "assumption"); x is 0 in shipped missions, so every SETFLAG overwrites condition 0 instead. 252 SETFLAG events in the 54 missions; every "once only" guard and every flag chain breaks. Example A1V1: E2 sets flag 11 when a harvester exists, E0/E1 deliver a replacement harvester and clear it: never happens in the port, and messages/allegiance guarded by a flag repeat every tick (O7V1 E25..E30).
2. SHOWMESSAGE shows text id 0. Text id is the dword at event +0x44 (0x43be88; A1V1 ids 596..599), the port reads +0x11 (mission_file.c:37, campaign.c:155), always 0 in shipped missions (146 events). S_CHATMSG (0x43be75) is not played either.
3. TIMER operators 0 and 3 swapped. Parse (0x43a3f9, tables 0x43ab48/0x43ab5c): '>' -> 0, '<' -> 1, '=' -> 2, '%' -> 3. Evaluation (table 0x43bb64): 0 greater, 1 less, 2 equal, 3 divisible. Port enum (campaign.h TimerOperator) and switch (campaign.c:72-79) treat 0 as divisible and 3 as greater. Shipped data: 79 conditions with op 3 (e.g. A1V1 "TIMER 500 %", "TIMER 2000 %") become "every tick after 500/2000"; 7 with op 0 become periodic. The spec 3.4 table gives the wrong mapping too.
4. CASUALTIES formula. 0x43b799..0x43b806: true when lost (+0x24a08) > value and (float)((lost*100)/killed integer division) * 0.01 > pct, strictly greater; with killed == 0 it compares lost itself with pct. The float is a ratio (O7V1 3.5, 2.2...), not a percent. Port (campaign.c:80-83): lost*100/max(killed,1) >= pct, i.e. true almost at once. Used in O7V1, O8V1, O9V1, O9V2 (e.g. O7V1 side 6 turns neutral too early).
5. Campaign gets the automatic outcome. In CheckEvents the automatic outcome (0x43b9c0) runs only for network or game type 1; campaign returns after the events (0x43b9bf). Port runs evaluate_outcome in campaign (campaign.c:181-202, 235): a campaign mission is won when all active-opponent hostile sides are gone and lost when the player has no units and no base, even if the script says otherwise (A1V1 is a harvest mission). The hostile_seen gate is port-only.
6. Mission-end navigation. Port always opens SCORE / SCORE_SINGLE (main.c:933-941). Original: campaign loss -> MVE_LOSE movie, skirmish loss -> REPLAY_MISSION, final campaign win -> MVE_<HOUSE>_END (0x431b37..0x431e26).
MEDIUM
7. Side status refresh rate. Original refreshes side (tick&15)>>1, units on odd ticks and buildings on even ticks, so every side every 16 ticks (0x43b5f4..0x43b624), and all sides at start and after load (0x437390). Port refreshes one side per 16 ticks (each side every 128 ticks) and all sides every tick for the first 128 ticks (campaign.c:207-211). BASEDESTROYED / UNITSDESTROYED and the skirmish result lag up to 8x longer. Port also skips dying units/buildings, the original counts them.
8. ALLEGIANCE does not call 0x457a20 (friendly or neutral: every unit and building of the first side aiming at the second side drops its target). 28 events in shipped missions.
9. 0x43cef0 missing: a side without base whose ground units are all cloaked has the first one decloaked every 8 ticks; without it an Ordos/Fremen remnant can stay invisible and the mission cannot be finished.
10. Crates (skirmish): explode crate does nothing (0x48724d..0x4872d2 missing); no pick-up explosions/sounds; unit crate ignores the house version (0x455490); hide crate leaves the own base shrouded (no 0x487730).
11. Initial shroud: port reveals a radius-7 circle around the view centre (port-only, main.c:428) and only 1/8 of the units; original 0x487730 reveals around every own unit and building and nothing else.
12. REINFORCE without a primary starport is dropped in the original (0x43bbab: side +0x260a6 == 0xffff -> return); check delivery_add (also covered in part B).
13. Saves: own format (ADR 0002) - original .SAV files cannot be read, files depend on sizeof(World) and the platform; post-load steps of 0x4299c0 (status refresh, 0x487730, win/lose clear) not run. Not listed in KNOWN-DIFFERENCES.
LOW
14. INTERVAL off by one: original decrements while the counter is non-zero and fires on the following tick when it is 0 (period timer+1, first fire at timer+1); port decrements and fires in the same tick (campaign.c:64-71). 124 conditions.
15. Extra rand() every tick in single player (world.c:333, value unused) and the palace/shake calls after ModelTickAll: the random stream never lines up with the original.
16. End countdown uses 25 instead of measured MTPS (campaign.c:14, 238): about 25 % longer at the default 20 ticks/s, more at low speeds.
17. Map reveal on win in campaign/skirmish is port-only (campaign.c:240); the original reveals only in network games.
18. Tick cap 0x6b23d0 not tested (game_clock.c:57).
19. Bloom puff: side tick&7 and y without +16 (0x43684e, 0x436844); bloom entries start with puff count 4 at map load (0x4527f8).
20. SETCASH writes the starting-cash table 0x6b1330 (0x43bdf6), not the side's cash; SETTECH writes 0x6b1328. Port writes side cash (campaign.c:138). Not used by shipped events.
21. Elimination order: inactive sides and the first 128 ticks.
22. REVEALED tests the whole shroud byte == 0 (0x43b8bb), port the low nibble.

Port-only
- Automatic outcome in campaign and its hostile_seen gate (campaign.c:181-202).
- Status refresh of every side each tick for the first 128 ticks (campaign.c:209-211); elimination wait of 128 ticks (campaign.c:231-232).
- Dying units/buildings excluded from the status flags (campaign.c:34, 41).
- Initial reveal circle around the view centre (main.c:428).
- Map reveal on any win (campaign.c:240).
- Per-tick unused rand() draw (world.c:333).
- Save format (save_game.c).
- Local-side opponent record forced off at mission start (main.c:400-408); H1V1 / O1V1 do not mark the player's record, so the comment's reason should be re-checked.

Corrections
- Spec 3.4 TIMER: operators are '>' 0, '<' 1, '=' 2, '%' 3 (not '<' 1 '=' 2 '>' 3 '%' 0).
- Spec 3.4 SHOWMESSAGE: text id is the dword at event +0x44; +0x11 is only the allegiance. SETFLAG: the condition index is the side byte +0x0f, value +0x08. SETCASH writes the mission starting-cash table.
- Spec 3.7 CASUALTIES: integer (lost*100/killed) x 0.01 > float (strict), the float is a ratio; killed == 0 compares lost with the float.
- Spec 3.7 last paragraph: the automatic outcome runs only in skirmish/network (CheckEvents returns before it in campaign); 6.11 states this correctly. INTERVAL: fires on the tick after the counter reaches 0.
- Spec 6.11 "On a win ... the map is revealed": only in network games (0x431aee inside the 0x794154 branch).
- Spec 6.11: 0x43cd00 is called for side (tick & 15) >> 1 with mode tick & 1 (units on odd ticks, buildings on even), not "one side every 16 ticks" in one call.
- KNOWN-DIFFERENCES: ADR 0002 (save format) should be listed with ADR 0003/0004 under "Earlier substitutions".
```
