/*
 * Copy of difftest/common/dump_format.h of the differential test rig
 * (~/Developer/experiments/dune/difftest, owner decision 18); keep the two
 * identical so the original and the port read scenarios and dumps alike.
 *
 * State dump container shared by both sides of the differential test rig.
 *
 * One file per dumped tick, named tick_<tick, 6 digits>.d2k, little endian:
 *
 *     char     magic[8]      "D2KDIFF1"
 *     uint32_t tick          gGameTicks_50ff64 after the tick ran
 *     uint32_t chunk_count
 *     chunk_count times:
 *         char     name[16]  zero padded, e.g. "sides", "cells", "rng"
 *         uint32_t address   the original's virtual address of the first byte
 *         uint32_t size      bytes of data
 *         uint32_t flags     DUMP_CHUNK_MASKED: a mask of `size` bytes follows the data
 *         uint8_t  data[size]
 *         uint8_t  mask[size]  only with DUMP_CHUNK_MASKED: 0xff where `data` holds a value
 *
 * The original dumps raw memory (no mask: every byte is a value). The port
 * writes the same addresses in the original's record layouts, with a mask
 * that marks the bytes its own state provides; the comparator compares only
 * masked bytes and reports the fields the port does not model.
 */
#ifndef DIFFTEST_DUMP_FORMAT_H
#define DIFFTEST_DUMP_FORMAT_H

#include <stdint.h>

#define DUMP_MAGIC "D2KDIFF1"
#define DUMP_CHUNK_NAME_SIZE 16
#define DUMP_CHUNK_MASKED 1u

/* The regions of the original's memory that make up the game state
   (engine-spec-v2 01-foundations/records.md). */
#define DUMP_SIDES_ADDRESS 0x794518u       /* 8 side records */
#define DUMP_SIDE_STRIDE 0x26990u
#define DUMP_SIDE_COUNT 8u
#define DUMP_CELLS_ADDRESS 0x510958u       /* 128 x 128 cells of 12 bytes */
#define DUMP_CELL_SIZE 12u
#define DUMP_CELL_COUNT (128u * 128u)
#define DUMP_MAP_SIZE_ADDRESS 0x510950u    /* map width, map height (dwords) */
#define DUMP_CRATES_ADDRESS 0x510700u      /* 30 crate / bloom records of 12 bytes */
#define DUMP_CRATE_SIZE 12u
#define DUMP_CRATE_COUNT 30u
#define DUMP_OPPONENTS_ADDRESS 0x4ec3e0u   /* 8 opponent records */
#define DUMP_OPPONENT_STRIDE 0x1db8u
#define DUMP_HOSTILITY_ADDRESS 0x7944d8u   /* byte[8][8] */

#endif
