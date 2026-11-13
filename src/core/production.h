/* Production and economy (engine-spec-v2 area 5: production.md,
   costs-and-rules.md, buildable-set.md, credits.md,
   starport-and-delivery.md): costs, build speeds, the buildable set,
   DoIconBuild, repairs, power and the starport. */
#ifndef DUNE2000_CORE_PRODUCTION_H
#define DUNE2000_CORE_PRODUCTION_H

#include "core/side.h"

#include <stdbool.h>
#include <stdint.h>

struct World;

#define PROGRESS_COMPLETE 0x5a00

/* Messages the economy raises for the local side (voices of the audio
   milestone); kept as an enum so tests can observe them. */
typedef enum GameMessage {
    MESSAGE_NONE = 0,
    MESSAGE_BUILD_READY, MESSAGE_UNIT_READY, MESSAGE_BUILDING, MESSAGE_TRAINING, MESSAGE_ON_HOLD,
    MESSAGE_CANCELLED, MESSAGE_LOW_MONEY, MESSAGE_LOW_POWER, MESSAGE_POWER_DOWN, MESSAGE_POWER_UP,
    MESSAGE_RADAR_ONLINE, MESSAGE_SILOS_NEEDED, MESSAGE_NEW_OPTIONS, MESSAGE_AIR_STRIKE_READY,
    MESSAGE_SABOTEUR_READY, MESSAGE_FREMEN_READY, MESSAGE_DEATH_READY, MESSAGE_DEATH_PREPPING,
    MESSAGE_CANT_BUILD, MESSAGE_FRIGATE_IN, MESSAGE_REINFORCE, MESSAGE_PORT_ORDER, MESSAGE_SELL,
    MESSAGE_REPAIR_UNIT, MESSAGE_UNIT_REPAIRED, MESSAGE_BUILDING_LOST, MESSAGE_CAPTURE, MESSAGE_UNIT_LOST, MESSAGE_UNDER_ATTACK,
    MESSAGE_HARVESTER_ATTACKED, MESSAGE_MISSION_WON, MESSAGE_MISSION_FAILED, MESSAGE_TEXT,
    MESSAGE_GUARDING, MESSAGE_RETREAT, MESSAGE_PRIMARY,  /* interface voices: guard / retreat buttons, set primary */
    MESSAGE_BUILD_UPGRADE,                      /* "Upgrading" when an upgrade starts or resumes (0x43ee74) */
    MESSAGE_DEATH_LAUNCHED,                     /* "Death Hand launched", heard by every player (0x486c0c) */
    MESSAGE_WORM_ATTACK,                        /* a worm ate one of the player's units (0x482ede) */
    MESSAGE_CANT_DEPLOY,                        /* a selected MCV clicked where the yard cannot go (0x42d2b7) */
    MESSAGE_ALLY_LINE,                          /* order 27: "<player> Ally <UI_Computer>" (0x43fbb0) */
    MESSAGE_BREAK_ALLY_LINE,                    /* order 27: "<player> BreakAlly <UI_Computer>" (0x43fc9f) */
    MESSAGE_BROKEN_ALLY_LINE,                   /* order 27: "<UI_Computer> BreakAlly <player>" (0x43fd4b) */
    MESSAGE_LOW_MONEY_AT_ONCE                   /* LOWMONEY without the 2000-tick interval: a refused starport pick (0x43eab9), a building, unit or upgrade pick without money (0x43da97, 0x43d08b, 0x43ee19) */
} GameMessage;

/* Cost and speed level of a side: the difficulty for the local side, 1
   for everyone else (0x42a890 / 0x42a840). */
int production_level(const struct World *world, const Side *side);
int32_t production_unit_cost(const struct World *world, const Side *side, int template_index);
/* BuildingCost (0x42aac0): the dword +0x1c + index * 4 of the template
   (index 0 the price, level + 1 the next upgrade), scaled like UnitCost. */
int32_t production_building_cost(const struct World *world, const Side *side, int template_index, int index);

/* Build factors in percent (0x42a9f0 buildings, 0x42a8e0 units). */
int production_building_factor(const struct World *world, const Side *side);
int production_unit_factor(const struct World *world, const Side *side, int template_index);

/* BuildableSet (0x454d70): recompute the side's building and unit icons
   and its base box. Building templates stay available while a yard
   stands; units are evaluated with or without one. A build whose icon
   went away is refunded and dropped; the local side hears DEATHPREPPING
   when the Death Hand's icon appears. */
void production_recompute_buildable(struct World *world, Side *side);

/* The end of ProductionTick (0x42eb78), once per tick for the local side:
   NEWOPTIONS when it has more unit or building icons than in the last
   tick, LOWPOWER, SILOSNEEDED, and LOWMONEY once when its real pools are
   empty. */
