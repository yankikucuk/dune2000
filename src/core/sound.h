/* Sound events raised by the simulation (spec 5.1 effect sources). The core
   never plays anything: it records events that the audio layer drains. */
#ifndef DUNE2000_CORE_SOUND_H
#define DUNE2000_CORE_SOUND_H

#include <stdint.h>

#define SOUND_EVENT_RING 64

typedef enum SoundEventKind {
    SOUND_EFFECT_AT_TILE = 1,      /* 0x458460: a registry id at a tile */
    SOUND_VOICE = 2,               /* 0x458760 / 0x458840: a queued speech id (house-resolved by the audio layer) */
    SOUND_RESPONSE = 3,            /* PlayUnitResponse: a non-unique response id */
    SOUND_EFFECT_IF_SEEN = 4,      /* a tile effect only while the tile is on screen and the sample is not playing (thumper, worm sign) */
    SOUND_VOICE_IF_SEEN = 5        /* a voice only while the tile is on screen (S_WORMSIGN) */
} SoundEventKind;

typedef struct SoundEvent {
    uint8_t kind;
    int16_t sound;                 /* samples.uib index, or -1 to resolve a message key */
    uint8_t x, y;
    uint8_t unique, priority;
    int16_t interval;
    uint8_t side;                  /* the side the event concerns (voices only for the local side) */
} SoundEvent;

typedef struct SoundEvents {
    SoundEvent ring[SOUND_EVENT_RING];
    int head, count;
} SoundEvents;

void sound_events_push(SoundEvents *events, const SoundEvent *event);
int sound_events_pop(SoundEvents *events, SoundEvent *out);   /* 1 when an event was taken */

#endif
