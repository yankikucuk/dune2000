# Roadmap

Milestones, in order. Each one ends with a running build on the three
platforms and passing tests.

1. **Map view** (done in the scaffold): palette, `.R8` tileset, `.MAP` and
   tile attributes, software tile pass, SDL3 presentation, scrolling.
2. **Data layer** (done): `Templates.bin`, `ARMOUR`, `SPEED`, `VARS`, `TILEDATA`,
   `BUILEXP`, `.MIS`, `campaign.uib`, `DATA.R8` sprite tables (spec 2, 3, 4.3).
3. **World** (done): sides and the record pool, map specials, shroud and
   radar, the tick loop and clock (spec 6); explosions and straight-flying
   bullets so spice blooms burst. Left for later milestones: unit shroud
   reveal (4), crate pick-up (4), damage and homing (6).
4. **Units**: movement (`CanUnitUseSquare`, `FindPath`, `MoveUnit`), the
   state machine, harvesting (spec 7.1, 10).
5. **Buildings, production, economy**: placement, construction, upgrades,
   credits, power, starport, deliveries (spec 6.5–6.7, 7.3).
6. **Combat**: weapons, bullets, explosions, damage (spec 8).
7. **Interface**: sidebar, orders and input mapping, page scripts and the
   widget engine, text and fonts (spec 7.2, 11).
8. **Opponent**: activation, groups, `MonitorGroups`, base building (spec 9).
9. **Audio**: effects, voices, music (spec 5).
10. **Campaign flow**: missions, events, briefings, globe, score, saves
    (spec 3, 6.9, 6.11, 11.6, 11.7).
11. Network play (deferred).
