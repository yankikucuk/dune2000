#include "core/credits.h"

#include <stdlib.h>

#define REFINERY_KIND 4
#define SILO_KIND 5
#define REFINERY_CAPACITY 2000
#define SILO_CAPACITY 1500

bool credits_take(Side *side, int32_t amount)
{
    if (amount > credits_total(side)) {
        return false;
    }
    int32_t spice_available = side->spice + side->spice_drip;
    int32_t from_spice = amount < spice_available ? amount : spice_available;
    if (from_spice < 0) {
        from_spice = 0;
    }
    side->spice_drip -= from_spice;
    side->cash_drip -= amount - from_spice;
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

static int32_t move_towards(int32_t *pool, int32_t *drip, int32_t step)
{
    int32_t delta = *drip;
    if (delta > step) {
        delta = step;
    } else if (delta < -step) {
        delta = -step;
    }
    *pool += delta;
    *drip -= delta;
    return delta;
}

bool credits_update_drip(Side *side)
{
    if ((side->cash_drip < 0) != (side->spice_drip < 0) && side->cash_drip != 0 && side->spice_drip != 0) {
        /* Opposite signs cancel against each other first. */
        int32_t cancel = abs(side->cash_drip) < abs(side->spice_drip) ? abs(side->cash_drip) : abs(side->spice_drip);
        side->cash_drip += side->cash_drip < 0 ? cancel : -cancel;
        side->spice_drip += side->spice_drip < 0 ? cancel : -cancel;
    }
    int32_t step = (abs(side->cash_drip) + abs(side->spice_drip)) / 16;
    if (step < 10) {
        step = 10;
    }
    int32_t moved = move_towards(&side->spice, &side->spice_drip, step);
    moved |= move_towards(&side->cash, &side->cash_drip, step);
    return moved != 0;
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
    if (side->spice > capacity) {
        side->spice = capacity;
        if (side->spice_drip > 0) {
            side->spice_drip = 0;
        }
    }
}

int credits_cost_percent(int level)
{
    static const int percent[3] = {75, 100, 125};
    return percent[level < 0 ? 0 : level > 2 ? 2 : level];
}

int credits_speed_percent(int level)
{
    static const int percent[3] = {125, 100, 75};
    return percent[level < 0 ? 0 : level > 2 ? 2 : level];
}
