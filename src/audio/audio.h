/* The sound system (engine-spec-v2 area 11, `Sound` 0x457a80..0x4590e0):
   the sample manager's six channels (0 speech, 1..5 positional effects)
   and its sixteen 64 KB cache slots, the two speech rings and the AUD
   streamer on channel 0, house voices, unit responses, and the music
   streamer with its three 32 KB buffers. Platform independent: the SDL
   layer only pulls mixed frames.

   The Miles Sound System calls of the original are modelled here: a
   channel is "playing" (`AIL_sample_status & 4`) while its WAV or its
   stream still has samples; a stream has two Miles buffers that
   `AIL_sample_buffer_ready` hands out in turn once played and that
   `AIL_load_sample_buffer` fills with a copy. Pan and volume reach the
   mixer as the game passes them (pan 0..0x7f, volume 0..100). */
#ifndef DUNE2000_AUDIO_AUDIO_H
#define DUNE2000_AUDIO_AUDIO_H

#include "core/production.h"
#include "core/rng.h"
#include "core/world.h"
#include "data/aud.h"
#include "data/game_data.h"
#include "data/sound_rs.h"

#include <stdbool.h>
#include <stdint.h>

#define AUDIO_RATE 22050
#define AUDIO_CHANNELS 6
#define VOICE_QUEUE_SLOTS 5
#define SAMPLE_CACHE_SLOTS 16                  /* cache_dc[16] (0x457e00) */
#define SAMPLE_SLOT_BYTES 0x10000              /* one cache slot, also the largest entry (0x457f20) */
#define SPEECH_FILE_BYTES 0x10000              /* gSpeechFileBuf_78e158: at most 64 KB of a speech file */
#define STREAM_BUFFER_BYTES 0x8000             /* one speech half or one music buffer */
#define MUSIC_BUFFERS 3                        /* musicBuf_1a0: 3 x 0x8000 */
#define MUSIC_CHUNK_BYTES 0x2000               /* musicChunk_1a4 */
#define SOUND_TABLE_SIZE 512                   /* samples.uib ids with a repeat-delay stamp (327 ship) */

/* One Miles stream (double-buffered sample): two buffers loaded in turn
   and played in the order they were loaded. A buffer loaded with 0 bytes
   ends the stream once the other one has played. Miles keeps only the
   caller's pointer and length (AIL_load_sample_buffer, MSS32.DLL
   0x2000cab0 / 0x2000e9f0: start[n], len[n], pos[n] = 0) and reads the
   bytes when it mixes, so what plays is what the memory holds then. */
typedef struct AudioStream {
    const uint8_t *buffers[2];                 /* the caller's memory, read while mixing */
    uint32_t lengths[2];                       /* bytes loaded */
    bool loaded[2];                            /* waiting or playing */
    int next_load;                             /* the buffer AIL_sample_buffer_ready names next */
    int playing;                               /* the buffer being played */
    uint32_t position;                         /* byte cursor in `playing` */
} AudioStream;

/* A channel record (`this + 4 + ch * 0x24`) with its Miles sample. */
typedef struct AudioChannel {
    int sound;                                 /* id_1c: the sample id, -1 none */
    int slot;                                  /* slot_20: the cache slot, -1 none */
    int pan;                                   /* pan_8: 0 left .. 0x40 centre .. 0x7f right */
    int volume;                                /* vol_18 / AIL_sample_volume: 0..100 */
    bool streaming;                            /* the handle plays the speech stream (channel 0 only) */
    bool busy;                                 /* a WAV is playing (status bit 4 for a file sample) */
    const PcmSound *pcm;                       /* the WAV of the cache slot */
    size_t position;                           /* frame cursor in `pcm` */
    uint32_t fraction;                         /* 16.16 sub-frame position for WAVs below 22,050 Hz */
} AudioChannel;

/* A cache slot (`this + 0xdc + k * 0xc`): one SOUND.RS WAV. */
typedef struct SampleSlot {
    int id;                                    /* id_dc, -1 free */
    uint32_t last_used;                        /* lastUsed_e4: gGameTicks */
    PcmSound pcm;                              /* the decoded WAV (Miles plays the file from buf_e0) */
} SampleSlot;

