/* Port side of the differential test rig (owner decision 18): writes the
   World as a dump in the original's memory layout (difftest/dump_format.h),
   so the rig's comparator can read the original's raw memory and the port's
   state with the same record layouts (engine-spec-v2
   01-foundations/records.md).

   Every value the port keeps is written at the original's address of that
   value and marked in the chunk's mask; bytes the port does not keep stay
   unmarked, and the comparator reports them as "not modelled" instead of
   as differences. List links are written as slot indexes (0xffffffff for
   none), the form the comparator turns the original's pointers into. */
#ifndef DUNE2000_DIFFTEST_STATE_DUMP_H
#define DUNE2000_DIFFTEST_STATE_DUMP_H

#include "core/world.h"
#include "interface/interface.h"

#include <stdbool.h>

/* Write <directory>/tick_<ticks, 6 digits>.d2k for the world's current
   tick, with the interface's message lines (the original keeps them at
   0x4fca88). Returns false when the file cannot be written. */
bool state_dump_write(const World *world, const MessageLines *message_lines, const char *directory);

#endif
