/* FindPath (0x447030) and the clean-up pass 0x448200 (engine-spec-v2
   02-movement/find-path.md and next-square.md). Every helper below
   mirrors one function or one block of the original and names its
   address; ADR 0006 explains why the port follows the binary. */
#include "core/route_finder.h"
#include "core/movement.h"
#include "core/world.h"

#include <stdlib.h>
#include <string.h>

/* The lists of the original sit back to back with only a word between
   them, and a few appends (the sub-target after a follower arrives, the
   main walk after a follower filled a list) write one node past the
   1000th before the limit test catches it. The spare nodes keep those
   writes inside the buffer; nothing reads them as part of a route. */
#define LIST_SPARE_NODES 16
#define LIST_CAPACITY (PATH_MAX_NODES + LIST_SPARE_NODES)
/* The entry / exit lists (0x6ce2f8, 0x6ce6f8) hold 128 tiles each; a line
   on a 128-tile map crosses at most 64 obstacles. */
#define EXIT_CAPACITY 128
#define PROBES_PER_STEP 8
#define NEAR_ORIGIN_LIMIT 8
#define CLEAN_PASS_LIMIT 12

/* A node list with its start index and count (A: 0x6ca468, start
   0x6ceaf8, count 0x6ceafc; B: 0x6cc3b0, 0x6ceb00, 0x6ceb04). */
typedef struct NodeList {
    PathNode nodes[LIST_CAPACITY];
    uint32_t start;
    uint32_t count;
} NodeList;

/* The static state of the original: both lists and the exit points of
   the pre-pass. Kept between calls like the globals they mirror, so a
   route of length 0 reported as complete reads the same stale nodes. */
static NodeList list_a, list_b;
static PathNode entry_points[EXIT_CAPACITY], exit_points[EXIT_CAPACITY];
static uint32_t entry_count, exit_count;

/* What every probe needs: the unit, its side, the route mode and the
   start tile, which the edge followers accept even when it is occupied
   by the unit itself. */
typedef struct RouteSearch {
    struct World *world;
    const GameObject *object;
    int side;
    int route_mode;
    int start_x, start_y;
} RouteSearch;

static bool square_passable(const RouteSearch *search, int x, int y)
{
    return can_unit_use_square(search->world, x, y, search->object, search->side, search->route_mode);
}

static bool same_tile(PathNode node, int x, int y)
{
    return node.x == x && node.y == y;
}

static bool within_one_tile(int ax, int ay, int bx, int by)
{
    return abs(ax - bx) <= 1 && abs(ay - by) <= 1;
}

static uint32_t chebyshev(int ax, int ay, int bx, int by)
{
    int dx = abs(ax - bx), dy = abs(ay - by);
    return (uint32_t)(dx > dy ? dx : dy);
}

/* ---- GetBestAngle (0x446620) ---- */

uint8_t route_best_angle(int x, int y, int tx, int ty)
{
    /* the original measures y upwards: north is positive */
    int east = tx - x;
    int north = y - ty;
    if (east >= 0 && north >= 0) {
        if (east < north) return 0;
        return east > north ? 8 : 4;          /* both zero ("Invalid parameters") also gives 4 */
    }
    if (east >= 0) {
        if (east < -north) return 16;
        return east > -north ? 8 : 12;
    }
    if (north > 0) {
        if (-east < north) return 0;
        return -east > north ? 24 : 28;
    }
    if (-east < -north) return 16;
    return -east > -north ? 24 : 20;
}

/* 0x4463f0: one facing step (45 degrees), clockwise or counter-clockwise. */
static uint8_t turn_facing(uint8_t facing, bool clockwise)
{
    return (uint8_t)((facing + (clockwise ? 4 : 28)) % 32);
}

/* ---- the Bresenham line (0x448280 set-up, 0x448360 step) ---- */

/* The step state of the original's line walker: the diagonal component
   is added only while the error is not negative, the straight component
   always, so ties go diagonal. */
