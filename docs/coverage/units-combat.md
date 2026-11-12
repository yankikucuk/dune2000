# Coverage audit: units-combat

Area: unit record and UpdateUnit with every state handler, SetUnitState,
carryall requests and transport / delivery flights, aircraft (FlyToTarget,
Death Hand, air strike), sandworm, harvester, MCV deploy, infantry animation,
death, weapon choice, firing, turrets, bullets, explosions, damage, cloak,
crush, particles, crates. Audited 2026-11-12 against `text.asm` of
DUNE2000.DAT; port at ~/Developer/projects/dune2000 (read only). Work was
split in four parts (A combat, B bullets / explosions / particles, C aircraft /
transport, D ground states / unit record / crates); their full tables follow
in section 2. Veterancy: none in the original (the `Rank1..12` strings at
0x428dxx belong to the score screen), so N/A.

## 0. Fix status (2026-11-12, units-combat fix branch)

Every finding of section 3 against the commits of the fix round. "Done"
means ported from the binary with a synthetic test; anything else is
listed in docs/KNOWN-DIFFERENCES.md with its status.

| # | finding | status |
|---|---|---|
| 1 | splash shape and falloff (A1) | done: square pre-test, Euclidean `d < r`, `trunc(base*(r-d)/r)` |
| 2 | ClosestBuildingTile 0x4853c0 (A2) | done |
| 3 | crates (D10): explosive crate, crate explosions and sounds, house version 0x455490, five soldiers, hide re-reveal 0x487730, return value | done; the KNOWN-DIFFERENCES "unverified" entry is removed |
| 4 | worm pass of EnemyUnitInRange (A4), worm hp floor (A5) | done; air and worm passes only without an explicit range |
| 5 | spice bloom hit (A3) | done (`specials_hit_bloom`) |
| 6 | consumed units keep their cells (D1) | done (0x4820f2) |
| 7 | force-attack drop rule (A6, D3) | done |
| 8 | sandworm (D7, D8, state 29) | done: 0x4351b0 / 0x4352e0 ported, UnitOnTile victim, wait 0, route-mode recovery or sleep, meal count kept, flag 4 kept |
| 9 | carryalls from the map edge (D11) | done |
| 10 | MCV deploy flags (D2) | done; endless yard search recorded as awaiting decision |
| 11 | repair pad states 24 / 25 (D12) | done |
| 12 | leaving carriers (C1) | done, kept as original defect (reasoned from the code) |
| 13 | air strike home view (C2) | done (`World.view_width / view_height`, fallback awaiting decision) |
| 14 | assigned requests expire (C3) | done, with the +0x2688d shrink counter and AddToQueue order |
| 15 | landing height (B3), muzzle flash (E1), bloom retile (B2), homing height (B5) | done |
| 16 | Devastator (D13) | done |
| 17 | Deviator return (D4) | done (phase tick, hit cut, 0x487d80, returned flag, 0x456200 ported) |
| 18 | NeutralBecomeHostile message (A7) | done |
| 19 | paid starport refund (C4) | done (0x4579e0, pass ends) |
| 20 | Death Hand after the burst (C5) | done |
| 21 | debris bounce (B1) | done |
| 22 | straight bullets land on tick N+1 (B4) | done |
| 23 | trig tables (T1) | unverified: under the 53-bit control word the original matches the port; runtime dump advised |
| 24 | smoke draw for infantry (A11) | done |
| 25 | GuardFire tile centre and kept-target range (A9) | done; AttackUnit / AttackBuilding metric (A10) open |
| 26 | Sardaukar blast credit (A8) | done |
| 27 | harvester radar / dock push / state 16 | open |
| 28 | MoveUnitSimple (D9) | open (entry extended) |
| 29 | counters, building attacker, crush voice, KillUnit (A12-A15) | done; per-template destroyed tables +0x24c98 / +0x25418 are write-only in the binary, not kept |
| 30 | prologue early return, regen, attacker record (D5) | done |

Also done: idle state (D6), state 10 +0x14, state 7 arrival, request
manager / pick-up / drop / state 18 (C part table), aircraft tie turn,
FlyToTarget heading and +0x4f, ornithopter bomb without a weapon, carried
unit turret, bullet firer clear (B9), homing details (B6, B7), landing
gates (B8), explosion decay precision (E2), template flags copied whole,
the port-only branches of section 4 except the guards recorded as
awaiting decision. Renamed: `CELL_DEATH_MARK` -> `CELL_AIRCRAFT`,
`EXPLOSION_MUZZLE_VISIBLE` -> `EXPLOSION_MUZZLE_HIDDEN`.

Open (KNOWN-DIFFERENCES): ShootTarget same-pixel return and
`(int)sqrt(d²)²`, NewBestBullet tie, AttackUnit / AttackBuilding ranges,
building attack unit 0x47f8b0 (building.c), harvester details,
MoveUnitSimple, the blocker callers of UnitOnTile, trig T1, the
ReachedUnitLimit message and the hunt rule byte 0x794154 (unverified).

## 1. Summary

| status | A combat | B bullets | C air | D ground | total | main bytes |
|---|---|---|---|---|---|---|
| EXACT | 14 | 10 | 16 | 20 | 60 | SetUnitState 624, cloak 0x487850 group ~560, DeathHandFlight 768, unload 0x486660 720, turning / animation helpers ~800, angle 304, ModelAddExplosion 240 |
| PARTIAL | 13 | 5 | 14 | 19 | 51 | UpdateUnit body (~15 KB, most states), FlyToTarget 1232, ShootTarget 1152 + 1072, KillUnit 912, bullet tick 2944, ModelAddBullet 800, ModelAddUnit 1824, MoveUnitSimple 1584, crate pick-up 1440, EnemyUnitInRange ~1760, request manager, delivery tick |
| DESCRIBED | 2 | 0 | 0 | 3 | 5 | DamageTiles 2720 (core math), UnitOnTile 560, sandworm targeting (state 28 363 + 0x4351b0 304 + 0x4352e0 300) |
| MISSING | 1 | 0 (1 graphics) | 1 | 3 | 5 | ClosestBuildingTile 272, home view 0x455e30 608, 0x487d80 80, 0x455490 (house version) ~200, 0x487730 144 |
| N/A | 1 | 0 | 0 | 1 | 2 | state 33 (never entered), blitters 0x487dd0 / 0x487fa0 (render) |

Plus four port-only branches (C) and the port-only list in section 4.

## 3. Findings ranked by player-visible impact

High
1. **Splash damage has no falloff and the wrong shape** (DamageTiles 0x485729..0x4857c1, 0x485ad5..0x485b5d; combat.c:712-726): original square pre-test, then Euclidean d < r and `trunc(base*(r-d)/r)`; port full damage in the square. [A1]
2. **Buildings are hit from the nearest solid tile** (ClosestBuildingTile 0x4853c0, MISSING; combat.c:710) instead of the sprite box ± radius. [A2]
3. **Explosive crate does nothing** (0x486e70 type 1: explosion 0x6cec52 + DamageTiles with bullet 0x6cec2f; specials.c:227). Other crates lack their pick-up explosion and sound; unit crate draws differ (rand % count, house version 0x455490, five independently drawn soldiers). [D10]
4. **Units and turrets never acquire sandworms**: third pass of EnemyUnitInRange (0x4a1979..0x4a1b70) missing; the port's worm checks are dead code. [A4] And **sandworms die in the port**: DamageTiles floors a worm at 1 hp (0x485c35; combat.c:613). [A5]
5. **Shooting a mature spice bloom** spreads spice 4/5/6 and does no damage (0x485550..0x4855e3); missing in the port. [A3]
6. **Consumed units release their cells when they die** (0x4820f2 skips flags 0x400040; unit.c:1097 → movement.c:704): after an MCV deploys, bit 3 of the new yard's centre cell is cleared; after a Deviator return the old record clears bit 3 under the new copy. [D1]

