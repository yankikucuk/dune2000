/* Saved games of this port (ADR 0002): the World, the view and the
   interface state written as one image with a version header; original
   .SAV files are not read. */
#ifndef DUNE2000_CORE_SAVE_GAME_H
#define DUNE2000_CORE_SAVE_GAME_H

#include "core/world.h"

#include <stdbool.h>

/* 2: 16-bit route budget and wait of units.
   3: the interface block 0x50efa0..0x50eff3 (SavedInterface).
   4: the sidebar button states (0x429789 / 0x429bcc).
   5: the building and upgrade records and the upgrade page slots hold
      building templates, as the original does (0x43da53, 0x43edc4, 0x45786d). */
#define SAVE_GAME_VERSION 5

/* The port's counterparts of the interface block 0x50efa0..0x50eff3, the
   0x54 bytes the original writes after the side records (0x42977c) and
   reads back at 0x429bab. Plain data, so the core does not depend on the
   interface layer; interface/interface_save.c fills it and applies it.

   Not here, although inside the block: 0x50efa4 (the page drawn last
   frame, which the load clears and the port does not model), 0x50efcc ..
   0x50efeb (no instruction refers to them), the radar fade counter
   0x50efec (the load sets it to 1 whatever was saved, 0x429bc2) and the
   one-shot flags 0x50eff0 / 0x50eff1, which the port keeps in the World
   (Side.low_money_announced, World.radar_announced) and so saves with it. */
typedef struct SavedInterface {
    int32_t sidebar_page;                             /* 0x50efa0: 1 build, 2 starport, 3 upgrade */
    int32_t cursor_mode;                              /* 0x50efa8: 0 normal .. 5 Death Hand target */
    /* the building type placed in cursor mode 1; the original reads it from
       the side (+0x2651c, 0x41049e), which its save keeps with the sides */
    int32_t place_type;
    int32_t building_scroll, unit_scroll;             /* 0x50efb0 / 0x50efb4 */
    int32_t building_scroll_drawn, unit_scroll_drawn; /* 0x50efb8 / 0x50efbc */
    int32_t drag_x, drag_y;                           /* 0x50efc0 / 0x50efc4: selection box anchor */
    uint8_t map_toggle;                               /* 0x50efac: the radar area shows the score panel */
    uint8_t placement_valid;                          /* 0x50efad: the placement cursor is on a legal cell */
    uint8_t dragging;                                 /* 0x50efc8: a selection box is being dragged */
    uint8_t unused;                                   /* keeps the size a multiple of four */
    /* the state byte of each of the 15 sidebar buttons (0x50ee4c + 0x18 * i),
       written one by one after the block (0x429789..0x4297a5) and read back
       the same way (0x429bcc..0x429be8) */
    uint8_t button_state[15];
    uint8_t unused_tail;                              /* keeps the size a multiple of four */
} SavedInterface;

typedef struct SaveHeader {
    char magic[8];              /* "D2KSAVE\0" */
    uint32_t version;
    uint32_t world_size;        /* sizeof(World) of the writer */
    int32_t scroll_x, scroll_y;
    char description[64];
    char mission_stem[16];
    uint8_t house;
    uint8_t mission_number;
    SavedInterface interface;   /* version 3 */
} SaveHeader;

bool save_game_write(const char *path, const World *world, const SaveHeader *header);

/* Read only the header (the saved-game lists of the menus); false for a
   save of another version or World layout, which could not be loaded. */
bool save_game_read_header(const char *path, SaveHeader *header);

/* Read a save; the data pointer of the world is restored by the caller. */
bool save_game_read(const char *path, World *world, SaveHeader *header);

#endif
