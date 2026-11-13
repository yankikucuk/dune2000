/* Carryall requests (spec 7.1.1): harvesters far from their refinery ask
   for a lift; idle carryalls serve the request table. */
#ifndef DUNE2000_CORE_TRANSPORT_H
#define DUNE2000_CORE_TRANSPORT_H

#include "core/objects.h"

#include <stdbool.h>
#include <stdint.h>

struct World;
struct Side;

#define REQUEST_FREE 0
#define REQUEST_PENDING 1
#define REQUEST_ASSIGNED 2
#define REQUEST_CANCELLED 3
#define REQUEST_PICKED_UP 4     /* set at the pick-up (0x480d72); neither aged nor called off by the manager */
#define REQUEST_TIMEOUT_PASSES 80
#define NO_REQUEST 0xff

/* 0x455bc0 + 0x455c20: book a lift for a unit that is not already waiting;
   false when the side has no carryall or no free slot. The unit enters
   state 18 and keeps `state` for its return. */
bool transport_request(struct World *world, struct Side *side, GameObject *object, int state);

/* FindFreePickupEntry (0x455bc0): the request slot transport_request
   would take for the unit, NO_REQUEST when it already waits, the side has
   no carryall or every slot is taken. */
int transport_free_request_slot(const struct Side *side, const Unit *unit);

/* FindRequestForCarrier (0x455d20): the pending request this carrier is
   nearest to, NO_REQUEST when none. */
int transport_find_request(struct World *world, struct Side *side, const GameObject *carrier);

/* The request manager (0x4560a0), one side per 8 ticks. */
void transport_manage_requests(struct World *world, struct Side *side);

/* The idle carryall logic of state 2 (0x480479..): take a request, fly
   to the drop point, or circle. Returns true when the original leaves
   UpdateUnit's switch at once (a loaded delivery carrier that starts its
   descent or travels on), false when the idle target search follows. */
bool transport_carryall_idle(struct World *world, struct Side *side, GameObject *carrier);

/* State 21 for request jobs: pick up or set down the cargo. */
void transport_carryall_job(struct World *world, struct Side *side, GameObject *carrier);

/* State 18: a unit waiting for its lift. */
void transport_wait_for_lift(struct World *world, struct Side *side, GameObject *object);

/* Lower a carrier one pixel towards the 10-pixel landing height; true once
   it is there (pick-ups, drops and deliveries, 0x4808a1). */
bool transport_descend(Unit *unit);

#endif
