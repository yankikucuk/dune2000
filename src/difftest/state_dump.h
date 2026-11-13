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

#include "audio/audio.h"
#include "core/world.h"
#include "data/palette.h"
#include "data/resource.h"
#include "interface/interface.h"
#include "render/shade.h"

#include <stdbool.h>

/* What a dump takes from outside the World: the session's interface and
   render state that the original keeps in globals. */
typedef struct DumpSources {
    const MessageLines *message_lines;  /* the message store (0x4fca88) */
    int depth;                          /* the game's bits per pixel, 8 or 16 */
    const Palette *game_palette;        /* at depth 8: the game palette (gPalette_794170) */
    const Resource *tiles;              /* the tile set drawn at this depth (the particles' colours) */
    const ShadeTables *shade;           /* the darken rows of the 8-bit particle colours */
    const Audio *audio;                 /* the speech rings and the sample table's request ticks */
    const Interface *interface;         /* scenarios with player input: the interface's globals, else NULL */
} DumpSources;

/* Write <directory>/tick_<ticks, 6 digits>.d2k for the world's current
   tick with what `sources` adds: the message lines, and at depth 8 the
   game palette and the particles' colour words (the original's values on
   an 8-bit frame; at 16 bits its words are in the rig display's 5-6-5
   format, which the port's 5-5-5 display never holds, so they are left
   unmarked). Returns false when the file cannot be written. */
bool state_dump_write(const World *world, const DumpSources *sources, const char *directory);

#endif