/* One speech ring (0x78e0c0 / 0x78e0c8 / 0x78e0f0): `head` the next
   slot written (gSpeechTail), `tail` the next one read (gSpeechHead);
   empty when they meet, full with one slot still free. */
typedef struct VoiceQueue {
    int sounds[VOICE_QUEUE_SLOTS];
    int head, tail;
} VoiceQueue;

/* The music streamer (ISampleManager +0x1a0..+0x1fc). */
typedef struct MusicPlayer {
    uint8_t *file;                             /* musicFile_1ac: the open track, read whole; NULL = no music */
    size_t file_size;
    size_t cursor;                             /* the file position */
    uint8_t buffers[MUSIC_BUFFERS * STREAM_BUFFER_BYTES];   /* musicBuf_1a0, contiguous as allocated */
    uint8_t chunk[MUSIC_CHUNK_BYTES];          /* musicChunk_1a4 */
    uint8_t scratch[0x10000];                  /* port only: a whole chunk as read */
    uint32_t lengths[MUSIC_BUFFERS];           /* musicLen_1b4 */
    int part;                                  /* musicPart_1a8 */
    ImaState ima;                              /* musicIma_1c0 */
    bool allocated;                            /* musicBuf_1a0 != 0: the sample handle exists */
    AudioStream stream;                        /* musicSample_1b0 */
    int volume;                                /* AIL_sample_volume of the music sample */
} MusicPlayer;

typedef struct Audio {
    const GameData *data;
    char directory[1024];                      /* gDataDir_50bee0 */
    SoundRs effects;                           /* GAMESFX\sound.rs */
    bool effects_loaded;
    AudioChannel channels[AUDIO_CHANNELS];
    SampleSlot slots[SAMPLE_CACHE_SLOTS];
    VoiceQueue queues[2];                      /* priority 0 and 1 */
    uint32_t last_requested[SOUND_TABLE_SIZE]; /* lastPlayed_8 of the sample table entries */
    /* the speech streamer */
    bool speech_playing;                       /* gSpeechPlaying_78e16c */
    bool speech_from_cache;                    /* gSpeechFromCache_78e170 */
    uint8_t speech_file[SPEECH_FILE_BYTES + 4];   /* gSpeechFileBuf_78e158 (+4 readable bytes past it) */
    uint32_t speech_file_length;               /* gSpeechFileLen_78e15c */
    uint32_t speech_read_position;             /* gSpeechReadPos_78e160 */
    uint8_t speech_pcm[2 * STREAM_BUFFER_BYTES];  /* gSpeechPcm_78e168: two halves */
    int speech_half;                           /* gSpeechHalf_78e164 */
    ImaState speech_ima;                       /* gSpeechIma_78e0f8 */
    AudioStream speech_stream;                 /* channel 0's buffers */
    /* the settings and the game state the sound code reads */
    int sfx_volume;                            /* gSFXVolume_4e0150, 0..100 */
    int music_volume;                          /* gCDVolume_4e0154, 0..100 */
    bool in_game;                              /* gGameState_4d9ce8 == 2 */
    bool campaign;                             /* gGameType_790904 == 0 */
    bool mission_running;                      /* g_510538 */
    bool enabled;                              /* gSoundEnabled_4e6ccc */
    int local_house;                           /* gSideHouse_8c9198[gSideId_7941d4] */
    int view_centre_x, view_centre_y;          /* cells, 0x458460 */
    int view_half_width, view_half_height;     /* cells */
    int map_width;                             /* gMapWidth_510950 */
    uint32_t tick;                             /* gGameTicks_50ff64 */
    /* the music */
    MusicPlayer music;
    char music_directory[1024];                /* gMusicDir_50c010 */
    char music_stem[16];                       /* gCurrentTrack_790568: kept by the callers */
    bool music_track_ended;                    /* gTrackEnded_78e140 */
    /* set only by the differential test rig (owner decision 18): speech
       ends the moment it starts and channel 0 never counts as playing in
       PlaySpeech, as the rig's hook makes the original's speech behave
       (difftest/README.md, "The original's nondeterminism"), so the rings
       follow the game and not the sound card's clock */
    bool instant_speech;
} Audio;

