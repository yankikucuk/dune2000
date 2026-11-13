/* Credits (engine-spec-v2 credits.md, 0x455640..0x4556f0): two real pools (spice, cash) and two pending deltas
   that animate the displayed total towards the target. */
#ifndef DUNE2000_CORE_CREDITS_H
#define DUNE2000_CORE_CREDITS_H

#include "core/side.h"

#include <stdbool.h>

/* TakeCredits (0x455640): false when the side cannot afford the amount
   (real pools plus both drips); spice is spent before cash. */
bool credits_take(Side *side, int32_t amount);

/* AddSpice / AddCash (0x4556b0 / 0x4556d0): book a pending delta. */
void credits_add_spice(Side *side, int32_t amount);
void credits_add_cash(Side *side, int32_t amount);

/* UpdateCashDrip (0x4556f0, every side every tick): opposite drips cancel
   by moving real money between the pools, then each real pool moves by
   max(10, (|cash drip| + |spice drip|) / 16). Returns the number of pools
   that moved: the local side hears S_MONEYTICK once for each. */
int credits_update_drip(Side *side);

/* Silo capacity (0x4329c0, every tick): 2000 per refinery (kind 4) and
   1500 per silo (kind 5); spice above it is destroyed, a negative spice
   drip keeping the total of spice and drip. */
void credits_update_capacity(Side *side, const Templates *templates);

/* Cost percentage by difficulty / handicap level 0..2 (0x42a890). */
int credits_cost_percent(int level);

/* Build speed percentage by level 0..2 (0x42a840). */
int credits_speed_percent(int level);

static inline int32_t credits_total(const Side *side)
{
    return side->spice + side->cash + side->spice_drip + side->cash_drip;
}

/* The real pools, spice + cash, without the pending drips: what the pick
   orders (0x43d03b, 0x43da45, 0x43ede1), DoRepairs (0x43285d) and the
   LOWMONEY test (0x42eca4) look at. Unsigned like the original's
   comparisons. */
static inline uint32_t credits_real(const Side *side)
{
    return (uint32_t)side->spice + (uint32_t)side->cash;
}

#endif
