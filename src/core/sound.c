#include "core/sound.h"

void sound_events_push(SoundEvents *events, const SoundEvent *event)
{
    if (events->count >= SOUND_EVENT_RING) return;
    events->ring[(events->head + events->count) % SOUND_EVENT_RING] = *event;
    events->count++;
}

int sound_events_pop(SoundEvents *events, SoundEvent *out)
{
    if (events->count == 0) return 0;
    *out = events->ring[events->head];
    events->head = (events->head + 1) % SOUND_EVENT_RING;
    events->count--;
    return 1;
}