typedef struct LineWalk {
    int32_t error;
    int32_t error_add_negative;     /* 2 * minor */
    int32_t error_add_positive;     /* 2 * minor - 2 * major */
    int32_t diagonal_x, diagonal_y; /* minor axis step */
    int32_t straight_x, straight_y; /* major axis step */
} LineWalk;

static void line_setup(LineWalk *line, int x, int y, int tx, int ty)
{
    int dx = tx - x, dy = ty - y;
    int major_x = abs(dx), major_y = abs(dy);
    int step_x = dx < 0 ? -1 : 1;
    int step_y = dy < 0 ? -1 : 1;
    memset(line, 0, sizeof *line);
    if (major_x >= major_y) {
        line->error_add_negative = 2 * major_y;
        line->error_add_positive = 2 * major_y - 2 * major_x;
        line->error = 2 * major_y - major_x;
        line->diagonal_y = step_y;
        line->straight_x = step_x;
    } else {
        line->error_add_negative = 2 * major_x;
        line->error_add_positive = 2 * major_x - 2 * major_y;
        line->error = 2 * major_x - major_y;
        line->diagonal_x = step_x;
        line->straight_y = step_y;
    }
}

static void line_step(LineWalk *line, int *x, int *y)
{
    if (line->error >= 0) {
        *x += line->diagonal_x;
        *y += line->diagonal_y;
        line->error += line->error_add_positive;
    } else {
        line->error += line->error_add_negative;
    }
    *x += line->straight_x;
    *y += line->straight_y;
}

/* ---- pre-pass (0x446ea0) ---- */

/* Walk the line once and note, for every obstacle crossed, the last
   passable tile before it (entry) and the first passable tile after it
   (exit). The destination is never tested on the way in; it is an exit
   only when it is passable after an obstacle. */
static void collect_exit_points(const RouteSearch *search, int from_x, int from_y, int to_x, int to_y)
{
    entry_count = 0;
    exit_count = 0;
    LineWalk line;
    line_setup(&line, from_x, from_y, to_x, to_y);
    int x = from_x, y = from_y;
    for (;;) {
        int last_x = x, last_y = y;
        line_step(&line, &x, &y);
        if (x == to_x && y == to_y) return;
        if (square_passable(search, x, y)) continue;
        if (entry_count < EXIT_CAPACITY) entry_points[entry_count++] = (PathNode){last_x, last_y};
        for (;;) {
            line_step(&line, &x, &y);
            if (x == to_x && y == to_y) {
                if (square_passable(search, x, y) && exit_count < EXIT_CAPACITY) {
                    exit_points[exit_count++] = (PathNode){x, y};
                }
                return;
            }
            if (square_passable(search, x, y)) {
                if (exit_count < EXIT_CAPACITY) exit_points[exit_count++] = (PathNode){x, y};
                break;
            }
        }
    }
}

/* ---- the edge followers ---- */

/* The probe loop shared by both followers: turn one step, look at the
   neighbour in that direction, up to eight times. A probe passes when
   CanUnitUseSquare allows the tile or it is the unit's start tile. */
static bool probe_neighbour(const RouteSearch *search, int x, int y, uint8_t *angle, bool clockwise, int *out_x,
                            int *out_y)
{
    for (int probes = 1;; probes++) {
        *angle = turn_facing(*angle, clockwise);
        next_square_in_direction(x, y, *angle, out_x, out_y);
        if (probes > PROBES_PER_STEP) return false;
        if (square_passable(search, *out_x, *out_y)) return true;
        if (*out_x == search->start_x && *out_y == search->start_y) return true;
    }
}

/* After a step the probe angle turns back 135 degrees towards the wall. */
static uint8_t turn_back(uint8_t angle, bool clockwise)
{
    for (int i = 0; i < 3; i++) angle = turn_facing(angle, !clockwise);
    return angle;
}

static void append_node(NodeList *list, int x, int y)
{
    list->nodes[list->count++] = (PathNode){x, y};
}

