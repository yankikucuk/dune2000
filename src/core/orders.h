/* Player orders (spec 7.2): records queued with an execution tick and run
   by the model in tick order, so the interface never touches the
   simulation directly. */
#ifndef DUNE2000_CORE_ORDERS_H
#define DUNE2000_CORE_ORDERS_H

#include "core/objects.h"

#include <stdbool.h>
#include <stdint.h>

struct World;

#define ORDER_MAX_ENTRIES 64
#define ORDER_QUEUE_SIZE 256
#define ORDER_LATENCY_SINGLE 2      /* 0x4ddca0 for campaign and skirmish: InitNetwork 0x442d02 copies 0x4ddcdc (2) */

enum OrderType {
    ORDER_MOVE = 19, ORDER_ATTACK_UNIT = 20, ORDER_ATTACK_BUILDING = 21, ORDER_ATTACK_TILE = 22,
    ORDER_HARVESTER_TO_REFINERY = 23, ORDER_GUARD = 24, ORDER_SCATTER = 25, ORDER_RETREAT = 26, ORDER_ALLY = 27,
    ORDER_STOP_UNITS = 28, ORDER_STOP_BUILDINGS = 29, ORDER_BUILDING_ATTACK_UNIT = 30,
    ORDER_BUILDING_ATTACK_BUILDING = 31, ORDER_SET_PRIMARY = 32, ORDER_REPAIR_UNIT = 33,
    ORDER_TOGGLE_REPAIR = 34, ORDER_SELL = 35, ORDER_BUILD_PICK = 36, ORDER_BUILD_CANCEL = 37,
    ORDER_PLACE_BUILDING = 38, ORDER_UNIT_PICK = 39, ORDER_UNIT_CANCEL = 40, ORDER_STARPORT_PICK = 41,
    ORDER_STARPORT_UNPICK = 42, ORDER_STARPORT_PURCHASE = 43, ORDER_STARPORT_CANCEL = 44,
    ORDER_UPGRADE_PICK = 45, ORDER_UPGRADE_CANCEL = 46, ORDER_SPECIAL_ACTION = 47, ORDER_SPECIAL_WEAPON = 48,
    ORDER_PLAYER_LEFT = 49
};

typedef struct Order {
    uint8_t type;
    uint8_t side;
    uint8_t target_side;
    uint8_t building_x, building_y;      /* order 38 */
    uint16_t tile_x, tile_y;
    uint16_t target_index;               /* NO_OBJECT none */
    uint16_t count;                      /* entries in the list, or one parameter in list[0] */
    int16_t list[ORDER_MAX_ENTRIES];
    uint32_t execute_tick;
    uint32_t sequence;
} Order;

typedef struct OrderQueue {
    Order orders[ORDER_QUEUE_SIZE];
    int count;
    uint32_t next_sequence;      /* the last sequence number given out (0x6b1da0), 0 before the first order */
} OrderQueue;

/* Queue an order for execution at the current tick plus the latency. */
bool orders_queue(struct World *world, const Order *order);

/* Run every queued order whose tick has come (ProcessOrderQueue 0x445260). */
void orders_process(struct World *world);

/* ProcessOrder (0x43f230): apply one order to the model now. */
void order_execute(struct World *world, const Order *order);

#endif
