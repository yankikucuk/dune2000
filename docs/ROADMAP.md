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
4. **Units** (done): movement (`CanUnitUseSquare`, `FindPath`, `MoveUnit`),
   creation, state rules, turning, infantry animation, harvesting, death,
   crates, unit sprites (spec 7.1, 10; ADR 0006). Left for later: hunt /
   attack states (6), carryall and air flight (5), repair pad (5),
   sandworm, MCV deploy, Devastator and thumper (5 / 6).
5. **Buildings, production, economy** (done): placement, concrete, walls,
   building tick, destruction, sale, capture, production records,
   buildable set, build factors, repairs, power, starport, deliveries
   with carryall and frigate flights, MCV deploy, building sprites
   (spec 6.5–6.7, 7.3). Left for later: turret fire and damage (6),
   carryall requests for harvesters (6), repair pad states (6).
6. **Combat** (done): weapon choice, range tests, spiral target search,
   ShootTarget for units and turrets, DamageTiles with armour, deaths and
   counters, homing missiles, sonic waves, wall detonation, crushing,
   cloaking, hunt / attack / attack-tile states, engineer capture and
   saboteur entry (spec 8, 7.1). Left for later: carryall requests,
   repair pad, sandworm, Devastator, thumper, Death Hand, deviation.
7. **Interface** (in-game part done): order queue with latency, selection,
   mouse and key mapping, cursor modes, sidebar with icon columns, clock
   sweep, power bar, radar, credits, messages, placement cursor, fonts,
   UI_ENG and UIBB graphics (spec 7.2, 11.4, 11.5). Left: the menu page
   scripts and the widget engine (11.2, 11.3), the score screen (11.6),
   save and load (11.7).
8. **Opponent** (done): the parameter record with the Init defaults,
   ActivateAI, DoAI with MCV deploy, GroupNewUnits, repairs, harvester
   monitoring, unit production, overrides, attack groups, defence,
   MonitorGroups (attack, protect, returning, repair, rampaging, defend
   area), MonitorBuildings, RebuildBuildings with the placement score,
   upgrades, carryall orders and starport purchases (spec 9). Left:
   DoSpecialWeapons, DoProtection airlifts, DoRepairUnits (need the
   special units and the repair pad).
9. **Audio** (done): the .AUD decoder, SOUND.RS, the six-channel sample
   manager with the steal policies, positional effects, the two voice
   queues with intervals and uniqueness, house voices for the messages,
   unit responses, music looping from `music/<stem>.aud` when present,
   SDL3 audio output; the core raises sound events only (spec 5). Music
   track rotation per house is left for the campaign flow.
10. **Campaign flow** (core done): conditions and events of the mission
    script, side status flags, the automatic outcome, the result banner
    with the countdown, mission progression through the campaign table
    (`--campaign A|H|O`), the mission's own tileset, saved games in the
    port's format (F5 / F8 with `--save`; those keys were removed on
    2026-11-13 under the owner's decision 24, saves go through the in-game
    menu). Left: the briefing and score
    pages, the globe, menus and the widget engine (11.2, 11.3, 11.6),
    high scores.
11. **Special units** (done): the carryall request table with lifts for
    far harvesters and repair runs, the sandworm (hunt, target, sleep,
    thumper attraction, worm signs), the Devastator self-destruct, the
    thumper, the Deviator side transfer and return, the repair pad states,
    the Death Hand flight and burst, ornithopter strikes and saboteur /
    fremen launches through order 48.
12. **Menus and the widget engine** (done): the binary `.uil` parser,
    the eleven widget types, the command table with the original ids,
    the variable registry, deferred navigation with the page stack,
    mouse / keyboard / text events, UI_GFX images in 8-bit (ADR 0004),
    the main menu → difficulty → house → globe → briefing → game →
    score flow, the in-game menu (ESC) with load / save / delete /
    restart / abort, the options page driving speed and volumes, the
    skirmish page, the score page with the 11.6 formulas and `hs.dat`
    high scores, the globe with the 27 region outlines, the skirmish
    set-up from the practice mission (start flags, MCV, TECHPOS starting
    units, option overrides, computer sides). Left: the credits scroller.
13. **Movies and music** (done): the VQA reader (LCW, hicolor 4 x 2 /
    4 x 4 codebooks with VQFL replacements, the 0x488c20 block commands,
    IMA sound), full-colour playback with skip, the intro films at
    start-up, music from the CD's MUSIC directory with the campaign
    rotation.
14. **Colour depths** (done): 16-bit mode (the retail default) with the
    .R16 pictures and per-sprite palettes beside the 8-bit mode, switched
    live from the settings page; interface voices and sounds of the
    sidebar (BUTTON, S_ICONSCROLL / S_ENDSCROLL, Guarding, Retreat,
    Primary, Cancelled).
15. **macOS bundle** (done): `Dune 2000.app` with the icon, SDL3 in
    Contents/Frameworks, the data in Contents/Resources, data discovery
    and per-user saves (`packaging/macos/`). Windows and Linux packaging
    later.
16. **Play-test round 4** (done): the jukebox page (music list, play,
    stop), the infantry animation step in every state (walking, firing
    and dying soldiers no longer freeze), in-game tooltips over the map,
    the sidebar icons with prices, the sidebar buttons and the power bar.
17. **Play-test round 5** (done): selection boxes and health bars as in
    the display list pass (bar image, corners, two-pixel health line,
    cargo blobs, group digit); vehicles leaving a cell keep its side bits
    and move orders keep the pending step, so building cells no longer
    lose their owner and no reservation is left behind (both refused
    placement next to a free spot); S_BUILDUPGRADE when an upgrade starts;
    building skirts on the bottom two rows of the building itself and the
    original bare-ground tiles when a skirt or a slab goes.
18. **Play-test round 6** (done): the sidebar columns scroll again (the
    icon count was taken with an empty buffer), the STARPORT tab shows
    only while the side owns a starport and the UPGRADE tab only while an
    upgrade is possible (0x431313); one upgrade at a time, as in the
    original.
19. **Behaviour and animation audit** (done): explosions and bullets
    drawn with their draw modes, cloaking, aircraft shadows, turret
    recoil, target flashes, building build-up / sell / activity layers;
    firing geometry, building guard and destruction, unit deaths and
    damage, special units and carriers, the whole harvester cycle
    (search, docking, unloading, leaving, refinery choice) checked
    against the disassembly, then the sonic wave's lens, the worm's sand
    particles and the joint display list of buildings and ground units
    (sorted by screen y, infantry under vehicles first).
20. Network play (deferred).

The project grows into three editions on one core (exact copy, Classic,
Forever); see [ADR 0005](adr/0005-three-editions-one-core.md). Everything
above is the exact copy, which comes first.

Original behaviour that audits found but the port does not reproduce yet
is listed in [KNOWN-DIFFERENCES.md](KNOWN-DIFFERENCES.md).