/* 0x4468f0: list A follows the obstacle clockwise, list B counter-
   clockwise, one step each per round from (from_x, from_y) towards the
   sub-target. A follower within one tile of the sub-target appends it
   (when passable) and wins with status 2 while the other gets 4; A is
   tested first. No neighbour for either follower: both 3. A list
   reaching 1000 nodes, a follower more than eight times back within one
   tile of where it began, or an impassable sub-target: both 4. */
static void follow_both_edges(const RouteSearch *search, int from_x, int from_y, int sub_x, int sub_y,
                              uint8_t angle, int *status_a, int *status_b)
{
    int ax = from_x, ay = from_y, bx = from_x, by = from_y;
    uint8_t angle_a = angle, angle_b = angle;
    int near_a = 0, near_b = 0;
    for (;;) {
        int nax, nay, nbx, nby;
        if (!probe_neighbour(search, ax, ay, &angle_a, true, &nax, &nay)
            || !probe_neighbour(search, bx, by, &angle_b, false, &nbx, &nby)) {
            *status_a = *status_b = PATH_DEAD_END;
            return;
        }
        append_node(&list_a, nax, nay);
        if (list_a.count >= PATH_MAX_NODES) goto both_failed;
        append_node(&list_b, nbx, nby);
        if (list_b.count >= PATH_MAX_NODES) goto both_failed;
        if (nax == search->start_x && nay == search->start_y) list_a.start = list_a.count;
        ax = nax;
        ay = nay;
        if (nbx == search->start_x && nby == search->start_y) list_b.start = list_b.count;
        bx = nbx;
        by = nby;
        if (within_one_tile(ax, ay, sub_x, sub_y) || within_one_tile(bx, by, sub_x, sub_y)) {
            bool a_arrived = within_one_tile(ax, ay, sub_x, sub_y);
            if (!square_passable(search, sub_x, sub_y)) goto both_failed;
            append_node(a_arrived ? &list_a : &list_b, sub_x, sub_y);
            *status_a = a_arrived ? 2 : PATH_PARTIAL;
            *status_b = a_arrived ? PATH_PARTIAL : 2;
            return;
        }
        if (within_one_tile(ax, ay, from_x, from_y) && ++near_a > NEAR_ORIGIN_LIMIT) goto both_failed;
        if (within_one_tile(bx, by, from_x, from_y) && ++near_b > NEAR_ORIGIN_LIMIT) goto both_failed;
        angle_a = turn_back(angle_a, true);
        angle_b = turn_back(angle_b, false);
    }
both_failed:
    *status_a = *status_b = PATH_PARTIAL;
}

/* 0x4466e0: one follower alone, used to rescue both lists through an exit
   point; same rules as above with a single list, returning 2, 3 or 4. */
static int follow_one_edge(const RouteSearch *search, NodeList *list, int from_x, int from_y, int sub_x, int sub_y,
                           uint8_t angle, bool clockwise)
{
    int x = from_x, y = from_y, near = 0;
    for (;;) {
        int nx, ny;
        if (!probe_neighbour(search, x, y, &angle, clockwise, &nx, &ny)) return PATH_DEAD_END;
        append_node(list, nx, ny);
        if (list->count >= PATH_MAX_NODES) return PATH_PARTIAL;
        if (nx == search->start_x && ny == search->start_y) list->start = list->count;
        x = nx;
        y = ny;
        if (within_one_tile(x, y, sub_x, sub_y)) {
            if (!square_passable(search, sub_x, sub_y)) return PATH_PARTIAL;
            append_node(list, sub_x, sub_y);
            return 2;
        }
        if (within_one_tile(x, y, from_x, from_y) && ++near > NEAR_ORIGIN_LIMIT) return PATH_PARTIAL;
        angle = turn_back(angle, clockwise);
    }
}

/* ---- closest approach (0x446dd0) ---- */

