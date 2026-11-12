/* The interface state kept in a saved game: the view position and the
   port's counterparts of the original's interface block 0x50efa0..0x50eff3
   (written at 0x42977c, read back at 0x429bab). See SavedInterface in
   core/save_game.h for the variables and the ones left out. */
#ifndef DUNE2000_INTERFACE_INTERFACE_SAVE_H
#define DUNE2000_INTERFACE_INTERFACE_SAVE_H

#include "core/save_game.h"
#include "interface/interface.h"

/** Copy the view position and the interface block of `interface` into
    the header of a save about to be written. */
void interface_save_state(const Interface *interface, SaveHeader *header);

/** Apply a loaded header to an interface just set up by interface_init:
    the view position and the block as 0x429bab reads it back, then the
    two fix-ups that follow it (0x429bb8: the page drawn last frame is
    cleared, which the port does not model; 0x429bc2: the radar fade
    counter is 1, so an online radar is drawn again and an offline one
    fades its emblem in from the start). */
void interface_restore_state(Interface *interface, const SaveHeader *header);

#endif