void production_local_announcements(struct World *world);

/* 0x4308f7: at mission start the icon counts are taken as already heard. */
void production_forget_new_options(Side *side);

/* ModelBuildBuildingPick (order 36, 0x43da00): starts the record or
   resumes a held one. The building record (+0x2651c) and the parameter of
   orders 36 / 37 / 38 are building TEMPLATE indexes, as the sidebar's icon
   list holds them (0x42ca45), not type ids. */
bool production_pick_building(struct World *world, Side *side, int template_index);
/* Order 37 (0x43db30): only for the template being built; running -> hold,
   held or finished -> refund of cost x progress and cleared. */
void production_cancel_building(struct World *world, Side *side, int template_index);
/* Order 38 (0x44018c): place the template at (x, y). */
bool production_place_building(struct World *world, Side *side, int template_index, int x, int y);
bool production_pick_unit(struct World *world, Side *side, int template_index);

/* QueueSpecialUnits (0x42e550): the palace items (air strike, saboteur,
   Fremen, Death Hand) of the unit icon list are picked every tick, in list
   order, so they charge without being clicked. */
void production_charge_palace_items(struct World *world, Side *side);

/* CanUnitBeBuilt (0x42afb0): false while another unit of the same factory
   type is in the queue (palace items excepted). */
bool production_can_build_unit(const struct World *world, const Side *side, int template_index);
void production_cancel_unit(struct World *world, Side *side, int template_index);
/* CanUpgrade (0x42b0b0): the side owns a building of the type, its level is below 3
   and the tech level of the next upgrade level is within the side's tech level. */
bool production_can_upgrade(const struct World *world, const struct Side *side, int type_id);

/* ModelUpgradePick (order 45, 0x43ed70): its parameter is a building
   group (type id); starts the upgrade of a group that can be upgraded
   (on hold without money), the record (+0x265f8) holding the side's
   template of the group, or resumes the held one. */
bool production_pick_upgrade(struct World *world, Side *side, int type_id);
/* Order 46 (0x43eeb0): its parameter is a template (the upgrade page
   slot's), only for the template being upgraded; running -> hold, held ->
   refund and cleared, priced at the level after upgrade_level[template
   index] as the original reads it. */
void production_cancel_upgrade(struct World *world, Side *side, int template_index);

/* DoIconBuild (0x42e650) for one side: the building record, the ten unit
   entries, the upgrade record. */
void production_tick(struct World *world, Side *side);

/* DoRepairs (0x4327d0), each side every 8 ticks. */
void production_repairs(struct World *world, Side *side);

/* Power (0x455920) and its messages (0x4328c0). The messages compare the
   ratio with the one the power bar showed last (+0x245b4), which only the
   frame draw stores: see production_power_bar_drawn. */
void production_update_power(struct World *world, Side *side);

/* The model part of DrawPowerBar (0x40d070): remember the local side's
   ratio as drawn (+0x245b4). GameLoop draws the bar in every frame whose
   game view is drawn (no page open, 0x430e0e), before that frame's tick
   (0x430ee7); the caller is the frame draw, never the tick. */
void production_power_bar_drawn(Side *side);

/* Starport: ISideList's offers (0x4576c0), UpdateStarportMarket (0x456ce0),
   the orders 41 .. 44 (0x43ea00, 0x43eb00, 0x43eb70, 0x43ed10) and
   RefundStarportOrder (0x4579e0). */
void production_starport_offers(struct World *world, Side *side);
void production_starport_tick(struct World *world, Side *side);
bool production_starport_pick(struct World *world, Side *side, int template_index);
void production_starport_unpick(struct World *world, Side *side, int template_index);
bool production_starport_purchase(struct World *world, Side *side);
void production_starport_cancel(struct World *world, Side *side);
void production_starport_refund(struct World *world, Side *side);

/* Where a unit leaves its factory: the exit tile it appears on and the
   waypoint it then walks to (building template +0x60..+0x63 added to the
   building's tile, FindExitBuilding 0x42ab00). */
typedef struct FactoryExit {
    int exit_x, exit_y;
    int waypoint_x, waypoint_y;
} FactoryExit;


/* The factory search of 0x42ab00 alone, without creating a unit: returns
   the serving factory (NO_OBJECT when none) and fills `exit` with its exit
   tile and waypoint. With `spawn` a factory whose exit tile holds a unit
   (cell flags 0x3e8) does not serve, as when the original is called with
   its spawn flag set. Callers that add several units at one exit, like the
   Fremen call (order 48, 0x44065e), search once and then add the units. */
uint16_t production_find_factory(struct World *world, Side *side, int template_index, bool spawn, FactoryExit *exit);

#endif