/* The node of a list closest (Chebyshev) to (to_x, to_y), the first one
   on ties, counted as an improvement only when closer than (from_x,
   from_y) itself. `start` becomes the index after the last visit of the
   from tile before that node. True when an improvement was found. */
static bool closest_node(const NodeList *list, int from_x, int from_y, int to_x, int to_y, uint32_t *best_distance,
                         uint32_t *start, uint32_t *best_index)
{
    uint32_t initial = chebyshev(from_x, from_y, to_x, to_y);
    uint32_t start_seen = 0;
    *best_index = 0;
    *best_distance = initial;
    for (uint32_t i = 0; i < list->count; i++) {
        PathNode node = list->nodes[i];
        if (same_tile(node, from_x, from_y)) start_seen = i + 1;
        uint32_t distance = chebyshev(node.x, node.y, to_x, to_y);
        if (distance < *best_distance) {
            *start = start_seen;
            *best_distance = distance;
            *best_index = i;
        }
    }
    return *best_distance != initial;
}

/* ---- FindPath (0x447030) ---- */

/* The outputs of FindPath and where the returned route begins. */
typedef struct PathOutput {
    uint8_t *status;
    uint32_t *remaining;
    uint32_t *length;
} PathOutput;

/* Nodes from a list's start to `end` (exclusive). The original subtracts
   without a check; a start past the end (never seen) would make it copy
   gigabytes, so the port reports an empty route instead (recorded in
   docs/KNOWN-DIFFERENCES.md). */
static uint32_t span(uint32_t end, uint32_t start)
{
    return end >= start ? end - start : 0;
}

static PathNode *route_of(NodeList *list, uint32_t length, const PathOutput *out)
{
    *out->length = length;
    return &list->nodes[list->start];
}

/* 0x447a5f / 0x447ce7: complete; the shorter list wins, A on ties. */
static PathNode *finish_complete(const PathOutput *out)
{
    *out->status = PATH_COMPLETE;
    *out->remaining = 0;
    uint32_t length_b = span(list_b.count, list_b.start);
    uint32_t length_a = span(list_a.count, list_a.start);
    if (length_b < length_a) return route_of(&list_b, length_b, out);
    return route_of(&list_a, length_a, out);
}

/* Picks the closer of two closest-node results: A when only A improved
   or A is strictly closer; on equal distances the one with fewer nodes
   from its start, B on ties (0x447bc5, 0x447e0e). */
static bool prefer_list_a(bool improved_a, bool improved_b, uint32_t distance_a, uint32_t distance_b,
                          uint32_t best_a, uint32_t best_b)
{
    if (!improved_a) return false;
    if (!improved_b) return true;
    if (distance_a == distance_b) return best_a - list_a.start < best_b - list_b.start;
    return distance_a < distance_b;
}

/* No node of either list improved: an empty route whose node 0 is the
   start tile, in list A (0x447dc9) or B (0x447ccb). */
static PathNode *finish_empty(NodeList *list, int from_x, int from_y, const PathOutput *out)
{
    *out->length = 0;
    list->nodes[0] = (PathNode){from_x, from_y};
    return list->nodes;
}

/* 0x447ab9 (target = destination) and 0x447d41 (target = the last node
   reached): the route ends at the node closest to the target. */
static PathNode *finish_at_closest(int from_x, int from_y, int target_x, int target_y, const PathOutput *out)
{
    uint32_t distance_a, distance_b, best_a, best_b;
    bool improved_a = closest_node(&list_a, from_x, from_y, target_x, target_y, &distance_a, &list_a.start, &best_a);
    bool improved_b = closest_node(&list_b, from_x, from_y, target_x, target_y, &distance_b, &list_b.start, &best_b);
    if (!improved_a && !improved_b) return finish_empty(&list_a, from_x, from_y, out);
    if (prefer_list_a(improved_a, improved_b, distance_a, distance_b, best_a, best_b)) {
        *out->remaining = distance_a;
        return route_of(&list_a, best_a - list_a.start + 1, out);
    }
    *out->remaining = distance_b;
    return route_of(&list_b, best_b - list_b.start + 1, out);
}