/* InitSound (0x458370) and the constructor (0x457cc0): six idle channels
   at pan 0x40 / volume 0x40, sixteen free cache slots. SOUND.RS is read
   here (OpenSoundRs 0x457a80 runs before the first cache fill); false
   when it is missing (effects silent). */
bool audio_init(Audio *audio, const GameData *data, const char *data_directory, int local_house);

/* Release everything (ShutdownSound 0x4583b0 at exit). */
void audio_free(Audio *audio);

/* The movie widget around a film: StopMusic, StopAllChannels and
   ShutdownSound before it (0x475b08..0x475b18), InitSound after it
   (0x475c44): the cache and the channels start empty again. */
void audio_shutdown_for_movie(Audio *audio);
void audio_restart_after_movie(Audio *audio);

/* PlaySample (0x458130): channels first..last, a free one first, else the
   quietest by mode (0 replace, 1 never, other: only when quieter).
   Returns the channel or -1. */
int audio_play_sample(Audio *audio, int sound, int pan, int volume, int first_channel, int last_channel, int mode);

/* PlayPositionalSound (0x458460): an effect at a cell. */
void audio_play_effect_at(Audio *audio, int sound, int cell_x, int cell_y);

/* IsSamplePlaying (0x458410): a channel plays that id. */
bool audio_sample_playing(const Audio *audio, int sound);

/* PlaySpeech (0x458760). */
void audio_queue_voice(Audio *audio, int sound, bool urgent, int repeat_delay, int priority);

/* PlayHouseSpeech (0x458840): the S_ / H_ / O_ variant of `key` (without
   its prefix) by the local side's house; another house plays nothing. */
void audio_house_voice(Audio *audio, const char *key, bool urgent, int repeat_delay, int priority);

/* The entries waiting in a voice ring. */
int audio_queue_length(const VoiceQueue *queue);

/* gSpeechPlaying_78e16c, or a request still waiting in a ring (the
   menus' "speech pending" test). */
bool audio_speech_pending(const Audio *audio);

/* ResetSpeech (0x4588c0): both rings empty, half 0, not playing. */
void audio_reset_voice_queues(Audio *audio);

/* The house voice of a message: the caller's PlayHouseSpeech arguments. */
void audio_announce(Audio *audio, GameMessage message);

/* PlayUnitResponse (0x4874a0) for the local side's selected units. */
void audio_unit_response(Audio *audio, const World *world, const uint16_t *units, int count, bool confirm);

/* PlayUISample (0x45e450): the three mission-outcome house voices, else
   the sample on channels 0..5 (mode 0) at gSFXVolume in a mission, 100 in
   the menus. */
void audio_play_ui_sample(Audio *audio, const char *key);

/* Drain the world's sound events, with the view in pixels for panning. */
void audio_update(Audio *audio, World *world, int scroll_x, int scroll_y, int view_width, int view_height);

/* One frame of the sound code: UpdateMusic (0x458e70) then UpdateSpeech
   (0x4589e0), as GameLoop (0x430d9e, 0x430dcf) and the menu frame call them. */
void audio_frame(Audio *audio);

/* UpdateSpeech (0x4589e0) as the differential test rig runs it
   (`instant_speech`): with nothing playing and a ring not empty, the next
   request is taken (DequeueSpeech 0x458710, ring 1 first) and ends at
   once; nothing is played. Returns true with the sample id in `sound`
   when a request was taken. */
bool audio_take_speech_instantly(Audio *audio, int *sound);

/* UpdateSpeech (0x4589e0) called on its own, outside the frame's sound
   step: GameLoop's drain after the mission outcome voice (0x431a37,
   0x431a53, 0x431c38, 0x431c54), the globe right after a region voice
   (0x4149f4) and the busy-wait loops below. Under the rig's instant
   speech it takes the next request at once and logs nothing: the rig's
   hook replaces only the frame's two calls (0x430dcf, 0x430300), so these
   calls run the original's own routine, whose speech then plays out while
   no game time passes. */