Medium
7. **Force-attack on own / allied units and buildings is cancelled next tick** (prologue 0x480063..0x480118; unit.c:2058-2072). [A6, D3]
8. **Sandworm behaviour**: target choice written from prose (0x4831e2, 0x4351b0, 0x4352e0; unit.c:1702, 1798); arrival without a meal waits 50 ticks instead of 0; blocked worm uses +0x7a and never sleeps (original +0x75, FindFreeNeighbour or sleep); eaten count is reset on waking in the port only (a fed worm in the original sleeps whenever it sees a vehicle); hidden after waking (no sand, no worm sign) not kept. [D7, D8, state 29]
9. **New carryalls fly in from the map edge** in the original (ModelAddUnit 0x43d5ed..0x43d6ac, 0x486930, state 7); the port leaves them on their tile (unit.c:436). [D11]
10. **MCV deploy sets 0x600000 on the unit, not the building** (0x483575); port gives the yard HAS_SKIRT | NO_CONCRETE (unit.c:1327). [D2]
11. **Repair pad**: port repairs without finishing the step and without standing on the pad (state 25 0x482a5a uses 0x4a2240 on the unit's cell; unit.c:1657); LOWMONEY timing differs. [D12]
12. **Leaving carriers**: FlyToTarget zero-extends destination bytes (0x47d3cf..0x47d3dd), so an exit at -4 (252) sends the original carrier across the map; port sign-extends (unit.c:1175). Runtime check advised. [C1]
13. **Air strike starts from the edge nearest the home view** (0x4405a0, 0x455e30 MISSING), port from the edge nearest the target (orders.c:322). [C2]
14. **Assigned carryall requests also expire after 80 passes** (0x45618b..0x456197); port only pending ones (transport.c:101). [C3]
15. **Bullets / explosions visible**: landing explosions 6 px too high (0x484bf7; bullet.c:124), muzzle flash blink inverted (0x48607b; explosion.c:72), bloom landings not retiled (0x4368e0 missing in bullet.c:89), homing missiles sink to height 0 (0x484701). [B3, E1, B2, B5]
16. **Devastator self-destruct** dies through the damage path in the port (extra death explosion, UNITLOST, kill credit); original sets state 17 first (0x483630; unit.c:1868). [D13]
17. **Deviator return**: per-unit phase tick, hits cut 30 from the timer, old side must still play (0x48029f..0x48035c, 0x487d80); port global tick, no reduction, no check, and a failed transfer leaves released cells (unit.c:2074, 2202). [D4]
18. **NeutralBecomeHostile%d message** missing (0x487ad8). [A7]
19. **Paid starport order not refunded** when the starport vanished (0x4579e0; production.c:837). [C4]
20. **Death Hand vanishes on the burst tick**; original flies on with its trail for 10 ticks (state 17 → 0x47cff0; unit.c:712). [C5]

Low (determinism / statistics / small visuals)
21. Debris bounce RNG test and draw count (0x484904; bullet.c:236) — shifts the game RNG after every building death with debris. [B1]
22. Straight bullets land one tick early (0x484c57; bullet.c:250). [B4]
23. Trig tables at facings 16 and 24 off by 1 (x87 precision, 0x432e70) — runtime dump needed. [T1]
24. Smoke-timer RNG draw for damaged infantry missing (0x485dce; combat.c:631). [A11]
25. GuardFire searches from the tile centre and kept targets use the ground range (0x47e92e, 0x47e7fe); AttackBuilding cell metric (0x47f670). [A9, A10]
26. Sardaukar / saboteur blast credited to the dying unit's side (0x48538c). [A8]
27. Harvester: radar pixel only for level 1 (0x4817c0); dock push one unit (UnitOnTile); state 16 uses 0x486510 not 0x446420. [D part table]
28. MoveUnitSimple details beyond the known entry (infantry slot target, divisor, no clamp, handover only when `--steps < half`). [D9]
29. Kill / loss counters, building attacker field, crush voice, KillUnit consumed flag and hp. [A12-A15]
30. Prologue: early return for dying infantry, regen threshold, attacker in free record. [D5]

## 4. Port-only behaviour

- unit.c:2058-2072 diplomacy-based target drop; unit.c:2040 dying infantry skip the prologue; unit.c:2105 `+0x2b` gated by the delivery flag (makes blocked drops give up 1.5-2x slower, C6).
- unit.c:1327 building flags 0x600000 on the deployed yard; unit.c:1330 death_delay 0 for MCV (and unit_transfer_side unit.c:2222), which also triggers D1.
- unit.c:1770 worm waits 50 after a miss; unit.c:1774 worm re-target on +0x7a; unit.c:1836/1839 eaten reset and hidden cleared on waking; unit.c:1818-1820 next tile reset and hidden cleared in state 28.
- unit.c:689 leave-the-map branch for non-carrier aircraft; transport.c:115 UNIT_LEAVING in leave_map; transport.c:277 harvester 18→11 rule; orders.c:309 Death Hand clears UNIT_TURRET_LOCKED.
- combat.c:552 UNIT_CONSUMED on every death; combat.c:494 UNITLOST on crushes and infantry transfers; combat.c:339/382/297 early returns on missing weapons; combat.c:676/697 warhead clamp.
- bullet.c: distance-0 bullet refused before allocation (original leaks a pool record, 0x43e62f — record as "awaiting decision").
- unit.c:744 and unit.c:1584-1586 reset `previous_state = 1` where the original keeps `+0x14`.
- specials.c:186 unit crate `rand % 24`; specials.c:227 explosive crate left for "the combat milestone".

## 5. Corrections to docs/KNOWN-DIFFERENCES.md and the spec

KNOWN-DIFFERENCES
- "unverified — the return value of the crate pick-up 0x486e70": resolved. It returns 1 only for the unit crate (`[esp+0x13] = 1` at 0x4871fa / 0x487234), 0 for every other crate and for blooms, so MoveUnit re-plans only after a unit crate. The port returns true for every pick-up (specials.c:201).
- "lost delivery after a failed carrier spawn": also true for the frigate path (0x4571db), which however does not skip the later slots.
- "open — the MoveUnitSimple step": add D9 (infantry branch by infantry flag with slot table 0x4d4090 and divisor +0x00; vehicles divide by template speed without clamp, 0 steps underflow; handover only when `--steps < half`).
- New entries needed for every finding above; none is listed. Original defects to list as "awaiting decision": missing construction-yard template loops for ever (0x483468); distance-0 bullet leaks a record (0x43e62f).
- Naming: `CELL_DEATH_MARK` (bit 23) is the aircraft occupancy bit; `EXPLOSION_MUZZLE_VISIBLE` (0x800) means hidden.

Spec
- 7.1 intro: SetUnitState does not reset `+0x14` to 1 except for op 2.
- 7.1.2 step 6: target drop rule as in finding 7 (not "became friendly").
- 7.1.2 state 30: `0x600000` goes to the unit flags; placement failure writes state 2 directly; the yard search loops for ever.
- 7.1.2 state 27/28/29: blocked test is +0x75; arrival without a victim sets +0x25 = 0; target rules of 0x4351b0 / 0x4352e0 (Manhattan, cell scans, vehicle within 4 of the thumper, appetite tested only when a vehicle was found); eaten never reset; flag 4 kept after waking.
- 7.1.2 state 25: steps first, pad found by 0x4a2240 on the unit's cell.
- 8.1: equal ranges out of range → primary. 8.3: distance-0 leak. 8.4: falloff, ClosestBuildingTile, bloom early return, worm hp floor, counters; last argument is the Deviator bit (`flags & 0x40`), not "air burst". 8.5: bounce rule, landing on `steps == 0` before the move, homing height only for non-zero target altitude, flip test with constant 16, spice landing retiles 0x4368e0. 8.6: 0x800 cleared when the pattern bit is set; muzzle path returns before the rise. 8.7: worm pass of EnemyUnitInRange; air and worm passes only without an explicit range.
- 7.1.1 / C: request manager expires status 1 and 2; status 4 = picked up.

## 2. Function tables by part

### 2A. Combat

| address | name | bytes | status | port file:line | notes |
|---|---|---|---|---|---|
| 47deb0 | ShootTarget (unit) | 1152 | PARTIAL (minor) | combat.c:334 | Facing and turning, turret lock, hidden → 0x487800, muzzle flash at the unit centre with frame = facing, muzzle offset (`tpl+0x37`), spread draw order x then y, fire sound, reveal at `+0x4c/+0x4d`, bullet args, `+0x2b=0`, reload, infantry anim 2: all match. Differences: (1) when the unit pixel equals the target pixel the original returns at once (`0x47df4f`), with no turn and no shot; the port has no such test. (2) NewBestBullet gets `(int)sqrt(d²)²` with 16-bit masks (`0x47e0f5..0x47e120`); the port passes the raw d² (combat.c:296), which can differ at the range boundary. (3) With primary 0xff the original only warns and goes on (`0x47def2`); the port returns (combat.c:339). |
| 47e330 | ShootTarget (building) | 1072 | PARTIAL (no visible effect) | combat.c:377 | Power gate `+0x4e` / `side+0x245b0<100`, turn through 0x47c300, muzzle at `x+exit_x+w/2, y+exit_y-w/2`, reveal at the firing-point tile and reload `tpl+0x07` all match. The original calls NewBestBullet with the building's own `+0x3c`/`+0x2c` and kind **2** hard-coded (`0x47e482..0x47e4b6`), not the target arguments; the port passes the real target and kind. No shipped building has a secondary weapon (Templates.bin: turrets 23-25 = 8/0xff, 29-31 = 12/0xff), so the result is the same. Same `(int)sqrt²` note as above. |
| 486c50 | NewBestBullet | 544 | EXACT (edge cases) | combat.c:93 | Armour `unit tpl+0x02` / `building tpl+0x05`, air = flags 0x40, AA `bullet+0x14`, ranges `+0x18`, value `percent[warhead*20+armour]*damage`, a tie goes to the secondary. Edges: with equal ranges and out of range the original returns the **primary** (`0x486e07 → 0x486e5a`); the port's `<=` makes the primary the short weapon and returns the secondary (combat.c:113). With primary 0xff the port returns the secondary at once; the original warns and goes on. |
| 47e760 | GuardFire | 784 | PARTIAL | combat.c:422 | (1) The kept unit target is range-tested with `CanUnitAttackTile(..., air=0)` (`0x47e7fe`): the larger ground range, even for aircraft and even with no AA weapon; the port passes the air flag (combat.c:432), so it uses the AA range or refuses. (2) The search centre is the tile centre (`+0x4a*32+16`, `0x47e92e..0x47e940`); the port uses the unit pixel (combat.c:447). (3) After a find, `GetUnit` NULL → return 1 without a shot (`0x47e97b`). (4) The worm test is `UnitOnTile(found x, y, flag 0)` on the cell's occupant side only; the port loops the other sides with its own `unit_on_tile`. (5) The turret-building branch uses 0x47f670 (port: `origin_x/y`; the same for 1×1 turrets). |
| 47ede0 | AttackUnit | 528 | PARTIAL | unit.c:1356 | Range test with `air=0` (`0x47eef1`), and the port passes the air flag (unit.c:1368). A target whose next tile is off the map: the original treats it as gone (it moves if mid-step, else returns 0); the port returns false without finishing the step (unit.c:1367). Otherwise matches (destination = target next tile, reload gate, shot at the target pixel). |
| 47eff0 | AttackBuilding | 736 | PARTIAL | unit.c:1383 | The nearest cell for approach (0x47f670) and range (0x47f830) is the **squared Euclidean** distance from the unit's **pixel** tile, with `bld.x>>16+16` as the base; the port uses **Manhattan** distance from `tile_x/tile_y` (unit.c:1398..1406), so the aimed cell and the approach cell can differ. On a shot the original sets the destination to `+0x4c/+0x4d` (next tile), the port to `tile_x/y` (the same while not stepping). Engineer / saboteur arrival `0x47f177` (0x4a13e0 first adjacent solid cell, `0x100000c` → state 2, 0x400 / 0x200 test, release cells, state 23, 0x400000, building 0x1000000, 0x487800) matches. |
| 47f2d0 | attack tile | 160 | EXACT | unit.c:1467 | Reload checked before the standing-on-tile test; side 0xff, index 0xffff, kind 0. |
| 47f370 | building attack tile | 96 | EXACT | building.c:850 | Range `air=0`, reload, shot at the tile centre with no target. |
| 47f3d0 | in-range (squared) | 80 | EXACT | combat.c:39 | The original masks the operands to 16 bits; the same for on-map values. |
| 47f420 | building can attack tile | 304 | EXACT | combat.c:82 | |
| 47f550 | CanUnitAttackTile | 288 | EXACT | combat.c:72 | Odd AA rule matches: only the secondary AA → its range; both AA → the larger. |
| 47f670 | nearest solid cell (squared) | 256 | PARTIAL | building.c:613 (squared), unit.c:1398 (Manhattan) | Quirk: `best==0` lets every later cell win (`0x47f72c`); with the attacker on a solid cell the last solid cell wins. unit.c uses a different metric (see AttackBuilding). |
| 47f770 | building nearest cell + range | 160 | EXACT? | building.c (nearest_solid_cell + building_can_attack_tile) | Not traced further (building area). |
| 47f810 | wrapper of 0x47f770 for the cursor | 32 | other area | interface | Called from 0x42b86f / 0x42d711 (cursor, interface). |
| 47f830 | CanUnitAttackBuilding | 128 | PARTIAL | unit.c:1452 | Uses 0x47f670 from the pixel tile (see above). |
| 47f8b0 | building attack unit | 208 | PARTIAL | building.c:843 → building_guard | The original fires only at the ordered unit (range **with** the air flag), and returns 0 (state 2 via 0x4863a0) when that unit is gone or out of range. The port runs the guard search in this state, so it can retarget another enemy instead of going idle. Low impact. |
| 47f980 | building attack building | 240 | EXACT | building.c:687 | |
| 4a14f0 | EnemyUnitInRange | ~1760 | PARTIAL | combat.c:221 | The spiral (2·(2r/32+1) legs), cell mask 0x3e8, `diplomacy==1`, dying test and air pass (cell bit 23, frigate excluded, tile or next tile on each axis) match. **Missing: the third pass** (arg 7, `0x4a1979..0x4a1b1b`): cells with bit 24 (sandworm), any unit in state 27 (worm hunting) that is not hidden (bit 2), **with no diplomacy test**, within the larger weapon range. GuardFire (`push 1` at 0x47e90b) and the turret guard (0x47ecb1) both enable it. The air and worm passes are skipped when an explicit range is given (`0x4a1709`); the port still runs the air pass then (opponent.c:1550 passes 0xc0 with include_air=true). Air range when only the secondary is AA: the original keeps the ground maximum (`0x4a1791 → 0x4a17a5`); the port uses the secondary's range. |
| 4a1e70 | UnitOnTile | 560 | DESCRIBED | combat.c:127 `unit_on_tile` | Original: vehicle cells → the first non-infantry unit of the occupant side that is not of air kinds 2/8/9/10, not a worm and not 0x400140, on its tile (or its next tile only when bit 28); a hidden one fails the cell. Infantry cells → the **nearest by Manhattan pixel distance** to the probe point among visible infantry. Port: the first unit in list order that is not air, on its tile or next tile without the bit-28 test, with no 0x400140 or worm exclusion. A different soldier can be picked in a shared cell. |
| 4a1bd0 | enemy building in range | — | not re-read | combat.c:262 | Spot check only: called with the same tile centre as GuardFire; the port uses the unit pixel. |
| 485530 | DamageTiles | 2720 | DESCRIBED (core math wrong) | combat.c:690 | See findings 1-3: (a) **distance falloff**: `damage = base·(r−d)/r` with Euclidean `d < r`, after a Chebyshev pre-test; the port deals full damage inside a square. (b) Buildings are tested from `ClosestBuildingTile` (0x4853c0) centre, not the sprite rectangle ± r. (c) A ground hit on a **mature spice bloom** (special stage 8/9/10 via 0x436600) spreads spice 4/5/6 (0x436ba0), clears the entry (0x436da0) and **returns with no damage** (`0x485550..0x4855e3`): missing. (d) Sandworm reduced to 0 hp gets hp 1 and survives (`0x485c35`): missing. (e) The `+0x27` smoke timer RNG draw for **every** non-worm unit below half hp (infantry too, `0x485daf`); the port draws only for vehicles (combat.c:631). (f) Kill counters `+0x24c98/+0x24c90`, `+0x25418/+0x24c94` are bumped even for own-side kills and skipped for the quiet bullet 0x6cec4a; the port does the reverse on both. (g) Building attacker `+0x50/+0x52` is recorded only when empty, not quiet, and the firer is another side (`0x485962`); the port overwrites it on every hit (combat.c:600). (h) UNDERATTACK: the original compares the firer with the building's `+0x40` owner; the port with the loop side. (i) Deviator: the original also clears bit 0 and sets `+0x2a=1` for infantry, and tests the building cell with 0x4854d0 (next tile when bit 28). (j) A deviated unit's loss is booked to its original side `+0x2d` (`0x485c85`); the port books its current side. Wear (`0x485ece..`) matches. |
| 4853c0 | ClosestBuildingTile | 272 | MISSING | — | Manhattan-nearest solid cell to the hit tile (base `bld.x>>21`, first in row order on ties). |
| 485030 | KillUnit | 912 | PARTIAL | combat.c:479/504 | Matches: carryall cargo recursion, death animation 9+rand&3 only when not already 9..13, request reset to the saved state with status 3, EX_WHITEN + death explosion with drift (0x1000 for aircraft), death sound, S_MANDYING%d (rand%9+1, not in state 23). Differences: (1) 0x400000 is set only for **carried** units (`0x48507c`); the port sets UNIT_CONSUMED on every death (combat.c:552). (2) hp is set to 0 (`0x485357`); the port leaves hp. (3) State 17 goes through SetUnitState (route fields cleared, `+0x14` untouched); the port forces it and sets previous_state 1. (4) The Sardaukar/saboteur blast passes the **victim's own side** as firer (`0x48538c push ebp`); the port passes killer_side (combat.c:564), which changes UNDERATTACK, neutral-to-hostile, attacker records and counters for that blast. (5) The cargo recursion in the port goes through unit_kill (counts losses and announces again); the original calls KillUnit (no counters). |
| 487850 | cloak tick | 320 | EXACT | combat.c:777 | |
| 4877c0 | cloak on | 64 | EXACT | combat.c:808 | Only reached with timer 0 in both. |
| 487800 | decloak | 48 | EXACT | combat.c:734 (+ inline copies unit.c:1441, unit.c:2018) | |
| 487830 | hidden or fading | 32 | EXACT | combat.c:742 | |
| 487990 | enemy in 3×3 | 288 | EXACT | combat.c:754 | Clip to width−1 and no diplomacy test, as in the original. |
| 487ab0 | NeutralBecomeHostile | 128 | PARTIAL | combat.c:471 | Missing: when the attacker is the local side, the on-screen message `NeutralBecomeHostile%d` (indexed by the victim's `0x8c9198` byte, `0x487ad8..0x487b17`). |
| 487b30 | crush kill | 352 | PARTIAL | combat.c:834 via unit_kill | The original plays **no UNITLOST voice** (the port's unit_kill announces it for the local side). The original clears the infantry slot bits at once (current tile, and next tile with bit 28) and sets 0x400000; the killer counters `+0x24c98/+0x24c90` count own-side crushes too. S_CRUSHMAN is a hard-coded sample id 40 in the port; not verified. |
| 487c90 | crush check | 240 | PARTIAL | combat.c:814 | The original runs on vehicle bit 3 alone (no building-bit exclusion; port combat.c:818), scans the occupant side **including the soldier itself** (so a soldier whose own side holds the cell kills itself; the port skips self, combat.c:829), and continues after a crush. |
| 487590 / 4875d0 | clear / set cell bit 23 | 16+16 | EXACT | unit.c:1232/1237, movement.c:711 | The port names bit 23 `CELL_DEATH_MARK`, but it is the aircraft occupancy bit (map.h:27): misleading name. |
| 487730 | re-mark own buildings after 8× 0x434cc0 | 144 | other area | (crates / shroud) | Called from 0x430a98 and the crate pick-up 0x4870e2; not combat. |
| 487dd0, 487fa0 | block blitters | 464 / 288 | N/A here | render | Graphics copy loops (called from 0x489e9d), not combat. |

## Findings ranked by player-visible impact

1. **HIGH: splash damage has no falloff and the wrong shape (`0x485729..0x4857c1` buildings, `0x485ad5..0x485b5d` units; port combat.c:712-726).** The original tests `|dx|<r && |dy|<r`, then the Euclidean `d<r`, and deals `trunc(base·(r−d)/r)` with `base = percent·damage/100`. The port deals the full `base` to everything inside the square, corners included. Every weapon with a radius does too much damage away from the impact point, so unit and building lifetimes, kill speed and balance differ. Spec 8.4 says "Manhattan test on both axes" and gives no falloff: wrong.
2. **HIGH: buildings are hit from their nearest solid tile, not their sprite box (`0x4856da` ClosestBuildingTile 0x4853c0, then `d` from that tile centre).** The port tests the whole sprite rectangle ± radius (combat.c:710-712), so hits near a building's non-solid parts or edges damage it fully. 0x4853c0 is MISSING.
3. **HIGH: shooting a spice bloom does nothing in the port.** The original detonates a mature bloom (stage 8/9/10) hit by any ground burst: spice radius 4/5/6, the entry removed, **no damage applied** (`0x485556..0x4855e3`). The port only pops blooms when a unit drives on them (specials.c:217).
4. **HIGH: units never shoot sandworms by themselves.** The worm pass of EnemyUnitInRange (`0x4a1979..0x4a1b70`: cell bit 24, state 27, not hidden, no diplomacy test) is missing, so GuardFire and turret guard never acquire a worm. The port's worm checks in GuardFire / building_guard (combat.c:452, building.c:670) are dead code.
5. **MEDIUM-HIGH: sandworms die in the port.** DamageTiles sets a worm's hp to 1 instead of killing it (`0x485c2d..0x485c3c`), and skips the smoke timer and deviator for worms. The port kills them through unit_kill (combat.c:613).
6. **MEDIUM: force-attack on own units and buildings is cancelled the next tick.** The prologue (`0x480063..0x480118`) drops a unit target only when it is dying, or hidden / consumed / carried **and** `diplomacy != 0`, or carried and not airborne, and drops a building target only when it is dying. unit.c:2063 drops any target whose side has `diplomacy == 0`, so a Ctrl+click attack on an own or allied unit (interface.c:596-606 queues it) goes back to idle at once. unit.c:2069 also drops friendly hidden targets that the original keeps.
7. **MEDIUM: NeutralBecomeHostile message missing (`0x487ad8..0x487b17`).** When the local player provokes a neutral side, the original shows the `NeutralBecomeHostile%d` text; the port changes diplomacy silently.
8. **MEDIUM-LOW: Sardaukar / saboteur death blast is credited to the dying unit's own side** (`0x48538c`). The port credits the killer (combat.c:564). This changes who gets the attacker record, the neutral-to-hostile switch and the UNDERATTACK voice for buildings hit by that blast.
9. **MEDIUM-LOW: target acquisition is centred on the tile, not the pixel.** GuardFire searches from `tile*32+16` (`0x47e92e`); the port uses the unit pixel (combat.c:447), which shifts acquisition range by up to 16 px for moving units. Kept targets and AttackUnit use the ground range (`air=0`) even for aircraft (`0x47e7fe`, `0x47eef1`); the port uses AA ranges and refuses non-AA weapons (combat.c:432, unit.c:1368).
10. **MEDIUM-LOW: AttackBuilding aims at and approaches a different cell.** The original uses squared Euclidean distance from the pixel tile (0x47f670 / 0x47f830); the port uses Manhattan distance from `tile_x` (unit.c:1398).
11. **LOW: RNG stream differences.** A damaged infantry below half hp draws `rand` for `+0x27` in the original (`0x485dce`), not in the port (combat.c:631). The port draws no spread when NewBestBullet fails.
12. **LOW: statistics.** Kill counters count own-side kills and skip the quiet bullet in the original; the port does the reverse. A deviated unit's loss is booked to its original side (`0x485c85`). The crush path has its own counters and no UNITLOST voice; the port's unit_kill announces UNITLOST on a crush.
13. **LOW: building attacker field.** The port overwrites the building attacker `+0x50/+0x52` on every hit, including own-side hits (combat.c:600); the original sets it once, from another side, and not for the quiet bullet. The opponent code reads it.
14. **LOW: KillUnit flag and hp.** The port sets UNIT_CONSUMED (0x400000) on every death and keeps hp > 0; the original sets 0x400000 only for carried units (and crushes) and sets hp to 0.
15. **LOW: crush self-test.** The original's loop includes the soldier itself, so a soldier on a cell whose occupant side is its own, with bit 3 set, is "crushed" at distance 0 (`0x487cd5..0x487d45`). The port excludes self and also skips building cells.
16. **LOW: the turret's ordered attack on a unit (0x47f8b0)** goes idle when the target leaves range; the port's guard retargets.

## Port-only behaviour

- combat.c:2063-2071 (unit.c): the diplomacy-based target drop (finding 6).
- combat.c:552: UNIT_CONSUMED on every death; combat.c:555 `previous_state = 1` on death.
- combat.c:494-496: UNITLOST voice on crushes and transfers (unit_kill is shared by the crush path and by unit_transfer_side for infantry).
- combat.c:339 / 382 / 297: early returns on a missing primary weapon or a failed weapon choice (the original warns and continues).
- combat.c:676 / 697: warhead ≥ 30 clamped to 0 (no original counterpart; the original only warns on a bad bullet type).
- unit.c:1367: the off-map target return.
- opponent.c:1550: air pass with an explicit range.

## Corrections to the spec / KNOWN-DIFFERENCES

- Spec 8.4: replace "every unit whose position lies within radius (Manhattan test on both axes)" with: Chebyshev pre-test `|dx|,|dy| < r`, then Euclidean `d < r`, `damage = trunc(trunc(percent·dmg/100)·(r−d)/r)` (x87, `_ftol` truncation). Buildings measure from the centre of ClosestBuildingTile (0x4853c0: Manhattan, first in row order). Add the bloom early return (0x436600 stage 8/9/10 → 0x436ba0 radius 4/5/6, 0x436da0, no damage), the worm hp floor of 1, the kill-counter rules (own-side kills counted, quiet bullet 0x6cec4a skipped), the attacker-once rule for buildings, and the smoke draw for all non-worm units.
- Spec 7.1.2 step 6 ("target became friendly"): wrong. Only hidden / consumed / carried targets of a non-friendly side are dropped, plus carried ground units of any side; buildings only when dying.
- Spec 8.7 EnemyUnitInRange: add the third (sandworm) pass and the rule that the air and worm passes run only when no explicit range is given.
- Spec 8.1: NewBestBullet with equal ranges out of range returns the primary.
- KNOWN-DIFFERENCES: nothing in this part is listed there. All findings above are new. map.h `CELL_DEATH_MARK` should be renamed: bit 23 is aircraft occupancy.

### 2B. Bullets, explosions, particles

| address | name | bytes | status | port file:line | notes |
|---|---|---|---|---|---|
| 0x43e460 | ModelAddBullet | 800 | PARTIAL | bullet.c:18-81 | Fields, steps, velocity, ballistic vertical speed, dropped height and homing doubling match. Differences: (1) with distance 0 and no bit 8, the original has already taken a record off the free list (`0x454c60`) and returns 0xffff without linking it, so the pool record leaks for good (`0x43e62f`). The port checks first and allocates nothing (port-only fix, not in KNOWN-DIFFERENCES). (2) The velocity is a 32-bit `imul speed*dx` (`0x43e63f`), which overflows for the 0x15f9000-speed bullets (types 0, 3, 28-31) once \|dx\| >= 94 px; the port uses int64. No effect, because those bullets have steps 0 and never move. (3) `+0x44`/`+0x45` both hold `facing / (32/frames)` (frame units). The port stores the 32-step facing in `facing`. The two agree only because every homing bullet has 32 frames (types 12, 14). (4) Dropped bullets read the firer's `+0x3c` whatever its kind; the port reads it only for a unit (else 0). |
| 0x4840f0 | bullet tick | 2944 | PARTIAL | bullet.c:115-262 | See findings B1-B9. |
| (in 0x4840f0) 0x4849b7..0x484b50 | spice landing | - | PARTIAL | bullet.c:89-113 | Missing the 3 x 3 tile redraw `0x4368e0` (B2). Radar pixel only in the thin branch in the original (harmless). |
| 0x43e820 | ModelAddExplosion | 240 | EXACT | explosion.c:8-33 | Same type check (>= 64), frame 0, unit 0xffff, flags = table ^ xor, delay only when the *argument* has 0x20, velocity only with 0x1000. Positions: the original takes pixels (16-bit masked) and shifts; the port takes 16.16 and keeps the fraction (sub-pixel only). |
| 0x485fd0 | explosion tick | 352 | PARTIAL | explosion.c:51-95 | Muzzle-flash pattern inverted (E1). Velocity decay uses float 0.92f instead of x87 80-bit `fild`/`fmul qword 0.92`/`_ftol` (E2). The muzzle path returns before the rise step (`0x48608b`); the port falls through to `EXPLOSION_RISES`. No shipped type seems to have both flags. |
| 0x4863e0 | Angle (12-bit arctangent) | 304 | EXACT | trig.c:29-60 | Coefficients 0x4e3b10 (10429, 109, 4290, 2246, 300), shifts, the 0x4000 fold and the quadrant table 0x4864f4 all match. |
| 0x446520 | Facing from points | 64 | EXACT | trig.c:62-71 | `angle(x - tx, ty - y) + 0x40`, signed `% 0x1000`, signed `/128`. The input is never negative, so it is equivalent. |
| 0x432e70 | trig table builder (sin/cos 32 x 512, tan 90) | 208 | PARTIAL | trig.c:5-15 | (T1) x87 extended precision versus C double: `cos[16][r]` and `sin[24][r]` differ by 1 for every r >= 1 (computed, see T1). (T2) The second loop builds a 90-entry u16 table `tan(i deg) * 256` at 0x6d1ce8 (+ copy at 0x6d1d9c). It is used only by the drawing code at 0x40dc0e..0x40e125, and the port has no counterpart. Graphics area: tell that auditor. |
| 0x4459b0 | SpawnSandParticles | 608 | EXACT (logic) / PARTIAL (float) | particles.c:22-41 | Uses the game RNG `0x4302d0`, the same as the port. Per try: 2 draws (dx, dy `12 - r % 25`); inside radius^2 < 144, 4 more (vx `r % 200`, vy, life `r % 30 + 10`, life `r % 30 + 50`). 4 tries, so 8..24 draws per call, in the same order as the port. Float details: speed = `(int64)(r % 200) * 0.001` (double constant 0x4c6418) stored as float; the port does `float * 0.001f`, which can differ by 1 ulp. The position is `float(dx + (x & 0xffff))` in the original, while the port masks after the add (differs only at x < 12). Visual only. |
| 0x4456e0 | AddParticle | 96 | EXACT | particles.c:9-20 | Same 4096 cap and first-free search. The original stores the final colour (u16) at spawn; the port stores the tile and pixel and resolves them at draw time (same result). |
| 0x445750 | RemoveParticle | 32 | EXACT | particles.c:49-51 | inline |
| 0x445770 | TickParticles | 96 | EXACT | particles.c:43-58 | life 0 → remove, else x += vx, y += vy as float adds (single rounding, identical), life--. |
| 0x4457d0 | DrawParticles | 256 | PARTIAL | render/map_view.c:479-506 | The original converts the float position with `fistp` (round to nearest under the default control word); the port truncates with `(int)`, which can put a speck 1 px off. The hidden-cell test differs in form: the original skips when `0x4d9ce4` is set and the cell byte `+8 & 0xf == 1`; the port uses `shroud_is_hidden`. Not checked further (render area). |
| 0x4458d0 | particle colour 0.85 shade (16-bit) | 224 | EXACT | render/map_view.c:497-500 | 0.85 factor (0x3f59999a), truncation. The original handles both 5:6:5 and 5:5:5 (`0x794014 == 0xcaca`); the port assumes 5:5:5 for its own buffer. 8-bit: remap table `0x78e090 + 0x200` against the port's `shade->darken[2]` (mapping not verified). |
| 0x436160 / 0x4361a0 | cell-in-map-with-spice / in-map | 64 / 48 | EXACT | bullet.c:83-87 | Used by the 9-cell spice test. |
| 0x484c70 (debris part 0x484d63..0x484fee) | DestroyBuilding: blooms + debris bullets | ~650 | EXACT | building.c:564-587 | RNG order matches: cell (r&3, r&3 until solid), r&31 x, r&31 y, r&31 delay → explosion (xor 0x20, height 0); r % count type, (r&15)+8 delay → bullet; then vx, vy, height (r&3)<<16, vv (-2-(r&1))<<16, flags \|= 0x400. The original passes the building as firer (the port passes 0xffff); the first tick clears it either way, because the building is already in state 17. |
| 0x43e780 | (slot table at 0x50f000 using EX frame count 0x6cec51) | 160 | not this area | - | Called only from interface input `0x42d8f1`; for the interface auditor. |

## Findings, ranked by impact

**B1. (high for determinism, low visible) Debris bounce uses a different RNG test and draws fewer numbers.**
Original `0x4848ff..0x484941`: when a bit-8 bullet with bit 10 reaches height <= 0, it *always* draws `rand` (`0x1ab4`) first. It bounces when `(r & 3) != 1` and `vv > 6553.6` (`0x4d40c0`). A bounce sets `vv = -(vv / 2)` and leaves the height negative.
Port `bullet.c:236-243`: draws only when `vv > 6553` (short-circuit), bounces on `(r & 3) != 0`, and resets the height to 0.
Effects: (a) a different bounce for a given RNG value; (b) once a piece has slowed below the threshold, the original draws and the port does not, so the shared game RNG stream drifts after every building death that has debris; (c) slightly higher arcs after a bounce in the port.

**B2. (medium, visible) Spice-bloom landings do not redraw the spice tiles.**
After seeding, the original calls `0x4368e0` for the rectangle (x-1, y-1)..(x+2, y+2) (`0x484b2a..0x484b4b`), the same tile recompute the harvester uses.
`seed_spice` (`bullet.c:89-113`) only writes tile `0x31a`. Every bloom cell therefore stays the plain 0x31a tile, even when it gets level 4. Neighbouring edge tiles are not refitted until a harvester works nearby. The port already has the routine (`spice_redraw_tiles`, `unit.c:562`).

**B3. (medium, visible) Landing explosions of straight bullets are drawn 6 px too high.**
The original's landing path passes `height >> 16` (pixels) as the 16.16 height of the hit explosion (`0x484bd8..0x484bfa`, a known original quirk, spec 8.5 step 6), so hit explosions sit at height about 0. Port `land()` (`bullet.c:124-125`) passes `bullet->height` in 16.16, which is normally 6 px for ground fire.
This affects every non-homing hit (cannons, guns, artillery). The bit-12 path (`0x48429c`) and the homing path (`0x48485b`) pass 16.16 in the original too, so only the straight landing path is wrong. That path is also where `land()` is shared, so the fix needs a parameter.

**B4. (medium, determinism) Straight bullets land one tick early.**
Original `0x484c57`: `if (steps == 0) land; else steps--` before the move, so a bullet with N steps lands on tick N+1 without moving that tick.
Port `bullet.c:250-253`: `steps--; if (steps <= 0) land`, after applying gravity and the move, so it lands on tick N (instant bullets with N = 0 land on tick 1 in both).
Damage and its RNG draws happen one tick earlier. Gravity totals agree.

**B5. (low-medium) Homing missiles drop to height 0 against ground targets.**
The original keeps the target altitude in a local that starts at 0 and adjusts the height only when it is non-zero (`0x4846fd`: `test eax, eax; je`). A missile at a ground unit, or at a lost target, keeps its 6 px.
The port (`bullet.c:164-168`) always moves half-way to `target_altitude` (0), so missiles sink to the ground in about 3 ticks: drawn lower, and the hit explosion is drawn 6 px lower.

**B6. (low-medium) Homing flip test and 180-degree turn direction differ.**
Original `0x48460b..0x48462b`: after turning, `|old +0x46 - new facing| == 16` (a fixed 16, not frames/2) and `steps != 0` gives `steps = 1`. That can only happen with the free turn (allowance 32, tile distance^2 <= 6).
Port `bullet.c:150-152`: before turning, `|diff| == frames/2 && current == previous_facing` gives `steps = 1` at any distance. A missile whose target lies exactly behind it while still far away detonates next tick in the port.
At an exact tie the original turns -1 (`0x4845ef`: `jb` takes +1 only when the forward distance is strictly smaller); the port turns +1.

**B7. (low) Homing details.**
- The distance uses tile differences `(tile(ty) - tile(by))^2 + ...` (`0x484462..0x4844ec`); the port uses `(pixel difference) / 32`, so the turn allowance can differ by one step near tile edges.
- The angle inputs are `(bx16 - tx<<16) >> 16` rounded toward zero; the port uses `floor(bx) - tx`, 1 px apart for negative differences.
- The original still copies a dying target's position and altitude on the tick it finds it in state 17, and has no kind check.
- The original removes a missile that left the map *before* the arrival test (`0x4846a1..0x4846f7`); the port tests arrival first.
- The original homing frame honours bit 0x80 (spin); the port ignores it. No shipped homing bullet spins.

**B8. (low) Landing gates.**
The original removes a landing bullet silently when its *position* is off the map (`0x48495b..0x4849b1`). It applies DamageTiles only when the *target* tile is on the map (`0x484b53..0x484b7a`).
The port always lands and leaves the off-map check to `combat_damage_tiles`.

**B9. (low) A dead firer is cleared only for units and buildings in the port.** The original also clears `+0x14` when that record now holds a free, bullet or explosion object (`0x48413c`); the port keeps it for bullet and explosion kinds (`bullet.c:193-195`).

**E1. (medium, visible) Muzzle-flash blink pattern is inverted.**
Original `0x486065..0x4860a2`: when bit `delay` of explosion template byte `+0x01` is set, flag 0x800 is *cleared*; otherwise it is set. The drawing code skips explosions with 0x820 (`0x40fc74`), and so does the port (`map_view.c:607`).
Port `explosion.c:72-76` sets 0x800 when the bit is set. The flash therefore shows on the beats where the original hides it. The enum name `EXPLOSION_MUZZLE_VISIBLE` is misleading: 0x800 means hidden.

**E2. (low) Explosion velocity decay precision.** `(int)((float)v * 0.92f)` against x87 `v * 0.92` (double constant 0x4d40c8) then `_ftol`. The results can differ by 1/65536 px per tick for large velocities. Use `(int32_t)((double)velocity * 0.92)`; truncation toward zero matches `_ftol`.

**T1. (medium, needs a runtime check) Trig tables at facings 16 and 24.**
The tables are built in 80-bit: `facing * 6.283185308 * 0.03125`, then `fsin`/`fcos` times `r*2048`, then `_ftol`.
With a correctly rounded extended result, `cos(16)` = -1 + 2^-63 and `sin(24)` = -1 + 2^-63 (the constant is 8.2e-10 above 2*pi), so the original holds `-2048r + 1` while the port's double gives `-2048r` (computed for all 32 x 512 entries: exactly 511 + 511 entries differ, nothing else).
Consequences: (a) everything that moves with these tables (homing missiles, FlyToTarget, muzzle points) shifts by 1/65536 px per step at facings 16 and 24; (b) the spice spread `(table + 0x7ff) >> 11` (`specials.c:95-96`) gives `-r + 1` instead of `-r` for facing 24 (x) and 16 (y), so bloom spice lands one tile closer on those two headings. Verify by dumping 0x6e2380/0x6fd5d8 from a running original before changing the port.

**P1. (low) Particle drawing rounding** (`fistp` round-to-nearest against truncation) and the hidden-cell test; see the table.

## Port-only behaviour

- `bullet_spawn` refuses distance 0 without bit 8 before allocating, where the original leaks a pool record (B-table note 1). It should be recorded as "awaiting decision" (original defect not reproduced).
- int64 arithmetic in the bullet velocity and steps (`bullet.c:47-52`), where the original overflows in 32-bit. No effect with shipped data.
- `homing_tick` masks the radius with `& 511` and takes `% frames` for the wanted facing (`bullet.c:146`, `bullet.c:160`); the original has neither (it reads out of range for frame counts that do not divide 4096). No effect with shipped data (32 frames).
- `bullet_tick` removes a bullet that moves off the map at the end of the tick; the original keeps it until the next tick's start check. Not visible.

## Corrections to the spec / KNOWN-DIFFERENCES

- Spec 8.6 says "Flag `0x400`: ... the bit `1 << tick` of explosion template byte `+0x01` toggles flag `0x800`". Precisely: bit set → 0x800 cleared (shown), bit clear → 0x800 set (hidden). The muzzle path returns without the rise step.
- Spec 8.5 step 5: the bounce draws its random number before the speed test and bounces on `(rand & 3) != 1`; the height is not reset on a bounce. Step 5/6: the straight landing test is `steps == 0` *before* the decrement and the move (lands on tick N+1).
- Spec 8.5 step 4: the height adjustment runs only when the target altitude is non-zero, and the flip test compares the new facing with the previous tick's facing against a constant 16.
- Spec 8.5 step 6: the spice landing ends with the 3 x 3 tile redraw `0x4368e0`, and the radar pixel is updated only in the level-2 branch.
- Spec 8.3: on distance 0 without bit 8 the record is lost from the free list (original defect).
- Spec 8.2 / port `trig.h`: the 0x432e70 builder also makes the 90-entry tangent table 0x6d1ce8, and the extended-precision note T1.
- Last argument of DamageTiles: the bullet tick passes `flags & 0x40` (the Deviator bit) on the hit paths and `0` on the SOUND path (`0x484316`). The port derives the air burst from the height and the deviation from the template, so a SOUND bullet carrying 0x40 would deviate in the port only (none ships). This belongs to the DamageTiles auditor, together with spec 8.4's description of `0x485eeb` as an "air-burst argument".
- KNOWN-DIFFERENCES: none of B1-B9, E1, E2 or T1 is listed.

### 2C. Aircraft, transport, delivery
| address | name | bytes | status | port file:line | notes |
|---|---|---|---|---|---|
| 0x480479..0x480637 | UpdateUnit state 2, carryall / frigate branch | ~450 | PARTIAL | unit.c:687, transport.c:120 | Logic of the four sub-cases matches (delivery descent / leave, loaded → drop, heading → 21, find request or circle with `+0x55 + 1` on the phase tick and `FlyToTarget(cruise=1)`). Differences: (1) after every sub-case the original falls through to 0x480637 → the harvester test and the guard path (0x480681: phase tick or target, `0x487830`, GuardFire, turret sweep); the port returns at once (unit.c:688). Carriers have no weapon or turret, so no RNG draw is lost; no visible effect found. (2) the loaded and heading cases write `unit->state = 21` directly (transport.c:144, 154) instead of SetUnitState (no bit 31, route fields not cleared). (3) loaded case compares the drop tile with the current tile, original with the next tile `+0x4c` (equal for aircraft). (4) `leave_map` sets UNIT_LEAVING (transport.c:115); original 0x4804c7 does not (the flag is already set by state 21). (5) assignment stores `+0x26 = request +0x10` (the waiting unit's saved state, not a side) at 0x480607; port stores the side (transport.c:169) and reads the saved state from the request later: same effect. |
| 0x4803a8 (kind 15 part) | state 2, bird | 0x42 | PARTIAL | unit.c:680 | rand % width then rand % height, SetUnitState(7): EXACT. Original then continues into the guard path (0x480474 → 0x480637); port returns. No weapon, no draw lost. |
| 0x4803a8 (kind 10 part) | state 2, Death Hand | 0x14 | EXACT | unit.c:677 | SetUnitState(7) and continues, as original. |
| — | state 2, other air units with delivery flag | — | PORT-ONLY | unit.c:689 | No original counterpart. Only strike ornithopters carry 0x800 without kind 2/8; FlyToTarget never returns 0 for kind 9 (no arrival nudge), so they never reach state 2 in either program. Dead code unless a player order sets op 2 (allowed by the kind table for op < 3). |
| 0x481117 | state 7 travel (air and Death Hand parts) | 0xe5 | PARTIAL | unit.c:707 | Frigate starport flag 0x20, cancelled-request return (status 3, not loaded), FlyToTarget(cruise=0) → SetUnitState(2): EXACT. Death Hand: original `SetUnitState(17)` keeps `+0x2f` (10, a vehicle) so state 17 runs DeathHandFlight for 10 more ticks (0x48232d → 0x47cff0: smoke trail, still moving south, burst flag 0x8000 already set so no second burst). Port sets CONSUMED, `death_delay = 0` and writes state 17 directly (unit.c:712..714): the missile and its trail vanish on the burst tick. Ground part (MoveUnit, `+0x14` follow-up) is the parent's area; note that the port resets `previous_state = 1` before SetUnitState (unit.c:744), the original leaves `+0x14` unchanged (0x481231). |
| 0x4806d4 | state 22 climb | 0x16 | EXACT | unit.c:1101 | test before climb, +1 px, SetUnitState(2) at ≥ 60 px. |
| 0x4806ef..0x4809a9 | state 21, delivery carrier | ~700 | EXACT | transport.c:188 | Frigate without starport (flags, step = template speed, 22), other primary starport (dock = tile(x)+1, tile(y)−2 against the next tile), carryall drop-tile check with 0x4a2ce0(8), 1 px descent, 0x486660, frigate end (0x262a5 = 0, 0x457a10), flags `& ~0x300 | 0x4000`, opponent hook 0x406f60. |
| 0x4809ae..0x480da3 | state 21, carryall pick-up / drop | ~1000 | PARTIAL | transport.c:234 | (1) Missing first test 0x4809c8: request status 3 and not loaded → clear 0x200, state 22 (port relies on its later checks). (2) Original turns to the cargo's facing (0x47d7d0) only at exactly 60 px and not loaded; port turns at any height (transport.c:299). (3) Original checks the cargo (state 18, not carried) only at 10 px, after the full descent (0x480c40); port checks before turning and aborts at any height (transport.c:287), and also requires the cargo on the carrier's tile (port-only). (4) Pick-up sets request status 4 (0x480d72), which the manager neither ages nor cancels; port keeps ASSIGNED. (5) Drop sets status 0 directly (0x480bed), port CANCELLED (freed a pass later); port also clears the carrier's `+0x0c` (original keeps it). (6) Drop uses SetUnitState(cargo, +0x26) (0x480b26); port writes `load->state` directly, sets `previous_state = 1`, snaps the cargo to the tile centre and adds a harvester 18 → 11 rule (transport.c:275..279; port-only, unreachable since requests save 11/13/24). (7) Drop marks the cell with side + bit 3 for every unit and, for infantry, also bits 25..27 (0x480b35..0x480bdb); port claims slots via `unit_claim_cells` (only matters for carried infantry, which no request path produces). |
| 0x48235b | state 18 waiting for a carryall | 0xc8 | PARTIAL | transport.c:312 | Original counts a slot with any non-zero status (1, 2, 3, 4) for this unit at this tile (0x482383); port skips CANCELLED (transport.c:318), so a cancelled request drops the unit to idle up to 8 ticks before the original (which waits for the manager to free the slot). Rest (`+0x2c = 0`, show when hidden, guard on phase tick) EXACT. |
| 0x4820b2 (air part), 0x48231d | state 17, aircraft | ~0x90 | PARTIAL | unit.c:1087 | While `+0x2f > 0`: Death Hand → 0x47cff0, others → FlyToTarget(cruise=0). Port passes cruise=true (unit.c:1093) but FlyToTarget tests state 17 first, so equivalent; the Death Hand branch is missing (see state 7). Release of bit 23 via 0x487590: EXACT. |
| 0x4838b8 | common tail, carried unit follows | 0x13c | PARTIAL | unit.c:2176 | Port copies x, y, tile, facing, altitude − 10 px. Missing: turret facing `+0x55` (0x4839c7), `+0x4f = 0` (0x48397a); next tile is set from the carrier's next tile `+0x4c` (port uses tile, equal for aircraft). A carried tank keeps its own turret angle instead of the carryall's heading. |
| 0x47d2f0 | FlyToTarget | 1232 | PARTIAL | unit.c:1132 | Flap, outside test (unsigned bytes vs w+4 / h+4 with 0x800 and 0x4000), arrival nudge (not kind 9, `px/2` toward zero, x then y), squared tile distance, deceleration (`!0x10000 && flags & 0xb00 && d ≤ 16`, ×0.95 via ftol, floor 0x10000), ornithopter bombing (d < 32, d < 16, `tick & 7 == 0`, ModelAddBullet(primary, 0, firer, x, y, x, y, 0xffff, −1)), 0x4000 when empty, 0x400 clear/set, heading `angle/128`, 0x47d7c0 step store, TurnBody unless done, sin/cos step, bit-23 move: matched. Differences: (1) **target coordinates are zero-extended** (`mov cl, [esi+0x48]; shl ecx, 0x15` at 0x47d3cf..0x47d3dd); the port sign-extends (`(int8_t)` at unit.c:1171-1172). A map-edge exit of −4 is stored as byte 252, so in the original a carrier leaving towards the west or north edge steers to tile 252, i.e. east / south across the whole map, and dies once its next tile reaches w + 4 / h + 4. The port flies it the short way west / north. (2) heading arguments `(x − tx) >> 16`, `(ty − y) >> 16` round toward zero in the original (cdq / and 0xffff), arithmetic shift in the port (unit.c:1219): one-pixel angle differences for negative fractions. (3) `+0x4f = 0` not written. (4) port skips the bomb and keeps the ammo when the primary is 0xff (original decrements). |
| 0x47cff0 | DeathHandFlight | 768 | EXACT | unit.c:1908 | Hidden countdown, trail 0x6cec55, north until tile y < −2 (port rounds y to pixels by `>> 16` then `/32`; original divides the 16.16 value toward zero: differs only on a fractional pixel), turn to 16 at `dest_x << 21` (zero-extended in both), burst once (flag 0x8000): template `+0x2f` and 0x6cec56 explosions with flag 0x1000 and velocity (sin, −cos), then 40 × (rand & 31, rand & 7, rand & 0xff, bullet to (x + sin, y + cos), rand & 0xffff fall speed only when the bullet exists). |
| 0x47d7c0 | step store | 16 | EXACT | unit.c:1220 (`unit->step = speed`) | |
| 0x47d7d0 | TurnBody (aircraft) | 176 | PARTIAL | unit.c:1114 (`air_turn`), transport.c:299 | Ties: original turns −1 when both ways are 16 steps (0x47d83a `jae`); `step_facing` turns +1 when current > wanted. The carryall pick-up uses `unit_turn_body` (the 0x47c1e0 port, which also sets the stand animation, harmless for a carryall). |
| 0x482a04 | carryall request (states 11, 13, 24) | 0x56 | EXACT | unit.c:1254, transport.c:26 | thresholds 0x6b13a0 / 0x6b13a4, `+0x4f` and bit 28 gates, unsigned compare. |
| 0x455bc0 | free request slot | 0x50 | EXACT | transport.c:38 | `side + 0x245c0` (live carryalls) and the first status-0 slot. The state-18 return of 0 is unreachable from 0x482a04. |
| 0x455c20 | AddToQueue | 0xf7 | PARTIAL | transport.c:31..55 | Original picks the slot first (0x455bc0) and only then frees this unit's pending entries; the port frees first and then picks, so it can reuse the unit's old slot where the original takes the first other free one. Carrier field `+8` is not written by the original. |
| 0x455d20 / 0x455d90 | FindRequestForCarrier | 0x170 | EXACT | transport.c:61 | First pending slot whose pick-up no idle, non-delivery carryall is strictly nearer to. |
| 0x4082e0 | squared tile distance from position | 0x60 | EXACT | transport.c:20 | Port uses tile bytes; aircraft tiles come from the position. |
| 0x4560a0 | request manager | 0x154 | PARTIAL | transport.c:81 | (1) **Assigned requests (status 2) also expire** after 80 passes (`cmp al, 1 / cmp al, 2` at 0x45618b..0x456197): unit set back to its saved state, status 3; the port expires only PENDING (transport.c:101). A carryall flying more than 640 ticks to its pick-up loses its job in the original. (2) The slot count shrinks while it exceeds `+0x2688d` (all carryalls incl. delivery carriers, 0x43d619 / 0x4408fe); the port compares with `live_carryalls` (`+0x245c0`, without delivery carriers), and `carryalls_in_requests` (side.h:91) is never maintained. (3) No status 4 in the port. |
| 0x456e10 | delivery tick | 0x4e0 | PARTIAL | delivery.c:176 | Frigate voices (quarters of StarportFrigateDelay, interval delay/2), launch at the map edge, counters (`0x245c0`, `0x24780`, per template), REINFORCE unless action 4, flags 0x8000b00, single-delivery flag, frigate wait while one lives, dock = tile + (1, −2): EXACT. Differences: spawn failure (known entry; also applies to the frigate path, see corrections); without a primary starport the original calls 0x4579e0 and **returns** (later slots wait for the next pass, the delivery stays launched); the port refunds through `production_starport_refund` and continues. |
| 0x4579e0 | starport refund on a missing starport | 0x24 | PARTIAL | production.c:837 (called from delivery.c:198) | Original refunds `+0x24540` (the paid order total) with 0x4556d0 and zeroes it. The port's refund only returns not-yet-purchased picks (`starport_ordered`), which `production_starport_purchase` already zeroed, so **the paid total is not refunded** on this path. Reached only when the starport vanished without 0x4568c0 having cancelled the order first. |
| 0x457a10 | clear order total | 0xb | EXACT | transport.c:226 | |
| 0x486660 | unload one unit | 0x2d0 | EXACT | delivery.c:208 | Interval 4 / 8, masks 0x3f8 / 0x3e8, `+0x2b` > 40 (carryall → 22) / > 80 (give up), difficulty-0 odd-entry skip for hostile sides, spawn at the next tile, harvester 11/11 with 0x4a2a80 (frigate, via unit_spawn) or 0x4a2b80 dock (carryall), 0x486510, state 7 / 26, flags 0x40000 / 0x80000, `+0x2e = slot`, 0xfe even when the spawn fails. Port-only `map_contains` guard. But see the `+0x2b` finding: the counter runs faster in the original. |
| 0x486930 | map edge | 0xba | EXACT | delivery.c:81 | Unsigned `dx < dy` only differs for tiles already outside the map. |
| 0x486510 | landing cell | 0x146 | EXACT | delivery.c:26 | |
| 0x4a2b80 | nearest building of a kind (dock out) | 0xe7 | EXACT | unit.c:310 + delivery.c:243 | far-x/y Manhattan, 16-bit compare, out = origin + exit. |
| 0x4869f0 | air strike launch | 0xee | PARTIAL | orders.c:319 | Three ornithopters, margin `i × 3`, flags 0x10800, 12 bombs, 60 px, facing = edge facing: EXACT. **Start point differs**: the order handler (0x4405a0..0x4405e5) passes the tile of 0x455e30's result, the top-left of the view centred on the side's palace / best building (the "home" view), as the start; the port starts from the edge nearest the target (orders.c:322). |
| 0x455e30 | home view position | 0x260 | MISSING (for the strike) | — | Picks primary `+0x26098` or the building with the highest template byte `+0x84` (`0x6d5108`), centre minus half the view, clamped; fallback a kind-6 unit (and selects it when asked), else the current view. Not used by the port's strike. (Interface callers 0x42dab3 / 0x4308a7 are outside this area.) |
| 0x486ae0 | Death Hand launch | 0x16c | EXACT | orders.c:292 | Primary palace slot 0x260aa, tile toward zero + template offsets +0x62/+0x63, flags 0x200000, `+0x29 = 20`, SetUnitState(7), palace flag 0x20, DEATHLAUNCHED to everyone. Port-only: clears UNIT_TURRET_LOCKED (orders.c:309), clamps the palace tile, writes state 7 directly. |
| 0x485103..0x4851a2 | KillUnit carryall request release | 0xa0 | EXACT | combat.c:518 | status 2 with this carrier → SetUnitState(saved), status 3. |

## Findings ranked by player-visible impact

1. **Medium — leaving carriers' direction (0x47d3c8..0x47d3dd vs unit.c:1171).**
   FlyToTarget zero-extends the destination bytes. After a delivery the exit
   tile from 0x486930 is −4 for the west / north edges, stored as 252, so the
   original steers the carryall or frigate east / south across the whole map
   before it disappears at w + 4 / h + 4. The port sign-extends and leaves by
   the near edge. Worth one runtime check (watch a carryall delivered near the
   west edge) before changing the port.
2. **Medium — air strike origin (0x4405a0..0x4405e5, 0x455e30 vs
   orders.c:319).** The original strike enters from the map edge nearest the
   side's home view (palace), and flies across to the target; the port enters
   from the edge nearest the target, so the strike arrives sooner and crosses
   different defences.
3. **Medium — assigned carryall requests expire (0x4560a0 0x45618b vs
   transport.c:101).** After 80 manager passes (640 ticks) a request still
   assigned to an inbound carryall is cancelled and the waiting unit resumes
   driving; the carrier turns back (state 7 cancelled-request test). Port
   keeps the job alive until pick-up.
4. **Low-medium — paid starport order not refunded (0x4579e0 vs
   production.c:837).** When the frigate is due and no primary starport
   exists, the original refunds the paid total `+0x24540`; the port refunds
   only unpurchased picks (already zero), so the money is lost.
5. **Low-medium — Death Hand after the burst (0x481138, 0x48232d vs
   unit.c:712).** The original missile keeps flying south with its smoke
   trail for 10 dying ticks; the port removes it on the burst tick.
6. **Low — blocked-drop give-up timing (port-only gate unit.c:2105).** The
   prologue's `+0x2b` count on the phase tick (0x480371) also runs for
   delivery carriers, so the 40 / 80 limits of 0x486660 are reached about
   1.5× (carryall) / 2× (frigate) sooner than in the port, which skips the
   prologue count for UNIT_DELIVERY_FLIGHT.
7. **Low — carried unit's turret (0x4839c7 vs unit.c:2185).** The tail copies
   the carryall's `+0x55` onto the cargo's turret; the port does not.
8. **Low — state 21 pick-up order (0x480a6a..0x480c4c vs transport.c:287..300).**
   Original turns only at 60 px, descends fully, then validates the cargo;
   port validates first at every height and turns at any height; status 4 and
   the status-3 early exit are missing.
9. **Low — state 18 with a cancelled request (0x482383 vs transport.c:318).**
10. **Low — request slot order (0x455bc0 / 0x455c20 vs transport.c:31..43) and
    the slot-count shrink counter (`+0x2688d` vs `live_carryalls`).**
11. **Low — tie direction of aircraft turns (0x47d83a vs unit.c:152).**
12. **Low — heading rounding (0x47d6aa..0x47d6c4 vs unit.c:1219) and
    `+0x4f = 0` in FlyToTarget / tail.**

## Port-only behaviour

- unit.c:689 leave-the-map branch for non-carrier air units with the delivery
  flag (unreachable in normal play).
- transport.c:115 sets UNIT_LEAVING in `leave_map`.
- transport.c:277 harvester 18 → 11 on drop (unreachable).
- transport.c:268..273 cargo snapped to the tile centre, steps and blockTo
  cleared on drop; transport.c:287 tile-equality test at pick-up.
- transport.c:93 cancels a request whose unit record is not a unit.
- unit.c:2105 `+0x2b` not counted for delivery carriers (see finding 6).
- orders.c:309 clears UNIT_TURRET_LOCKED on the Death Hand; orders.c:302..303
  clamps the palace tile.
- delivery.c:217 `map_contains` guard; delivery.c:154 voice interval capped at
  32767.
- unit.c:1172 sign-extended destination (finding 1).

## Corrections to docs/KNOWN-DIFFERENCES.md

- "lost delivery after a failed carrier spawn": accurate for the carryall
  (`je 0x4572f2` returns from 0x456e10). The frigate path loses its delivery
  too when 0x43d2e0 fails (0x4571db → 0x457274: `launched` stays 1) but does
  not skip the later slots; the port retries both. Worth adding.
- "stray frame under an empty carryall": not re-checked here (drawing code);
  the flag 0x20000000 is set at launch for a one-unit carryall delivery
  (0x4572b8) and nothing in 0x486660 / state 21 clears it, consistent with
  the entry.
- New entries are needed for findings 1..6 (none is listed).

## Spec notes

- 7.1.1 "carryall request table": `+0x10` is copied into the carrier's
  `+0x26` at assignment (0x48060d); status 4 = "picked up" exists
  (0x480d72) and is neither aged nor cancelled by the manager.
- 7.1.1: the manager expires pending **and assigned** requests after 80
  passes; the slot count shrinks against `+0x2688d` (all carryalls), not
  `+0x245c0`.
- 7.1.2 state 17: aircraft call FlyToTarget with cruise 0; the Death Hand
  calls DeathHandFlight while `+0x2f > 0` (10 ticks).
- 7.1.2 "FlyToTarget": the destination bytes are unsigned (exits at −4
  become 252).

### 2D. Ground states, unit record, crates
| address | name | bytes | status | port file:line | notes |
|---|---|---|---|---|---|
| 0x486130 | SetUnitState | 624 | EXACT | unit.c:94 | all three permission tables decoded and match (0x486310/0x48633c/0x486370); rules for 17/23/30/31/14/15/16, op 9 / op 2 handling match. Spec 7.1 line "resets +0x14 to 1" is wrong: only op 2 resets it (0x4862e8/0x4862f8). |
| 0x43d2e0 | ModelAddUnit | 1824 | PARTIAL | unit.c:362 | carryall branch (0x43d5ed..0x43d6ac) MISSING: a new carryall is moved to the nearest map edge (0x486930), faces inwards, gets the spawn tile as destination and state 7 (flies in); port leaves it on the spawn tile. Flags copied whole from template +0x38, port masks to 0x8000/0x800000. "ReachedUnitLimit" message on a full pool (0x43d9d1) not shown. Counter side+0x2688d not kept. Hunt rule tests 0x794154 (port: game_type == CAMPAIGN, unverified for skirmish). |
| 0x47fe60 (prologue) | UpdateUnit prologue | ~1350 | PARTIAL | unit.c:2030 | see findings D3-D6: early return for dying infantry (port only), regen test `hp*2 < max` vs port `hp < max/2`, attacker of a free record dropped (original only warns), target drop rule differs (diplomacy), deviation timer: per-unit phase tick, decrement and return on different ticks, hit shortens deviation by 30 (0x4802c0), original side must still be playing (0x487d80); +0x2b gated by delivery flag in port only. Smoke RNG order matches. |
| 0x4803a8 | state 2 idle (ground part) | - | PARTIAL | unit.c:669 | harvester not on spice never guards in the original (0x480637 → tail); port guards. Infantry set to animation 0 every idle tick (0x4803f6) missing in port. Bird continues into the guard path. |
| 0x480da3 | state 3 hunt | 732 | EXACT | unit.c:1481 | spot-checked range test, sandworm drop, air/carried shot, phase gating, 0xc0 search, guard + sweep. Port comment says "State 9". |
| 0x48107c / 0x4810a2 | states 4 / 5 | 76 | EXACT | unit.c:1543,1553 | |
| 0x4810ee | state 6 | 20 | EXACT | unit.c:1563 | |
| 0x481240 | state 8 move to tile | 434 | EXACT | unit.c:749 | |
| 0x4813f2 | state 9 step aside | 355 | EXACT | unit.c:798 | port adds map_contains guard on neighbours |
| 0x481555 | state 10 | 120 | PARTIAL | unit.c:1568 | original calls SetUnitState(+0x14) raw and keeps +0x14; port maps 1 → 2 and resets +0x14 = 1 (affects a later op 2, which restores +0x14) |
| 0x4815cd | state 11 | 54 | EXACT | unit.c:841 | |
| 0x481603 | state 12 harvest | 1177 | PARTIAL | unit.c:850 | radar pixel set only for level 1 (0x4817c0); port sets it for every level and again for the 3x3 block. Occupant of the thicker cell found with UnitOnTile 0x4a1e70 (one unit, current or next tile); port scans all units by current tile. Level table, tiles 0x319 / 0x2ed, level 6/7 → 2, delay, dust id match. |
| 0x481a9c | state 13 return | 595 | PARTIAL | unit.c:930 | dock push: original asks the one unit UnitOnTile returns (0x481bd0, plus 0x487700 test); port pushes every unit on the dock. |
| 0x481cef | state 14 enter | 369 | EXACT | unit.c:999 | |
| 0x481e60 | state 15 unload | 469 | EXACT | unit.c:1029 | |
| 0x482035 | state 16 leave | 125 | PARTIAL | unit.c:1061 | with no spice the original calls 0x486510 (3x3 free drive-on cell, `(flags & 0x3f8)==0 && flags & 0x2000`, last match wins); port uses find_free_neighbour (0x446420). |
| 0x4820b2 | state 17 dying (ground) | 681 | PARTIAL | unit.c:1087, movement.c:704 | units with flag 0x400000 (consumed) or 0x40 never release cells (0x4820f2); port releases cells of consumed units too → MCV deploy clears bit 3 of the new yard's centre cell, and a deviated/transferred unit's old record clears bit 3 under the new copy (finding D1). Original has no sandworm branch (worm takes the vehicle path). |
| 0x482423 | state 23 engineer / saboteur | 770 | PARTIAL | unit.c:1963 | per-template destroyed counter side+0x25418[victimSide + tpl*8] not kept (both branches). Rest matches. |
| 0x482725 | state 24 go to pad | 735 | PARTIAL | unit.c:1626 | new pad search 0x4a2b80 is Manhattan from +0x18/+0x19 below 0x4000 (port: squared distance from origin); in that branch arrival is only MoveUnit == 0. |
| 0x482a5a | state 25 repair | 480 | PARTIAL | unit.c:1657 | original finishes a step first (0x482a5a); checks the building under the unit's tile (0x4a2240) is its own; LOWMONEY once after a paid tick that empties the pools, flag 0x50eff0 cleared again at ≥100 credits; a failed payment is silent. Port: no step finish, uses stored pad index (repairs from anywhere), LOWMONEY on failed payment, flag never reset here. Full test is `==` in the original. |
| 0x482c3a | state 26 leave pad | 293 | EXACT | unit.c:1266 | RNG order matches |
| 0x482d63 | state 27 worm hunt | 1151 | PARTIAL | unit.c:1730 | see D7 |
| 0x4831e2 | state 28 worm target | 363 | DESCRIBED | unit.c:1798, 1702 | see D8 |
| 0x48334d | state 29 worm sleep | 140 | PARTIAL | unit.c:1824 | wakes on the tick after +0x25 reaches 0 (port one 101-tick period later); eaten count not reset, flag 4 (hidden) not cleared on waking; port resets cargo and clears hidden |
| 0x4833d9 | state 30 MCV deploy | 435 | PARTIAL | unit.c:1294 | see D2 |
| 0x48358c | state 31 Devastator | 342 | PARTIAL | unit.c:1844 | original: SetUnitState(17) first, then EX_DEVDEATH, lost counters +0x24a08 / +0x24a10[tpl], then DamageTiles; port blasts first and kills through unit_kill → ordinary death path (death explosion, UNITLOST voice and kill credit possible). |
| 0x4836e2 | state 32 thumper | 470 | EXACT | unit.c:1873 | sound gate = viewport + shroud + not already playing (port world_sound_if_seen, assumed equivalent) |
| 0x481102 | state 33 | 23 | N/A | - | no caller sets op 33 (searched text.asm); port default branch unreachable |
| 0x4838a5 / 0x4838b8 | states 19/20 stubs, tail | - | see part C | | |
| 0x47c1e0 | TurnBody | 144 | EXACT | unit.c:164 | |
| 0x47c270 | TurnTurret | 144 | EXACT | unit.c:179 | |
| 0x47c380 | SetAnimation | 128 | EXACT | unit.c:197 | |
| 0x47c400 | infantry animation step | 304 | EXACT | unit.c:223 | table 0x4e3a90 matches ANIMATION_RANGE; fidget turn uses 0x47d7d0, port unit_turn_body (same effect for a standing soldier) |
| 0x47c530 | idle turret sweep | 80 | EXACT | unit.c:270 | |
| 0x47d880 | MoveUnitSimple | 1584 | PARTIAL | movement.c:997 | known entry; extra details in D9 |
| 0x47fdc0 | ScatterUnitsOnTile | 160 | EXACT | unit.c:515 | |
| 0x4854d0 | on building cell | 96 | EXACT | unit.c:487 | |
| 0x487700 | displaceable | 48 | EXACT | unit.c:494 | |
| 0x487d80 | deviated and old side alive | 80 | MISSING | - | port never checks the original side is still playing |
| 0x486510 | free drive-on cell in 3x3 | 336 | PARTIAL | delivery.c (cited) | not used by state 16 in the port |
| 0x4a2b80 | nearest building of kind | 230 | PARTIAL | unit.c:310 | refinery copy exact; repair pad copy differs |
| 0x4a2a80 | least used refinery | - | not re-checked | unit.c:288 | |
| 0x4351b0 | nearest active thumper | 304 | DESCRIBED | unit.c:1688 | original: row-major cell scan, sand bit 16 + infantry slots, UnitOnTile kind 14 state 32, nearest by Manhattan |
| 0x4352e0 | nearest vehicle on sand | 300 | DESCRIBED | unit.c:1702 | original: worm's own cell with bit 3 wins at once; else row-major scan of cells with bits 16 and 3, Manhattan, strict < |
| 0x486e70 | crate / bloom pick-up | 1440 | PARTIAL | specials.c:201 | see D10 |
| 0x487410 | stealth crate | 144 | EXACT | specials.c:240 | |
| 0x436660 | crate lookup | 156 | not in area (specials) | | returns type, deactivates crates, keeps blooms (0x436da0) |
| 0x455490 | house version of a template | ~200 | MISSING | - | used by the unit crate |
| 0x487730 | re-shroud after hide crate | 144 | MISSING | - | 8 × 0x434cc0 then 0x435fe0 per own building |

### Findings (part D)

- **D1 high — consumed units release their cells when they die (unit.c:1097, movement.c:704).** 0x4820f2 skips the release for flags 0x400040. The port releases anyway: after an MCV deploys (death_delay 0, unit.c:1330) the next tick clears bit 3 of the construction yard's centre cell; after a deviated unit returns (unit_transfer_side, unit.c:2221) the old record clears bit 3 under the new copy standing on the same tile, so other vehicles may drive into it. Engineers / saboteurs only lose a slot bit already cleared.
- **D2 medium — MCV deploy (0x4833d9, unit.c:1294).** `or edi, 0x600000` at 0x483575 goes to the *unit* flags (not drawn, consumed); the port also ORs 0x600000 into the new yard's building flags (unit.c:1327: HAS_SKIRT | NO_CONCRETE), port only — the yard gets a skirt and leaves unbuildable ground when destroyed. Placement failure writes state 2 directly (no SetUnitState, so no restore of +0x14); the port calls unit_set_state. The original leaves +0x2f (10 ticks) before the record goes; the steps branch restores the destination from +0x50 first. Hit points: `int(tplHp * float(unitHp / unitMax))` via x87, port integer math (off by one possible). Missing yard template loops for ever in the original (port returns) — not in KNOWN-DIFFERENCES.
- **D3 medium — target drop in the prologue (0x4800c9..0x480114, unit.c:2058).** Original drops a unit target only when dying, or hidden/consumed/carried *and* hostile (diplomacy != 0), or carried and not air; a building target only when dying. Port also drops any friendly target and any building whose side is friendly, and hidden/consumed targets of friendly sides. Forced attacks on own / allied objects stop at once in the port (see part A for the order path).
- **D4 medium — Deviator return (0x48029f..0x48035c, unit.c:2074).** Original: on the unit's phase tick (not `ticks & 7 == 0`), not while carried, the timer drops by one; at zero (a later phase tick) and off a building cell and not consumed, flag 0x1000 cleared, 0x80 set, transfer through 0x456200. Each hit (flag bit 0) cuts 30 from the timer (0x4802c0..0x4802d2). Only when the original side still plays (0x487d80). Port: global tick, same-tick return, no hit reduction, no 0x80 flag, no alive check; unit_transfer_side releases cells before spawning, so a failed spawn (side gone) leaves an unreleased unit (unit.c:2202).
- **D5 low — dying infantry return early from the prologue (unit.c:2040)**, port only; regen threshold `hp < max/2` vs `2*hp < max` (unit.c:2042); attacker in a free record dropped (original only warns, 0x480009).
- **D6 low — idle (unit.c:669).** Harvesters off spice guard in the port; infantry are not reset to animation 0 every idle tick (0x4803f6).
- **D7 medium — sandworm hunt (0x482d63, unit.c:1730).** Arrival with nothing eaten: +0x25 = 0 (retarget next tick); port always waits 50. Hidden flag cleared on every arrival. Blocked test is +0x75 (route mode) with FindFreeNeighbour 0x446420 as new destination, or sleep with 0x6b13b8 when none; port tests +0x7a and re-targets a vehicle, never sleeps. While flag 4 is set (after waking) no sand particles and no worm sign (0x482ffa); port has no such gate. Victim taken from UnitOnTile (one unit); port scans lists.
- **D8 medium — sandworm target choice (0x4831e2, unit.c:1798).** Original: nearest active thumper by Manhattan (0x4351b0); then the vehicle nearest to *that thumper* (0x4352e0) is taken when within 4 tiles on both axes, else the thumper; without a thumper the nearest vehicle on sand (worm's own cell first), and only then the appetite test (FedSleep); nothing → random x then y. Port: one list scan, squared distance from the worm, thumpers ranked first in list order, appetite tested before anything, next tile reset and hidden cleared (port only). Combined with D7/state 29, a fed worm in the original stays fed for ever (eaten never reset) and sleeps whenever it sees a vehicle; the port resets eaten on every wake.
- **D9 low — MoveUnitSimple (0x47d880, movement.c:997)**, extends the known entry: the infantry branch is chosen by the infantry flag (0x47d95c reads the overwritten argument slot), so infantry use the slot offsets of 0x4d4090 and divide by the current step +0x00 even without blockTo (state 23 walks onto a slot, port to the centre); vehicles divide by template speed with no clamp (0 steps underflows to 255 at 0x47dd68), port clamps 1..100 / 1..255; the tile is handed over only when `--steps < half` (never for a 1-step move), port also at steps == 0, and snaps.
- **D10 high — crate pick-up (0x486e70, specials.c:201).** Explosive crate (type 1) MISSING: EX 0x6cec52 + sound and DamageTiles(centre, 0, bullet 0x6cec2f, side, 0xffff, 0) — the port does nothing. Cash, reveal, hide and stealth crates spawn their explosion (0x6cec4e / 4d / 4f / 50) with a sound for the local side: missing. Hide crate also runs 0x487730 (re-reveal round own buildings): missing. Unit crate: `rand % unitTemplateCount` mapped through 0x455490 (the house's own version), rerolling kinds 5, 8, 9, 2, 10; infantry give five soldiers each drawn again until infantry (different types possible); port draws `rand % 24`, no house mapping, five of one type — different RNG draw count. Return value: 1 only for the unit crate (`[esp+0x13] = 1` at 0x4871fa / 0x487234), 0 for every other type and for blooms → corrects the KNOWN-DIFFERENCES "unverified" entry: MoveUnit re-plans only after a unit crate.
- **D11 medium — new carryalls fly in from the map edge (0x43d5ed, unit.c:436)**, missing in the port (built or preplaced carryalls appear on their tile).
- **D12 medium — repair pad (states 24/25)**: port repairs without finishing the step and without standing on the pad (state 25 uses the stored index); LOWMONEY timing differs.
- **D13 medium — Devastator self-destruct dies through the damage path in the port** (extra death explosion / voice / counters), original sets state 17 before the blast.
- **D14 low — engineer / saboteur** per-template destroyed statistics (+0x25418) not kept (score screen only).