/* 0x447868: both lists full; the whole of the better list is returned. */
static PathNode *finish_both_full(int from_x, int from_y, int to_x, int to_y, const PathOutput *out)
{
    uint32_t distance_a, distance_b, best_a, best_b;
    bool improved_a = closest_node(&list_a, from_x, from_y, to_x, to_y, &distance_a, &list_a.start, &best_a);
    bool improved_b = closest_node(&list_b, from_x, from_y, to_x, to_y, &distance_b, &list_b.start, &best_b);
    if (!improved_a && !improved_b) {
        *out->remaining = distance_b;
        return finish_empty(&list_b, from_x, from_y, out);
    }
    bool use_a = improved_a && (!improved_b || (distance_a == distance_b
                                                    ? best_a - list_a.start < best_b - list_b.start
                                                    : distance_a < distance_b));
    if (use_a) {
        *out->remaining = distance_a;
        return route_of(&list_a, span(list_a.count, list_a.start), out);
    }
    *out->remaining = distance_b;
    return route_of(&list_b, span(list_b.count, list_b.start), out);
}

/* 0x44798f / 0x4479f7: one list full; the other one is returned whole. */
static PathNode *finish_other_full(NodeList *list, int from_x, int from_y, int to_x, int to_y, const PathOutput *out)
{
    uint32_t distance, best;
    closest_node(list, from_x, from_y, to_x, to_y, &distance, &list->start, &best);
    *out->remaining = distance;
    return route_of(list, span(list->count, list->start), out);
}

/* 0x447c64: both followers dead-ended. */
static PathNode *finish_dead_end(int from_x, int from_y, int to_x, int to_y, const PathOutput *out)
{
    uint32_t distance, best;
    *out->status = PATH_DEAD_END;
    closest_node(&list_a, from_x, from_y, to_x, to_y, &distance, &list_a.start, &best);
    *out->remaining = distance;
    return finish_empty(&list_b, from_x, from_y, out);
}

/* 0x4476db: the winning list (the shorter when both won, A on ties) is
   copied, from its start, to the front of both lists. */
static void adopt_winner(int status_a, int status_b)
{
    bool use_b;
    if (status_a != 2) {
        use_b = true;
    } else if (status_b != 2) {
        use_b = false;
    } else {
        use_b = span(list_b.count, list_b.start) < span(list_a.count, list_a.start);
    }
    NodeList *winner = use_b ? &list_b : &list_a;
    NodeList *other = use_b ? &list_a : &list_b;
    uint32_t length = span(winner->count, winner->start);
    memmove(other->nodes, &winner->nodes[winner->start], length * sizeof(PathNode));
    memmove(winner->nodes, other->nodes, length * sizeof(PathNode));
    list_a.count = list_b.count = length;
    list_a.start = list_b.start = 0;
}

/* The state of one FindPath call between the blocks of its main loop. */
typedef struct FindPathState {
    RouteSearch search;
    int to_x, to_y;
    int previous_x, previous_y;     /* the last tile walked before the block */
    int last_x, last_y;             /* the last node reached (+0x70, +0x74) */
    int sub_x, sub_y;               /* the sub-target the walk resumes from */
    uint32_t exit_cursor;           /* the next exit point to try (+0x24) */
} FindPathState;

/* 0x447302..0x4474fa: both followers failed; when a follower passed an
   exit point the list is cut back and that exit is followed alone. */
