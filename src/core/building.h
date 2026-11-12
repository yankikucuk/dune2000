/* Buildings (spec 7.3): creation, cell footprint, concrete, walls, the
   per-tick update, destruction, sale and capture. */
#ifndef DUNE2000_CORE_BUILDING_H
#define DUNE2000_CORE_BUILDING_H

#include "core/objects.h"
#include "data/templates.h"

#include <stdbool.h>
#include <stdint.h>

struct World;
struct Side;

/* Building kinds (template +0x5c). */
enum BuildingKind {
    BUILDING_KIND_OUTPOST = 1,
    BUILDING_KIND_CONSTRUCTION_YARD = 2,
    BUILDING_KIND_REFINERY = 4,
    BUILDING_KIND_SILO = 5,
    BUILDING_KIND_REPAIR_PAD = 6,
    BUILDING_KIND_LIGHT_FACTORY = 7,
    BUILDING_KIND_HEAVY_FACTORY = 8,
    BUILDING_KIND_HIGH_TECH = 9,
    BUILDING_KIND_ATREIDES_HIGH_TECH = 10,
    BUILDING_KIND_BARRACKS = 11,
    BUILDING_KIND_WOR = 12,
    BUILDING_KIND_STARPORT = 13,
    BUILDING_KIND_WALL = 14,
    BUILDING_KIND_CONCRETE = 15,
    BUILDING_KIND_TURRET = 16,
    BUILDING_KIND_PALACE_A = 17,
    BUILDING_KIND_PALACE_B = 18,
    BUILDING_KIND_PALACE_C = 19
};

enum BuildingState {
    BUILDING_STATE_IDLE = 2,
    BUILDING_STATE_ATTACK_UNIT = 4,
    BUILDING_STATE_ATTACK_BUILDING = 5,
    BUILDING_STATE_ATTACK_TILE = 6,
    BUILDING_STATE_DYING = 17
};

/* MyVersionOfBuilding (0x455370): the side's house template of a building
   type id (the last one whose owner mask holds the house, else the first
   of the type), or -1 when the type has no template. */
int building_house_version(const struct World *world, const struct Side *side, int type_id);

/* MyVersionOfUnit (0x455490): the same choice among the unit templates. */
int unit_house_version(const struct World *world, const struct Side *side, int type_id);

/* Footprint check of order 38 (0x43f160): every footprint cell inside the
   map and free of occupants. */
bool building_footprint_free(const struct World *world, int template_index, int x, int y);

/* 0x42b130: the 3 x 3 area around (x, y) is build-on and free except for
   the centre cell (the deploying MCV). */
bool building_mcv_area_free(const struct World *world, int x, int y);

/* The retreat point (0x457310): around the primary construction yard (else
   the first building), the average tile of the side's buildings within 10
   tiles (squared distance below 100) of it, each taken at (x >> 21,
   y >> 21) - the bottom edge of its image - and kept inside the map.
   True then. Without buildings the point is still written - the first
   ground unit's tile, or the centre of the side's base box without one
   (0x4574de..0x4575b7) - and the result is false, so the retreat button
   does nothing while the opponent (GetBestBasePosition, 0x404c8b) uses
   the point. */
bool building_retreat_point(const struct World *world, const struct Side *side, int *x, int *y);

/* ModelAddBuilding (0x43dde0). Returns the pool index or NO_OBJECT. */
uint16_t building_spawn(struct World *world, int side, int template_index, int x, int y, bool preplaced,
                        bool no_extras, bool no_yard_animation);

/* LayConcrete (0x43dc40): slab the free cells of a 4 x 4 mask at (x, y). A building
   passes its template and footprint (+0x50, at 0x43dec0); a concrete order passes
   the concrete template and its solid mask (+0x54, at 0x4401d3), which is what makes
   CONCRETE 2 x 2 and CONC2 3 x 3. For the local side every mask cell inside the
   map, slabbed or not, also lifts the shroud around it with the template's sight
   (0x435fe0), so a concrete slab uncovers the ground it is laid on. */
void building_lay_concrete(struct World *world, int side, int template_index, uint32_t mask, int x, int y);

/* The cells a placement covers: the solid mask for concrete, else the footprint. */
uint32_t building_placement_mask(const BuildingTemplate *template);

/* A random bare ground tile (0x4daca8[rand & 7]) for cells that lose their
   concrete slab or a building skirt. */
uint16_t building_bare_ground_tile(struct World *world);

/* Building tick (0x483a80); false when the record is to be unlinked. */
bool building_update(struct World *world, struct Side *side, GameObject *object);

/* DestroyBuilding (0x484c70). */
void building_destroy(struct World *world, int side, uint16_t index, bool no_survivors);

/* Order 35 (0x43e910): start the sell animation or remove at once. */
void building_sell(struct World *world, struct Side *side, GameObject *object);

/* Capture (0x4565f0): false when refused. */
bool building_capture(struct World *world, int victim_side, int new_side, uint16_t index);

/* SpawnSurvivors (spec 7.3.5, 0x47fa70): for a template with flag 0x200
   and a building without 0x2000, sets 0x80000 and adds min(4, cost / 3 /
   infantry cost) soldiers of the first infantry template. Each stands on
   a random solid footprint cell and walks to a free drive-on cell next to
   it (0x47fc70); 20 tries are shared by all the soldiers. Called by the
   sale and the death countdown. */
void building_spawn_survivors(struct World *world, struct Side *side, Building *building);

/* 0x4568c0: every primary slot holding `index` (going away) gets the
   first other building of the same type id, a dying one too; without
   one, losing the starport cancels its orders and frigate deliveries. */
void building_reelect_primary(struct World *world, struct Side *side, uint16_t index, int template_index);

/* Primary slot index of a building kind, -1 when the kind has none. */
int building_primary_slot(int kind);

/* The tile of the building's origin cell. */
static inline int building_tile_x(const Building *building) { return (building->x >> 16) / 32; }
int building_tile_y(const struct World *world, const Building *building);

/* 0x435fe0: the building template's sight circle around (x + width / 64,
   y + height / 64) for the top-left tile (x, y), i.e. half the template's
   size in tiles further on. Used for new buildings of the local side, for
   every laid concrete cell and by the full side reveal 0x487730. */
void building_reveal_shroud(struct World *world, int template_index, int x, int y);

/* The building, if any, whose solid footprint covers (x, y) (0x4a2240). */
GameObject *building_on_cell(struct World *world, int x, int y, int *out_side);

#endif
