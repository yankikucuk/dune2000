/* Deliveries (spec 6.7): carryall drops and frigate landings. */
#ifndef DUNE2000_CORE_DELIVERY_H
#define DUNE2000_CORE_DELIVERY_H

#include "core/side.h"

#include <stdbool.h>
#include <stdint.h>

struct World;

enum DeliveryKind {
    DELIVERY_CARRYALL = 1,
    DELIVERY_FRIGATE = 2
};

#define DELIVERY_UNIT_DELIVERED 0xfe
#define DELIVERY_END 0xff

/* The action argument of delivery_add for a booking that leaves the
   entry's action byte (+0x36) as the entry's previous use left it: the
   starport purchase (0x43eb70) never writes it. */
#define DELIVERY_ACTION_UNCHANGED (-1)

/* Book a delivery; units is 0xff-terminated. False when the queue is full
   ("Too many deliveries"). `action` is the deploy action (+0x36), or
   DELIVERY_ACTION_UNCHANGED. */
bool delivery_add(struct World *world, Side *side, int x, int y, int kind, int action, const uint8_t *units,
                  int32_t due_tick);

/* 0x456e10: launch the deliveries that are due (one side per 8 ticks). */
void delivery_tick(struct World *world, Side *side);

/* 0x486930: move the target tile (x, y) to the nearest map edge,
   `margin` + 4 tiles outside; returns the facing of an aircraft entering
   from there. The two edge distances are compared unsigned. */
int delivery_map_edge(const struct World *world, int *x, int *y, int margin);

/* The tile a frigate docks over: one right of the primary starport's
   left edge, two above the bottom edge of its image (0x45714b), i.e. the
   centre of the pad; false without a primary starport. */
bool delivery_starport_dock(const struct World *world, const Side *side, int *x, int *y);

/* 0x486660: unload the next unit of the carrier's delivery when the cell
   below is free (the carrier has already come down to 10 pixels). False
   when the delivery is finished or abandoned. */
bool delivery_unload(struct World *world, Side *side, GameObject *carrier);

/* 0x486510: the cell next to (*x, *y) a unit of `side` may drive to - the
   last unoccupied drivable cell of the 3 x 3 box, else the last drivable
   one held by the side (then false). The computer opponent also sends a
   hit unarmed unit there (DoStopStartStuff, 0x406366). */
bool delivery_landing_cell(const struct World *world, int side, int *x, int *y);

#endif