static bool rescue_through_exit(FindPathState *state, uint8_t angle, uint32_t saved_count_a, uint32_t saved_start_a,
                                uint32_t saved_count_b, uint32_t saved_start_b, int *status_a, int *status_b)
{
    bool rescued = false;
    for (uint32_t index = state->exit_cursor; index < exit_count && !rescued; index++) {
        PathNode exit = exit_points[index];
        for (uint32_t i = saved_count_a; i < list_a.count; i++) {
            if (!same_tile(list_a.nodes[i], exit.x, exit.y)) continue;
            list_a.count = saved_count_a;
            list_a.start = saved_start_a;
            *status_a = follow_one_edge(&state->search, &list_a, state->previous_x, state->previous_y, exit.x, exit.y,
                                        angle, true);
            rescued = true;
        }
        for (uint32_t i = saved_count_b; i < list_b.count; i++) {
            if (!same_tile(list_b.nodes[i], exit.x, exit.y)) continue;
            list_b.count = saved_count_b;
            list_b.start = saved_start_b;
            *status_b = follow_one_edge(&state->search, &list_b, state->previous_x, state->previous_y, exit.x, exit.y,
                                        angle, false);
            rescued = true;
        }
        if (rescued) {
            state->sub_x = state->last_x = exit.x;
            state->sub_y = state->last_y = exit.y;
            state->exit_cursor = index + 1;
        }
    }
    return rescued;
}

/* 0x447502..0x447677: no exit rescued the lists; the walk resumes from
   the node closest to the destination when either list got closer than
   the tile before the block. False when neither did. */
static bool truncate_at_closest(FindPathState *state, uint32_t saved_start_a, uint32_t saved_start_b,
                                int *status_a, int *status_b)
{
    uint32_t distance_a, distance_b, best_a, best_b, unused_start;
    bool improved_a = closest_node(&list_a, state->previous_x, state->previous_y, state->to_x, state->to_y,
                                   &distance_a, &unused_start, &best_a);
    bool improved_b = closest_node(&list_b, state->previous_x, state->previous_y, state->to_x, state->to_y,
                                   &distance_b, &unused_start, &best_b);
    list_a.start = saved_start_a;
    list_b.start = saved_start_b;
    if (!improved_a && !improved_b) return false;
    state->exit_cursor--;
    bool use_a;
    if (!improved_a) use_a = false;
    else if (!improved_b) use_a = true;
    else if (distance_a == distance_b) use_a = best_a <= best_b;
    else use_a = distance_a < distance_b;
    NodeList *list = use_a ? &list_a : &list_b;
    uint32_t best = use_a ? best_a : best_b;
    *(use_a ? status_a : status_b) = 2;
    state->sub_x = list->nodes[best].x;
    state->sub_y = list->nodes[best].y;
    list->count = best + 1;
    return true;
}

/* Outcome of one obstacle detour. */
typedef enum DetourResult {
    DETOUR_CONTINUE,        /* resume the line walk from the sub-target */
    DETOUR_DEAD_END,        /* both followers dead-ended (0x447c64) */
    DETOUR_NO_PROGRESS      /* nothing got closer (0x447d41) */
} DetourResult;

/* 0x4471fa..0x447863: the line is blocked at (blocked_x, blocked_y), not
   the destination. Pick the next exit point (or the destination) as the
   sub-target, follow both edges towards it, rescue or truncate when both
   fail, and adopt the winning list. */