void audio_update_speech(Audio *audio);

/* The busy-wait loop `while (gSpeechPlaying_78e16c) UpdateSpeech();` of
   the original (GameLoop 0x431a45, 0x431a61, 0x431c46, 0x431c62; the
   globe 0x414882, 0x414968, 0x414a48, 0x414a12), run for the moment:
   UpdateSpeech is called until the speech has ended or only the mixer can
   move it on (both Miles buffers hold data, or a SOUND.RS sample plays).
   Nothing else of the program runs inside the loop: no frame, no input,
   no music buffer, no timer. Returns true while the speech still plays,
   i.e. while the original would still be spinning; the caller lets the
   mixer play on and calls again. */
bool audio_wait_for_speech(Audio *audio);

/* GameLoop's drain after S_MISSIONWON / S_MISSIONFAILED was queued
   (0x431a37..0x431a6d, 0x431c38..0x431c6e): UpdateSpeech, wait while
   speech plays, UpdateSpeech, wait again. The first pair lets the voice
   that was speaking end and starts the next request, the second plays
   that one out, so the outcome voice is heard before the mission goes on;
   the whole program, world included, stands still meanwhile. */
typedef enum SpeechDrainStage {
    SPEECH_DRAIN_IDLE = 0,
    SPEECH_DRAIN_FIRST_WAIT,    /* 0x431a45 / 0x431c46 */
    SPEECH_DRAIN_SECOND_WAIT    /* 0x431a61 / 0x431c62 */
} SpeechDrainStage;

/* The drain's first UpdateSpeech and as much of the waits as needs no
   playing time. Returns true while the drain still holds the program
   (then call audio_continue_speech_drain after mixing on). */
bool audio_begin_speech_drain(Audio *audio, SpeechDrainStage *stage);

/* The drain where it stopped, for the time mixed since. Returns true
   while it still holds the program. */
bool audio_continue_speech_drain(Audio *audio, SpeechDrainStage *stage);

/* The music directory (gMusicDir_50c010). */
void audio_set_music_directory(Audio *audio, const char *directory);

/* The game state the music reads: in a mission (gGameState 2), a
   campaign game (gGameType 0), the mission running (g_510538). */
void audio_set_game(Audio *audio, bool in_game, bool campaign, bool mission_running);

/* PlayMusic (0x458cd0): open <music directory>/<stem>.aud and fill the
   three buffers; volume 0x40. False when the file is missing. */
bool audio_play_music(Audio *audio, const char *stem);

/* PlayMusicFile (0x459020): refused in a non-campaign mission; then
   PlayMusic and the volume (gCDVolume in a mission, 100 in the menus);
   a failure clears the current track name. */
void audio_play_music_file(Audio *audio, const char *stem);

/* SetMusicVolume (0x458ff0): only while a track is open. */
void audio_set_music_volume(Audio *audio, int volume);

/* Set gCurrentTrack_790568 (the callers copy the name themselves). */
void audio_set_track(Audio *audio, const char *stem);

/* NextMusicTrack (0x469870) with PickMusicTrack (0x4698a0) for gSideId
   `side`: after a campaign track ended, a random other track of the
   house list, drawn with the game's random numbers. The accepted .aud
   files are sorted by name (FindFirstFile's order on the CD and on NTFS).
   When the only track is the current one the original draws forever; the
   port then keeps the track. */
void audio_next_track(Audio *audio, Rng *rng, int side);

/* StopMusic (0x458fb0). */
void audio_stop_music(Audio *audio);

/* Mix `frames` stereo 16-bit frames at 22,050 Hz. */
void audio_mix(Audio *audio, int16_t *out, int frames);

/* FindSampleId (0x4760c0) for a key such as "S_BUILDUP"; 0 (S_LMG) for an unknown key, as in the original. */
int audio_sound_id(const Audio *audio, const char *key);

#endif
