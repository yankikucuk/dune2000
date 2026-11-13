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

/* Round 2 (reports/ROUND-2.md). */
#define DUMP_EVENTS_ADDRESS 0x6afbb8u      /* 64 mission events of 0x48 bytes (06 mission-file.md) */
#define DUMP_EVENT_SIZE 0x48u
#define DUMP_EVENT_COUNT 64u
#define DUMP_CONDITIONS_ADDRESS 0x6b0de0u  /* 48 mission conditions of 0x1c bytes */
#define DUMP_CONDITION_SIZE 0x1cu
#define DUMP_CONDITION_COUNT 48u
#define DUMP_PARTICLES_ADDRESS 0x6b2460u   /* 0x1000 sand particles of 0x18 bytes (10-render particles.md) */
#define DUMP_PARTICLE_SIZE 0x18u
#define DUMP_PARTICLE_COUNT 0x1000u
/* The order queue is a linked list of heap nodes (01-foundations/order-queue.md):
   the chunk "order_queue" holds the records (the first 0xa8 bytes of each
   node) in queue order from the head 0x6b1d94, DUMP_ORDER_COUNT of them,
   unused records zero. */
#define DUMP_ORDER_QUEUE_ADDRESS 0x6b1d94u
#define DUMP_ORDER_SIZE 0xa8u
#define DUMP_ORDER_COUNT 64u

/* The measured ticks per second (MTPS word 0x6b2398) both sides run with.
   The original measures it from the frames drawn each second (the window
   procedure's timer, 0x49ff81), so under Wine it follows the host's speed;
   the hook pins it, and the port's harness uses the same value. It enters
   the model only through the end countdown (SinglePlayerDelay x MTPS,
   0x43191d). */
#define DUMP_TICKS_PER_SECOND 20u

#endif