static DetourResult detour(FindPathState *state, int blocked_x, int blocked_y)
{
    if (state->exit_cursor + 1 > exit_count) {
        state->sub_x = state->to_x;
        state->sub_y = state->to_y;
    } else {
        state->sub_x = exit_points[state->exit_cursor].x;
        state->sub_y = exit_points[state->exit_cursor].y;
    }
    state->exit_cursor++;
    uint8_t angle = route_best_angle(state->previous_x, state->previous_y, blocked_x, blocked_y);
    uint32_t saved_count_a = list_a.count, saved_count_b = list_b.count;
    uint32_t saved_start_a = list_a.start, saved_start_b = list_b.start;
    int status_a, status_b;
    follow_both_edges(&state->search, state->previous_x, state->previous_y, state->sub_x, state->sub_y, angle,
                      &status_a, &status_b);
    if (status_a == 2 || status_b == 2) {
        state->last_x = state->sub_x;
        state->last_y = state->sub_y;
    }
    if (status_a == PATH_PARTIAL && status_b == PATH_PARTIAL
        && !rescue_through_exit(state, angle, saved_count_a, saved_start_a, saved_count_b, saved_start_b, &status_a,
                                &status_b)
        && !truncate_at_closest(state, saved_start_a, saved_start_b, &status_a, &status_b)) {
        return DETOUR_NO_PROGRESS;
    }
    if (status_a == 2 || status_b == 2) {
        adopt_winner(status_a, status_b);
    } else if (status_a == PATH_DEAD_END && status_b == PATH_DEAD_END) {
        return DETOUR_DEAD_END;
    }
    /* otherwise the original reports "Error with route - full" (both 4)
       or "Problem with routefind" (3 / 4) through 0x412d70, which ends
       the program (0x4476a4..0x4476d6); the port does not end the game
       and goes on from the sub-target although no list reaches it
       (docs/KNOWN-DIFFERENCES.md) */
    return DETOUR_CONTINUE;
}

PathNode *route_find_path(World *world, int from_x, int from_y, int to_x, int to_y, const GameObject *object,
                          int side, uint8_t *status, uint32_t *remaining, uint32_t *length, int route_mode)
{
    PathOutput out = {status, remaining, length};
    FindPathState state = {
        .search = {world, object, side, route_mode, from_x, from_y},
        .to_x = to_x, .to_y = to_y,
        .last_x = from_x, .last_y = from_y,
    };
    list_a.start = list_a.count = list_b.start = list_b.count = 0;
    *status = PATH_PARTIAL;
    if (from_x == to_x && from_y == to_y) {
        /* the original walks off diagonally and never meets the
           destination again (an endless loop); every caller tests this
           case first, so the port returns an empty route instead */
        return finish_empty(&list_a, from_x, from_y, &out);
    }
    collect_exit_points(&state.search, from_x, from_y, to_x, to_y);
    LineWalk line;
    line_setup(&line, from_x, from_y, to_x, to_y);
    int x = from_x, y = from_y;
    for (;;) {
        state.previous_x = x;
        state.previous_y = y;
        line_step(&line, &x, &y);
        if (square_passable(&state.search, x, y)) {
            state.last_x = x;
            state.last_y = y;
            append_node(&list_a, x, y);
            append_node(&list_b, x, y);
            if (list_a.count >= PATH_MAX_NODES) {
                if (list_b.count >= PATH_MAX_NODES) return finish_both_full(from_x, from_y, to_x, to_y, &out);
                return finish_other_full(&list_b, from_x, from_y, to_x, to_y, &out);
            }
            if (list_b.count >= PATH_MAX_NODES) return finish_other_full(&list_a, from_x, from_y, to_x, to_y, &out);
            if (x == to_x && y == to_y) return finish_complete(&out);
            continue;
        }
        if (x == to_x && y == to_y) return finish_at_closest(from_x, from_y, to_x, to_y, &out);
        switch (detour(&state, x, y)) {
        case DETOUR_DEAD_END: return finish_dead_end(from_x, from_y, to_x, to_y, &out);
        case DETOUR_NO_PROGRESS: return finish_at_closest(from_x, from_y, state.last_x, state.last_y, &out);
        case DETOUR_CONTINUE: break;
        }
        if (state.sub_x == to_x && state.sub_y == to_y) return finish_complete(&out);
        x = state.sub_x;
        y = state.sub_y;
        line_setup(&line, x, y, to_x, to_y);
    }
}

/* ---- the clean-up pass 0x448200 ---- */

/* 0x447eb0: the first node i (of the first twelve) that appears again
   later at j; nodes i .. j-1 are removed by moving the nodes before i up
   to just before j, so the route now starts j - i nodes later. */
