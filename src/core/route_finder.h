/* Route finder: FindPath (0x447030), its helpers and the clean-up pass
   0x448200, ported instruction by instruction (ADR 0006).
   It is not a graph search: it walks the straight line to the
   destination and follows obstacle edges, the classic Westwood scheme. */
#ifndef DUNE2000_CORE_ROUTE_FINDER_H
#define DUNE2000_CORE_ROUTE_FINDER_H

#include "core/objects.h"

#include <stdbool.h>
#include <stdint.h>

struct World;

/* Capacity of each of the two static node lists (0x6ca468, 0x6cc3b0). */
#define PATH_MAX_NODES 1000

/* Status written by FindPath through its `ok` pointer. */
enum PathStatus {
    PATH_COMPLETE = 1,      /* the route reaches the destination */
    PATH_DEAD_END = 3,      /* both edge followers found no passable neighbour */
    PATH_PARTIAL = 4        /* everything else: blocked destination, full lists, no progress */
};

/* One route node, a tile; the original stores two 32-bit words. */
typedef struct PathNode {
    int32_t x, y;
} PathNode;

/* FindPath (0x447030). Returns a pointer into one of the two static node
   lists (valid until the next call) and writes the status, the Chebyshev
   distance still to go and the node count. As in the original some exits
   leave `remaining` untouched, so the caller initialises it. The nodes
   start with the first tile away from (from_x, from_y); with a count of 0
   node 0 holds the start tile. */
PathNode *route_find_path(struct World *world, int from_x, int from_y, int to_x, int to_y, const GameObject *object,
                          int side, uint8_t *status, uint32_t *remaining, uint32_t *length, int route_mode);

/* The clean-up pass 0x448200 over the first twelve nodes: removes the
   first loop until none is left, then drops redundant corner nodes and
   straightens two-tile doglegs until nothing changes. Returns the new
   start of the route inside the same buffer; `route_mode` is passed on
   but not used, exactly as in the original. */
PathNode *route_clean_path(struct World *world, int from_x, int from_y, const GameObject *object, int side,
                           PathNode *path, uint32_t *length, int route_mode);

/* GetBestAngle (0x446620): the facing (a multiple of 4) of the dominant
   axis from (x, y) towards (tx, ty), the diagonal on ties. Equal points
   end the original with "Invalid parameters" (FindPath never passes
   them); the port answers 4, the value the code after the check gives. */
uint8_t route_best_angle(int x, int y, int tx, int ty);

#endif
