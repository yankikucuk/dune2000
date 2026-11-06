/* The sound system (spec 5.1): six sample channels (0 speech, 1..5
   positional effects), the voice queues, house voices, unit responses and
   the mixer. Platform independent: the SDL layer only pulls mixed frames. */
#ifndef DUNE2000_AUDIO_AUDIO_H
#define DUNE2000_AUDIO_AUDIO_H

#include "core/production.h"
#include "core/world.h"
#include "data/aud.h"
#include "data/game_data.h"
#include "data/sound_rs.h"

#include <stdbool.h>
#include <stdint.h>

#define AUDIO_RATE 22050
#define AUDIO_CHANNELS 6
#define VOICE_QUEUE_SLOTS 5
#define SOUND_CACHE_SLOTS 327

typedef struct AudioChannel {
    int sound;              /* registry id, -1 idle */
    size_t position;        /* frame cursor */
    uint32_t fraction;      /* 16.16 sub-frame position for files below 22,050 Hz */
    int pan;                /* 0 left .. 0x40 centre .. 0x7f right */
    int volume;             /* 0 .. 127 */
    bool busy;
} AudioChannel;

typedef struct VoiceQueue {
    int sounds[VOICE_QUEUE_SLOTS];
    int count;
} VoiceQueue;

typedef struct Audio {
    const GameData *data;
    char directory[1024];
    SoundRs effects;
    bool effects_loaded;
    PcmSound cache[SOUND_CACHE_SLOTS];
    bool cached[SOUND_CACHE_SLOTS];
    bool missing[SOUND_CACHE_SLOTS];
    AudioChannel channels[AUDIO_CHANNELS];
    VoiceQueue queues[2];              /* priority 0 and 1 */
    uint32_t last_played[SOUND_CACHE_SLOTS];
    int sfx_volume;                    /* gSFXVolume 0..100 */
    int music_volume;                  /* gCDVolume */
    bool enabled;
    int local_house;
    int view_centre_x, view_centre_y;  /* tiles */
    int map_width;
    uint32_t tick;
    PcmSound music;
    bool music_loaded;
    size_t music_position;
    char music_directory[1024];        /* where the .aud tracks live (the CD's MUSIC directory), "" none */
    char music_stem[16];               /* the track playing */
    int music_rotation_house;          /* campaign: next track per TrackForHouse when one ends; -1 loops */
    uint32_t music_random;
} Audio;

/* Open the registry and SOUND.RS; false when the archive is missing (effects disabled). */
bool audio_init(Audio *audio, const GameData *data, const char *data_directory, int local_house);
void audio_free(Audio *audio);

/* PlaySample (0x458130) with the channel range and the steal policy. */
int audio_play_sample(Audio *audio, int sound, int pan, int volume, int first_channel, int last_channel, int policy);

/* 0x458460: a positional effect at a tile. */
void audio_play_effect_at(Audio *audio, int sound, int tile_x, int tile_y);

/* 0x458760: queue a voice; non-unique voices are dropped when anything is queued. */
void audio_queue_voice(Audio *audio, int sound, bool unique, int interval, int priority);

/* The house voice of a message (0x458840 with the S_ / H_ / O_ ids). */
void audio_announce(Audio *audio, GameMessage message);

/* PlayUnitResponse (0x4874a0) for a selection of unit templates. */
void audio_unit_response(Audio *audio, const World *world, const uint16_t *units, int count, bool confirm);

/* Drain the world's sound events and update the view centre for panning. */
void audio_update(Audio *audio, World *world, int scroll_x, int scroll_y);

/* Start a music track <music directory>/<stem>.aud (the name matched ignoring
   case); missing files are ignored. The track loops unless a rotation is set. */
void audio_play_music(Audio *audio, const char *stem);

/* The directory of the music tracks (RESOURCE.CFG points the retail game at
   the CD's MUSIC directory, spec 5.1). */
void audio_set_music_directory(Audio *audio, const char *directory);

/* In a running campaign mission the end of a track starts a random other
   track accepted by TrackForHouse (0x469870, 0x469b10); -1 turns it off. */
void audio_set_music_rotation(Audio *audio, int house);

/* Stop the music; no track is current afterwards (StopCDTrack 0x45e5d0). */
void audio_stop_music(Audio *audio);

/* Mix `frames` stereo 16-bit frames at 22,050 Hz. */
void audio_mix(Audio *audio, int16_t *out, int frames);

/* The registry index of a key such as "S_BUILDUP", -1 when unknown. */
int audio_sound_id(const Audio *audio, const char *key);

#endif