static PathNode *remove_first_loop(PathNode *path, uint32_t *length)
{
    if (*length < 2) return path;
    for (uint32_t i = 0; i < *length && i < CLEAN_PASS_LIMIT; i++) {
        for (uint32_t j = i + 1; j < *length; j++) {
            if (path[i].x != path[j].x || path[i].y != path[j].y) continue;
            uint32_t removed = j - i;
            memmove(&path[removed], path, i * sizeof(PathNode));
            *length -= removed;
            return &path[removed];
        }
    }
    return path;
}

/* 0x447f50: drop node 0 when node 1 already touches the unit, then walk
   up to twelve anchors and remove the node between two nodes that touch
   each other (no passability test). A removal shifts the nodes before it
   up by one, so the same anchor is tested again against its new
   neighbour. Stops below three nodes. */
static PathNode *drop_redundant_nodes(int from_x, int from_y, PathNode *path, uint32_t *length)
{
    if (*length <= 2) return path;
    uint32_t base = 0;
    if (within_one_tile(from_x, from_y, path[1].x, path[1].y)) {
        (*length)--;
        base = 1;
        if (*length < 3) return &path[base];
    }
    uint32_t anchor = base;
    for (int iteration = 0;;) {
        if (within_one_tile(path[anchor].x, path[anchor].y, path[anchor + 2].x, path[anchor + 2].y)) {
            memmove(&path[base + 1], &path[base], (anchor - base + 1) * sizeof(PathNode));
            base++;
            (*length)--;
            if (*length < 3) return &path[base];
        }
        anchor++;
        if (anchor + 2 - base >= *length) return &path[base];
        if (++iteration >= CLEAN_PASS_LIMIT) return &path[base];
    }
}

/* One straightening test of 0x448040: `corner` lies beside the straight
   line from `from` to `to` (two tiles apart along one axis); when the
   tile next to `from` on that line is free (route mode 0) the corner
   moves onto it. */
static bool straighten_one(const RouteSearch *search, PathNode from, PathNode *corner, PathNode to)
{
    if (abs(from.x - to.x) == 2) {
        if (from.y != to.y || from.y == corner->y) return false;
        int x = from.x < corner->x ? from.x + 1 : from.x - 1;
        if (!can_unit_use_square(search->world, x, from.y, search->object, search->side, 0)) return false;
        corner->y = from.y;
        return true;
    }
    if (from.x == to.x) {
        if (abs(from.y - to.y) != 2 || from.x == corner->x) return false;
        int y = from.y < corner->y ? from.y + 1 : from.y - 1;
        if (!can_unit_use_square(search->world, from.x, y, search->object, search->side, 0)) return false;
        corner->x = from.x;
        return true;
    }
    return false;
}

/* 0x448040: straighten the unit's tile against node 1, then up to twelve
   node triples. */
static void straighten_doglegs(const RouteSearch *search, int from_x, int from_y, PathNode *path, uint32_t length,
                               bool *changed)
{
    *changed = false;
    if (length < 2) return;
    if (straighten_one(search, (PathNode){from_x, from_y}, &path[0], path[1])) *changed = true;
    if (length < 3) return;
    for (uint32_t anchor = 0, iteration = 0;;) {
        if (straighten_one(search, path[anchor], &path[anchor + 1], path[anchor + 2])) *changed = true;
        anchor++;
        if (anchor + 2 >= length) return;
        if (++iteration >= CLEAN_PASS_LIMIT) return;
    }
}

PathNode *route_clean_path(World *world, int from_x, int from_y, const GameObject *object, int side,
                           PathNode *path, uint32_t *length, int route_mode)
{
    RouteSearch search = {world, object, side, route_mode, from_x, from_y};
    uint32_t before;
    do {
        before = *length;
        path = remove_first_loop(path, length);
    } while (*length != before);
    bool changed;
    do {
        before = *length;
        path = drop_redundant_nodes(from_x, from_y, path, length);
        straighten_doglegs(&search, from_x, from_y, path, *length, &changed);
    } while (*length != before || changed);
    return path;
}
