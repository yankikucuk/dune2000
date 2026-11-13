#include "core/credits.h"

#include <stdlib.h>

#define REFINERY_KIND 4
#define SILO_KIND 5
#define REFINERY_CAPACITY 2000
#define SILO_CAPACITY 1500

/* Spend (0x455640): refused when the price is above the sum of the four
   money terms (signed); otherwise the spice drip pays while spice plus its
   drip is above the price, else all the spice goes (drip = -spice) and the
   cash drip pays the rest. A negative price (a production step of 0 whose
   rounding leaves the paid total above the float total) is paid back the
   same way. */
bool credits_take(Side *side, int32_t amount)
{
    int32_t spice = side->spice;
    int32_t spice_drip = side->spice_drip;
    int32_t cash_drip = side->cash_drip;
    if (amount > side->cash + spice + spice_drip + cash_drip) return false;
    if (spice + spice_drip > amount) {
        side->spice_drip = spice_drip - amount;
        return true;
    }
    side->cash_drip = cash_drip - (amount - (spice_drip + spice));    /* 0x455688 */
    side->spice_drip = -spice;
    return true;
}

void credits_add_spice(Side *side, int32_t amount)
{
    side->spice_drip += amount;
}

void credits_add_cash(Side *side, int32_t amount)
{
    side->cash_drip += amount;
}

/* One pool moves by at most `step` towards its pending drip (0x45583c). */
static void move_towards(int32_t *pool, int32_t *drip, int32_t step)
{
    int32_t delta = *drip;
    if (delta > step) {
        delta = step;
    } else if (delta < -step) {
        delta = -step;
    }
    *pool += delta;
    *drip -= delta;
}

/* Opposite-signed drips cancel (0x455743..0x4557d8): the smaller one is
   booked at once by moving real money between the two pools, so pending
   income arriving as cash while spice is being spent lands in the spice
   pool (which the silos cap), and the other way round. */
static void cancel_opposite_drips(Side *side)
{
    int32_t cash_drip = side->cash_drip, spice_drip = side->spice_drip;
    bool opposite = (cash_drip < 0 && spice_drip > 0) || (cash_drip > 0 && spice_drip < 0);
    if (!opposite) return;
    if (abs(cash_drip) >= abs(spice_drip)) {
        side->cash_drip = cash_drip + spice_drip;
        side->cash -= spice_drip;
        side->spice += spice_drip;
        side->spice_drip = 0;
    } else {
        side->spice_drip = spice_drip + cash_drip;
        side->spice -= cash_drip;
        side->cash += cash_drip;
        side->cash_drip = 0;
    }
}

int credits_update_drip(Side *side)
{
    cancel_opposite_drips(side);
    int32_t step = (abs(side->cash_drip) + abs(side->spice_drip)) / 16;
    if (step < 10) {
        step = 10;
    }
    int ticks = 0;
    if (side->cash_drip != 0) {
        ticks++;
        move_towards(&side->cash, &side->cash_drip, step);
    }
    if (side->spice_drip != 0) {
        ticks++;
        move_towards(&side->spice, &side->spice_drip, step);
    }
    return ticks;
}

void credits_update_capacity(Side *side, const Templates *templates)
{
    int32_t capacity = 0;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Building *building = &side_object(side, i)->as.building;
        uint8_t kind = templates->buildings[building->template_index].kind;
        if (kind == REFINERY_KIND) {
            capacity += REFINERY_CAPACITY;
        } else if (kind == SILO_KIND) {
            capacity += SILO_CAPACITY;
        }
    }
    side->spice_capacity = capacity;
    /* 0x432a32: spice above the capacity is destroyed; a pending income
       is dropped, a pending payment keeps spice + drip */
    if ((uint32_t)side->spice > (uint32_t)capacity) {
        if (side->spice_drip >= 0) {
            side->spice_drip = 0;
        } else {
            side->spice_drip += side->spice - capacity;
        }
        side->spice = capacity;
    }
}

/* CostHandicap (0x42a890): 75 for byte 0, 100 for 1, 125 for anything else. */
int credits_cost_percent(int level)
{
    if (level == 0) return 75;
    return level == 1 ? 100 : 125;
}

/* SpeedHandicap (0x42a840): 125 for byte 0, 100 for 1, 75 for anything else. */
int credits_speed_percent(int level)
{
    if (level == 0) return 125;
    return level == 1 ? 100 : 75;
}
