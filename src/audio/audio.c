/* The sound system: engine-spec-v2 area 11 (sample-manager.md, sound-rs.md,
   positional.md, speech.md, music.md). Function comments name the
   original address; the Miles calls are modelled as described in audio.h. */
#include "audio/audio.h"
#include "core/text.h"
#include "data/file_bytes.h"
#include "data/uib.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PAN_CENTRE 0x40
#define MODE_ALWAYS_REPLACE 0
#define MODE_NEVER_REPLACE 1
#define MODE_REPLACE_QUIETER 2
#define AUD_HEADER_BYTES 12
#define AUD_CHUNK_MAGIC 0xdeafu
#define CELL_PIXELS 32

static uint32_t read_u16_le(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }
static uint32_t read_u32_le(const uint8_t *p) { return read_u16_le(p) | (read_u16_le(p + 2) << 16); }

/* ---- the Miles stream model ---- */

/* AIL_init_sample on a streamed sample: both buffers empty. */
static void stream_reset(AudioStream *stream)
{
    stream->loaded[0] = stream->loaded[1] = false;
    stream->buffers[0] = stream->buffers[1] = NULL;
    stream->lengths[0] = stream->lengths[1] = 0;
    stream->next_load = 0;
    stream->playing = 0;
    stream->position = 0;
}

/* AIL_sample_buffer_ready: the buffer to load next once it has played, else -1. */
static int stream_buffer_ready(const AudioStream *stream)
{
    return stream->loaded[stream->next_load] ? -1 : stream->next_load;
}

/* AIL_load_sample_buffer: buffer `n` refers to `length` bytes at `data`;
   nothing is copied (MSS32.DLL stores the pointer), so the caller's later
   writes to that memory are what plays. The memory must stay valid while
   the stream lives (it is part of the Audio record). */
static void stream_load(AudioStream *stream, int n, const uint8_t *data, uint32_t length)
{
    bool idle = !stream->loaded[0] && !stream->loaded[1];
    if (length > STREAM_BUFFER_BYTES) length = STREAM_BUFFER_BYTES;    /* the original hands Miles more (no shipped file) */
    stream->buffers[n] = data;
    stream->lengths[n] = length;
    stream->loaded[n] = true;
    stream->next_load = n ^ 1;
    if (idle) {
        stream->playing = n;
        stream->position = 0;
    }
}

/* AIL_sample_status & 4 for a stream: some loaded buffer still holds a sample. */
static bool stream_playing(const AudioStream *stream)
{
    int other = stream->playing ^ 1;
    bool current = stream->loaded[stream->playing] && stream->position + 1 < stream->lengths[stream->playing];
    bool next = stream->loaded[other] && stream->lengths[other] >= 2;
    return current || next;
}

/* The next 16-bit mono sample of the stream, false when it has none. */
static bool stream_next_sample(AudioStream *stream, int32_t *sample)
{
    for (int tries = 0; tries < 2; tries++) {
        int n = stream->playing;
        if (!stream->loaded[n]) return false;
        if (stream->position + 1 < stream->lengths[n]) {
            *sample = (int16_t)read_u16_le(stream->buffers[n] + stream->position);
            stream->position += 2;
            return true;
        }
        stream->loaded[n] = false;    /* played: AIL_sample_buffer_ready may name it again */
        stream->playing = n ^ 1;
        stream->position = 0;
    }
    return false;
}

/* ---- the sample manager ---- */

int audio_sound_id(const Audio *audio, const char *key)
{
    /* FindSampleId (0x4760c0) answers 0 for an unknown key */
    int id = uib_find_key(&audio->data->samples, key);
    return id < 0 ? 0 : id;
}

/* GetSampleFile (0x476140): the file name of a sample id. */
static const char *sample_file(const Audio *audio, int id)
{
    if (id < 0 || (size_t)id >= audio->data->samples.count) return NULL;
    const char *file = audio->data->samples.entries[id].value;
    return file != NULL ? file : "";
}

/* Whether a channel's Miles sample plays (AIL_sample_status & 4). */
static bool channel_playing(const Audio *audio, int c)
{
    const AudioChannel *channel = &audio->channels[c];
    if (channel->streaming) return stream_playing(&audio->speech_stream);
    return channel->busy;
}

/* AIL_stop_sample / AIL_end_sample / AIL_init_sample: the channel falls
   silent; channel 0's speech stream is dropped with it. */
static void channel_init(Audio *audio, int c)
{
    AudioChannel *channel = &audio->channels[c];
    channel->busy = false;
    channel->pcm = NULL;
    channel->position = 0;
    channel->fraction = 0;
    if (channel->streaming) stream_reset(&audio->speech_stream);
    channel->streaming = false;
}

/* The constructor's channel and cache set-up (0x457db1, 0x457e00). */
static void reset_sample_manager(Audio *audio)
{
    for (int c = 0; c < AUDIO_CHANNELS; c++) {
        channel_init(audio, c);
        audio->channels[c].sound = -1;
        audio->channels[c].slot = -1;
        audio->channels[c].pan = PAN_CENTRE;
        audio->channels[c].volume = 0x40;
    }
    for (int k = 0; k < SAMPLE_CACHE_SLOTS; k++) {
        pcm_free(&audio->slots[k].pcm);
        audio->slots[k].id = -1;
        audio->slots[k].last_used = 0;
    }
}

void audio_shutdown_for_movie(Audio *audio)
{
    /* ShutdownSound 0x4583b0 after StopMusic and StopAllChannels (0x475b08..0x475b18) */
    audio_stop_music(audio);
    reset_sample_manager(audio);
    audio->music.allocated = false;
}

void audio_restart_after_movie(Audio *audio)
{
    /* InitSound 0x458370 (0x475c44): a new sample manager; the speech
       globals are not part of it and keep their values */
    reset_sample_manager(audio);
}

bool audio_init(Audio *audio, const GameData *data, const char *data_directory, int local_house)
{
    memset(audio, 0, sizeof *audio);
    audio->data = data;
    snprintf(audio->directory, sizeof audio->directory, "%s", data_directory);
    audio->sfx_volume = 100;     /* .data start values (0x4e0150) */
    audio->music_volume = 100;
    audio->enabled = true;
    audio->local_house = local_house;
    audio->map_width = 64;
    audio->campaign = true;
    file_path_join(audio->music_directory, sizeof audio->music_directory, data_directory, "music");
    reset_sample_manager(audio);
    char games_fx[1200], path[1200];
    file_path_join(games_fx, sizeof games_fx, data_directory, "GAMESFX");
    audio->effects_loaded = file_find_nocase(games_fx, "sound.rs", path, sizeof path) && sound_rs_load(path, &audio->effects);
    return audio->effects_loaded;
}

void audio_free(Audio *audio)
{
    for (int k = 0; k < SAMPLE_CACHE_SLOTS; k++) pcm_free(&audio->slots[k].pcm);
    free(audio->music.file);
    if (audio->effects_loaded) sound_rs_free(&audio->effects);
    memset(audio, 0, sizeof *audio);
}

/* 0x457eb0 LoadSampleCache: the SOUND.RS entry of `id` into slot `slot`. */
static bool load_sample_cache(Audio *audio, int id, int slot)
{
    if (slot < 0 || slot >= SAMPLE_CACHE_SLOTS) return false;
    if (!audio->effects_loaded) return false;    /* the original stops the program ('Could not find sound.rs') */
    const char *file = sample_file(audio, id);
    int entry = file != NULL ? sound_rs_find(&audio->effects, file) : -1;
    if (entry < 0) return false;
    if (audio->effects.entries[entry].size >= SAMPLE_SLOT_BYTES) return false;    /* 'Sample %s size %d > %d' ends the program */
    SampleSlot *target = &audio->slots[slot];
    pcm_free(&target->pcm);
    sound_rs_decode(&audio->effects, entry, &target->pcm);    /* Miles parses the WAV; a bad one stays silent */
    target->id = id;
    target->last_used = audio->tick;
    return true;
}

/* 0x457fa0 CacheSample: the slot holding `id`, else (mode 0) a free slot,
   else the least recently used one not touched this tick. */
static int cache_sample(Audio *audio, int id, int mode)
{
    for (int k = 0; k < SAMPLE_CACHE_SLOTS; k++) {
        if ((uint32_t)id == (uint32_t)audio->slots[k].id) return k;
    }
    if (mode == 1) return -1;
    for (int k = 0; k < SAMPLE_CACHE_SLOTS; k++) {
        if (audio->slots[k].id < 0) return load_sample_cache(audio, id, k) ? k : -1;
    }
    /* 0x457fe8: the slots of playing channels count as used now; a playing
       channel with a slot out of 0..15 gives up (faithful, 0x458001) */
    for (int c = 0; c < AUDIO_CHANNELS; c++) {
        if (!channel_playing(audio, c)) continue;
        int slot = audio->channels[c].slot;
        if (slot < 0 || slot >= SAMPLE_CACHE_SLOTS) return -1;
        audio->slots[slot].last_used = audio->tick;
    }
    uint32_t oldest = audio->tick;
    int best = -1;
    for (int k = 0; k < SAMPLE_CACHE_SLOTS; k++) {
        if (audio->slots[k].last_used < oldest) {
            oldest = audio->slots[k].last_used;
            best = k;
        }
    }
    if (best < 0) return -1;
    return load_sample_cache(audio, id, best) ? best : -1;
}

/* 0x458090 PlaySampleOnChannel (loop count 1 from every caller). */
static void play_sample_on_channel(Audio *audio, int c, int id, int pan, int volume)
{
    if (!audio->enabled) return;
    channel_init(audio, c);
    int slot = cache_sample(audio, id, 0);
    if (slot < 0 || slot >= SAMPLE_CACHE_SLOTS) return;
    if (c >= AUDIO_CHANNELS) return;
    AudioChannel *channel = &audio->channels[c];
    channel->sound = id;
    channel->slot = slot;
    /* SetChannelParams 0x458250: position 0, pan, volume; the rate 22050
       is only stored, Miles plays the WAV at its own rate */
    channel->pan = pan;
    channel->volume = volume;
    channel->pcm = &audio->slots[slot].pcm;
    channel->position = 0;
    channel->fraction = 0;
    channel->busy = channel->pcm->frame_count > 0;
}

int audio_play_sample(Audio *audio, int sound, int pan, int volume, int first_channel, int last_channel, int mode)
{
    if (!audio->enabled) return -1;
    uint32_t first = (uint32_t)first_channel;
    uint32_t last = (uint32_t)last_channel;
    if (last < first) last = first;
    if (first >= AUDIO_CHANNELS || last >= AUDIO_CHANNELS) return -1;
    uint8_t quietest_volume = 0xff;
    int quietest = -1;
    for (uint32_t c = first; c <= last; c++) {
        if (!channel_playing(audio, (int)c)) {
            play_sample_on_channel(audio, (int)c, sound, pan, volume);    /* 0x458221: a free channel */
            return (int)c;
        }
        int channel_volume = audio->channels[c].volume;    /* AIL_sample_volume */
        if (channel_volume < (int)quietest_volume) {
            quietest_volume = (uint8_t)channel_volume;
            quietest = (int)c;
        }
    }
    if (mode == MODE_NEVER_REPLACE) return -1;
    if (quietest < 0) return -1;
    if ((uint32_t)quietest_volume >= (uint32_t)volume && mode != MODE_ALWAYS_REPLACE) return -1;
    play_sample_on_channel(audio, quietest, sound, pan, volume);
    return quietest;
}

bool audio_sample_playing(const Audio *audio, int sound)
{
    if (!audio->enabled) return false;
    for (int c = 0; c < AUDIO_CHANNELS; c++) {
        if (channel_playing(audio, c) && (uint32_t)sound == (uint32_t)audio->channels[c].sound) return true;
    }
    return false;
}

void audio_play_effect_at(Audio *audio, int sound, int cell_x, int cell_y)
{
    /* 0x458460: pan only outside the view, volume 50 inside it, the map
       width scaling both distances (faithful: the height is never read) */
    if (!audio->enabled || sound < 0) return;
    uint32_t half_width = (uint32_t)audio->view_half_width;
    uint32_t half_height = (uint32_t)audio->view_half_height;
    uint32_t x = (uint32_t)cell_x & 0xff;
    uint32_t map_width = (uint32_t)audio->map_width;
    if (map_width == 0) return;    /* the original divides by zero; no map has width 0 */
    uint32_t cx = (uint32_t)audio->view_centre_x;
    uint32_t cy = (uint32_t)audio->view_centre_y;
    uint32_t dx = (uint32_t)abs((int)(cx - x));
    uint32_t dy = (uint32_t)abs((int)(cy - ((uint32_t)cell_y & 0xff)));
    uint32_t pan = PAN_CENTRE;
    if (dx > half_width) {
        pan = PAN_CENTRE - dx * 64 / map_width;
        if (pan < 0x10) pan = 0x10;
        if (x > cx) pan = 0x80 - pan;
    }
    uint32_t volume = 0x32;
    uint32_t distance = dx > dy ? dx : dy;
    if (dx > half_width || dy > half_height) {
        if (distance >= map_width) {
            volume = 5;
        } else {
            volume = 0x23 - distance * 35 / map_width;
            if (volume < 5) volume = 5;
        }
    }
    volume = volume * (uint32_t)audio->sfx_volume / 100;
    audio_play_sample(audio, sound, (int)pan, (int)volume, 1, 5, MODE_REPLACE_QUIETER);
}

/* ---- the speech rings ---- */

/* 0x4585e0: a ring is empty when its read and write indexes meet. */
static bool queue_empty(const VoiceQueue *queue)
{
    return queue->head == queue->tail;
}

/* 0x458620 */
static bool all_queues_empty(const Audio *audio)
{
    return queue_empty(&audio->queues[0]) && queue_empty(&audio->queues[1]);
}

int audio_queue_length(const VoiceQueue *queue)
{
    return (queue->head - queue->tail + VOICE_QUEUE_SLOTS) % VOICE_QUEUE_SLOTS;
}

bool audio_speech_pending(const Audio *audio)
{
    return audio->speech_playing || !all_queues_empty(audio);
}

void audio_reset_voice_queues(Audio *audio)
{
    for (int q = 0; q < 2; q++) audio->queues[q].head = audio->queues[q].tail = 0;    /* 0x4585c0 */
    audio->speech_half = 0;
    audio->speech_playing = false;
}

/* 0x458640: the id already waits in ring `queue`. */
static bool queued_in_ring(const VoiceQueue *queue, int sound)
{
    for (int i = queue->tail; i != queue->head; i = (i + 1) % VOICE_QUEUE_SLOTS) {
        if (queue->sounds[i] == sound) return true;
    }
    return false;
}

/* 0x4586b0: appends unless the ring is full (four entries). */
static void enqueue(VoiceQueue *queue, int sound)
{
    int next = (queue->head + 1) % VOICE_QUEUE_SLOTS;
    if (next == queue->tail) return;
    queue->sounds[queue->head] = sound;
    queue->head = next;
}

/* 0x458710: ring 1 before ring 0. */
static bool dequeue(Audio *audio, int *sound)
{
    for (int q = 1; q >= 0; q--) {
        VoiceQueue *queue = &audio->queues[q];
        if (queue_empty(queue)) continue;
        *sound = queue->sounds[queue->tail];
        queue->tail = (queue->tail + 1) % VOICE_QUEUE_SLOTS;
        return true;
    }
    return false;
}

void audio_queue_voice(Audio *audio, int sound, bool urgent, int repeat_delay, int priority)
{
    if (!audio->enabled) return;
    if (priority < 0 || priority >= 2) return;    /* 'Error with SFX priority %d' ends the program */
    if (repeat_delay != 0) {
        /* 0x45879a: lastPlayed_8 of the sample entry */
        if (sound < 0 || sound >= SOUND_TABLE_SIZE) return;
        uint32_t *stamp = &audio->last_requested[sound];
        if (*stamp != 0 && (uint32_t)repeat_delay + *stamp > audio->tick) return;
        *stamp = audio->tick;
    }
    VoiceQueue *queue = &audio->queues[priority];
    /* AIL_sample_status of channel 0 (0x4587bc, 0x458809); never playing
       under the rig's instant speech */
    bool channel_zero_playing = !audio->instant_speech && channel_playing(audio, 0);
    if (!urgent) {
        /* 0x4587a5: only into empty rings; S_MONEYTICK neither cuts into
           channel 0 nor queues behind it */
        if (!all_queues_empty(audio)) return;
        if (channel_zero_playing) {
            int money_tick = audio_sound_id(audio, "S_MONEYTICK");
            if (sound == money_tick || audio->channels[0].sound == money_tick) return;
        }
        enqueue(queue, sound);
        return;
    }
    /* 0x458800 */
    if (channel_zero_playing && audio->channels[0].sound == sound) return;
    if (queued_in_ring(queue, sound)) return;
    enqueue(queue, sound);
}

void audio_house_voice(Audio *audio, const char *key, bool urgent, int repeat_delay, int priority)
{
    static const char PREFIX[3] = {'S', 'H', 'O'};    /* house 0 / 1 / 2 (0x458840) */
    if (audio->local_house < 0 || audio->local_house >= 3) return;
    char full[64];
    snprintf(full, sizeof full, "%c_%s", PREFIX[audio->local_house], key);
    audio_queue_voice(audio, audio_sound_id(audio, full), urgent, repeat_delay, priority);
}

/* 0x4588e0 FillSpeechBuffer: AUD chunks into half `speech_half`; stops at
   exactly 0x8000 bytes or the end of the data; a bad magic ends it. */
static uint32_t fill_speech_buffer(Audio *audio)
{
    const size_t file_capacity = sizeof audio->speech_file;
    size_t out = (size_t)audio->speech_half * STREAM_BUFFER_BYTES;
    uint32_t total = 0;
    for (;;) {
        if (audio->speech_read_position >= audio->speech_file_length) return total;
        size_t header = audio->speech_read_position;
        audio->speech_read_position += 8;
        if (header + 8 > file_capacity) return total;    /* past the 64 KB buffer */
        const uint8_t *chunk = audio->speech_file + header;
        if (read_u32_le(chunk + 4) != AUD_CHUNK_MAGIC) return total;
        uint32_t in_length = read_u16_le(chunk);
        uint32_t out_length = read_u16_le(chunk + 2);
        size_t data = header + 8;
        /* a chunk crossing the half is written past it in the original;
           the copy stops at the end of the 64 KB block here */
        size_t room = out < sizeof audio->speech_pcm ? sizeof audio->speech_pcm - out : 0;
        if (in_length == out_length) {
            size_t length = out_length;
            if (data + length > file_capacity) length = data < file_capacity ? file_capacity - data : 0;
            if (length > room) length = room;
            memcpy(audio->speech_pcm + out, audio->speech_file + data, length);
        } else if (out_length <= room) {
            ima_decode_bytes(&audio->speech_ima, audio->speech_file + (data < file_capacity ? data : file_capacity),
                             data < file_capacity ? file_capacity - data : 0, out_length, audio->speech_pcm + out);
        }
        audio->speech_read_position += in_length;
        out += out_length;
        total += out_length;
        if (total == STREAM_BUFFER_BYTES) return total;
    }
}

/* Open the AUD of a speech sample: "GameSFX\<file>.WAV" with the three
   characters after the first '.' replaced by AUD (0x458a3d). */
static bool open_speech_file(Audio *audio, int id, FileBytes *file)
{
    const char *stem = sample_file(audio, id);
    if (stem == NULL) return false;
    char name[300];
    snprintf(name, sizeof name, "%s.WAV", stem);
    char *dot = strchr(name, '.');
    dot[1] = 'A';
    dot[2] = 'U';
    dot[3] = 'D';
    char directory[1200], path[1200];
    file_path_join(directory, sizeof directory, audio->directory, "GameSFX");
    return file_find_nocase(directory, name, path, sizeof path) && file_bytes_read(path, file);
}

/* 0x4589e0 UpdateSpeech. */
static void update_speech(Audio *audio)
{
    if (!audio->enabled) return;
    AudioChannel *channel = &audio->channels[0];
    int volume = audio->in_game ? audio->sfx_volume : 100;
    int id;
    if (!all_queues_empty(audio) && !audio->speech_playing && dequeue(audio, &id)) {
        channel_init(audio, 0);
        FileBytes file;
        bool found = open_speech_file(audio, id, &file);
        audio->speech_from_cache = false;
        audio->speech_playing = true;
        if (!found) {
            /* no AUD: the SOUND.RS sample on channel 0, replacing what plays there */
            audio_play_sample(audio, id, PAN_CENTRE, volume, 0, 0, MODE_ALWAYS_REPLACE);
            audio->speech_from_cache = true;
        } else {
            /* 0x458acd: one read of at most 64 KB (faithful: longer files are cut) */
            size_t length = file.size < SPEECH_FILE_BYTES ? file.size : SPEECH_FILE_BYTES;
            memcpy(audio->speech_file, file.bytes, length);
            file_bytes_free(&file);
            audio->speech_file_length = (uint32_t)length;
            audio->speech_read_position = AUD_HEADER_BYTES;
            channel->sound = id;
            channel->streaming = true;
            stream_reset(&audio->speech_stream);
            channel->volume = volume;
            audio->speech_ima.predictor = 0;    /* InitIma 0x4ac540 */
            audio->speech_ima.step_index = 0;
        }
    }
    /* 0x458b58 */
    if (!audio->speech_playing) return;
    if (audio->speech_from_cache) {
        if (!channel_playing(audio, 0)) audio->speech_playing = false;
        return;
    }
    int n = channel->streaming ? stream_buffer_ready(&audio->speech_stream) : -1;
    if (n != -1) {
        uint32_t length = fill_speech_buffer(audio);
        size_t offset = (size_t)audio->speech_half * STREAM_BUFFER_BYTES;
        stream_load(&audio->speech_stream, n, audio->speech_pcm + offset, length);
        audio->speech_half = (audio->speech_half - 1) & 1;
    }
    if (!channel_playing(audio, 0)) audio->speech_playing = false;
}

/* The S_ / H_ / O_ key of a message for the local house. */
static const char *message_key(GameMessage message)
{
    switch (message) {
    case MESSAGE_BUILD_READY: return "BUILDREADY";
    case MESSAGE_UNIT_READY: return "UNITREADY";
    case MESSAGE_BUILDING: return "BUILDING";
    case MESSAGE_TRAINING: return "TRAINING";
    case MESSAGE_ON_HOLD: return "ONHOLD";
    case MESSAGE_CANCELLED: return "CANCELLED";
    case MESSAGE_LOW_MONEY: return "LOWMONEY";
    case MESSAGE_LOW_POWER: return "LOWPOWER";
    case MESSAGE_SILOS_NEEDED: return "SILOSNEEDED";
    case MESSAGE_NEW_OPTIONS: return "NEWOPTIONS";
    case MESSAGE_DEATH_READY: return "DEATHREADY";
    case MESSAGE_DEATH_PREPPING: return "DEATHPREPPING";
    case MESSAGE_CANT_BUILD: return "CANTBUILD";
    case MESSAGE_FRIGATE_IN: return "FRIGATEIN1";
    case MESSAGE_REINFORCE: return "REINFORCE";
    case MESSAGE_PORT_ORDER: return "PORTORDER";
    case MESSAGE_SELL: return "SELL";
    case MESSAGE_GUARDING: return "GUARDING";
    case MESSAGE_RETREAT: return "RETREAT";
    case MESSAGE_PRIMARY: return "PRIMARY";
    case MESSAGE_BUILD_UPGRADE: return "BUILDUPGRADE";
    case MESSAGE_DEATH_LAUNCHED: return "DEATHLAUNCHED";
    case MESSAGE_WORM_ATTACK: return "WORMATTACK";
    case MESSAGE_CANT_DEPLOY: return "CANTDEPLOY";
    case MESSAGE_LOW_MONEY_AT_ONCE: return "LOWMONEY";
    case MESSAGE_MISSION_WON: return "MISSIONWON";        /* 0x45e55d: urgent */
    case MESSAGE_MISSION_FAILED: return "MISSIONFAILED";  /* 0x45e4fe: urgent */
    case MESSAGE_REPAIR_UNIT: return "REPAIRUNIT";
    case MESSAGE_UNIT_REPAIRED: return "UNITREPAIRED";
    case MESSAGE_BUILDING_LOST: return "BUILDINGLOST";
    case MESSAGE_CAPTURE: return "CAPTURE";
    case MESSAGE_UNIT_LOST: return "UNITLOST";
    case MESSAGE_UNDER_ATTACK: return "UNDERATTACK";
    case MESSAGE_HARVESTER_ATTACKED: return "HARVATTACK";
    default: return NULL;
    }
}

void audio_announce(Audio *audio, GameMessage message)
{
    /* the power transition effects go through the speech queue as
       non-urgent entries (0x4328c0 -> 0x458760(id, 0, 0, 0)) */
    const char *effect = message == MESSAGE_POWER_DOWN ? "S_POWERDOWN"
                       : message == MESSAGE_POWER_UP ? "S_POWERUP"
                       : message == MESSAGE_RADAR_ONLINE ? "S_RADARONLINE" : NULL;
    if (effect != NULL) {
        audio_queue_voice(audio, audio_sound_id(audio, effect), false, 0, 0);
        return;
    }
    const char *key = message_key(message);
    if (key == NULL) return;
    bool urgent = true;
    int repeat_delay = 0, priority = 0;
    switch (message) {
    case MESSAGE_LOW_POWER: case MESSAGE_SILOS_NEEDED: case MESSAGE_LOW_MONEY: repeat_delay = 2000; break;
    case MESSAGE_UNDER_ATTACK: case MESSAGE_HARVESTER_ATTACKED: repeat_delay = 300; break;
    case MESSAGE_REINFORCE: priority = 1; break;
    case MESSAGE_BUILDING: case MESSAGE_TRAINING: case MESSAGE_ON_HOLD: case MESSAGE_CANCELLED: case MESSAGE_SELL:
    case MESSAGE_REPAIR_UNIT: case MESSAGE_UNIT_REPAIRED: case MESSAGE_CANT_BUILD: case MESSAGE_PORT_ORDER:
    case MESSAGE_BUILD_UPGRADE: case MESSAGE_PRIMARY: case MESSAGE_GUARDING: case MESSAGE_RETREAT:    /* 0x42d670, 0x42c337 */
        urgent = false;
        break;
    default: break;
    }
    audio_house_voice(audio, key, urgent, repeat_delay, priority);
}

void audio_unit_response(Audio *audio, const World *world, const uint16_t *units, int count, bool confirm)
{
    /* 0x4874a0: the side's unit list in order, the largest rank +0xa4
       (unsigned) winning with >=, so the later of equals speaks */
    uint32_t house = (uint32_t)audio->local_house;
    if (house >= 3) return;    /* 'house >= 3' ends the program */
    const Side *side = &world->sides[world->local_side];
    int best = -1;
    uint32_t best_rank = 0;
    for (uint16_t index = side_first(side, OBJECT_UNIT); index != NO_OBJECT; index = side_object_const(side, index)->next) {
        bool selected = false;
        for (int i = 0; i < count && !selected; i++) selected = units[i] == index;
        if (!selected) continue;
        int type = side_object_const(side, index)->as.unit.template_index;
        uint32_t rank = (uint32_t)world->data->templates.units[type].voice_set;
        if (rank >= best_rank) {
            best = type;
            best_rank = rank;
        }
    }
    if (best < 0) return;
    const UnitTemplate *template = &world->data->templates.units[best];
    uint32_t variant = world->ticks % 3;
    int index = (int)(house * 3 + variant);
    int sound = confirm ? template->confirm_voice[index] : template->selection_voice[index];
    audio_queue_voice(audio, sound, false, 0, 0);
}

void audio_play_ui_sample(Audio *audio, const char *key)
{
    if (!audio->enabled) return;
    if (strcmp(key, "S_MISSIONABORT") == 0) { audio_house_voice(audio, "MISSIONABORT", true, 0, 0); return; }
    if (strcmp(key, "S_MISSIONFAILED") == 0) { audio_house_voice(audio, "MISSIONFAILED", true, 0, 0); return; }
    if (strcmp(key, "S_MISSIONWON") == 0) { audio_house_voice(audio, "MISSIONWON", true, 0, 0); return; }
    int volume = audio->in_game ? audio->sfx_volume : 100;    /* 0x45e599 */
    audio_play_sample(audio, audio_sound_id(audio, key), PAN_CENTRE, volume, 0, 5, MODE_ALWAYS_REPLACE);
}

void audio_update(Audio *audio, World *world, int scroll_x, int scroll_y, int view_width, int view_height)
{
    audio->tick = world->ticks;
    audio->map_width = world->map.width;
    /* 0x458460: the view centre in cells, signed divisions */
    audio->view_half_width = (view_width / 2) / CELL_PIXELS;
    audio->view_half_height = (view_height / 2) / CELL_PIXELS;
    audio->view_centre_x = scroll_x / CELL_PIXELS + audio->view_half_width;
    audio->view_centre_y = scroll_y / CELL_PIXELS + audio->view_half_height;
    SoundEvent event;
    while (sound_events_pop(&world->sounds, &event)) {
        bool on_screen = abs(event.x - audio->view_centre_x) <= audio->view_half_width &&
                         abs(event.y - audio->view_centre_y) <= audio->view_half_height;
        switch (event.kind) {
        case SOUND_EFFECT_AT_TILE: audio_play_effect_at(audio, event.sound, event.x, event.y); break;
        case SOUND_EFFECT_IF_SEEN:
            if (on_screen && !audio_sample_playing(audio, event.sound)) audio_play_effect_at(audio, event.sound, event.x, event.y);
            break;
        case SOUND_VOICE_IF_SEEN:
            if (on_screen) audio_queue_voice(audio, event.sound, event.unique != 0, event.interval, event.priority);
            break;
        case SOUND_VOICE: audio_queue_voice(audio, event.sound, event.unique != 0, event.interval, event.priority); break;
        default: audio_queue_voice(audio, event.sound, false, 0, 0); break;
        }
    }
}

/* ---- the music ---- */

/* ResFread on the open track: up to `size` bytes, the count read. */
static uint32_t music_read(MusicPlayer *music, uint8_t *destination, uint32_t size)
{
    size_t left = music->file_size > music->cursor ? music->file_size - music->cursor : 0;
    uint32_t count = left < size ? (uint32_t)left : size;
    memcpy(destination, music->file + music->cursor, count);
    music->cursor += count;
    return count;
}

/* 0x458c00 FillMusicBuffer: the buffer cleared, then chunks until exactly
   0x8000 bytes or the end of the file; a bad magic ends it. */
static uint32_t fill_music_buffer(MusicPlayer *music, int part)
{
    size_t out = (size_t)part * STREAM_BUFFER_BYTES;
    memset(music->buffers + out, 0, STREAM_BUFFER_BYTES);
    uint32_t total = 0;
    for (;;) {
        if (music_read(music, music->chunk, 8) == 0) return total;
        if (read_u32_le(music->chunk + 4) != AUD_CHUNK_MAGIC) return total;
        uint32_t in_length = read_u16_le(music->chunk);
        uint32_t out_length = read_u16_le(music->chunk + 2);
        /* a chunk crossing the buffer runs into the next one (the three are
           one block); the copy stops at the end of the block */
        size_t room = out < sizeof music->buffers ? sizeof music->buffers - out : 0;
        if (in_length == out_length) {
            uint32_t count = music_read(music, music->scratch, out_length);
            memcpy(music->buffers + out, music->scratch, count < room ? count : room);
        } else {
            uint32_t count = music_read(music, music->scratch, in_length);
            /* the chunk buffer is 0x2000 bytes; the original overruns it for longer chunks */
            memcpy(music->chunk, music->scratch, count < MUSIC_CHUNK_BYTES ? count : MUSIC_CHUNK_BYTES);
            if (out_length <= room) ima_decode_bytes(&music->ima, music->chunk, MUSIC_CHUNK_BYTES, out_length, music->buffers + out);
        }
        total += out_length;
        out += out_length;
        if (total == STREAM_BUFFER_BYTES) return total;
    }
}

bool audio_play_music(Audio *audio, const char *stem)
{
    MusicPlayer *music = &audio->music;
    if (!audio->enabled) return false;
    char name[64], path[1200];
    snprintf(name, sizeof name, "%s.aud", stem);
    FileBytes file;
    if (audio->music_directory[0] == 0 || !file_find_nocase(audio->music_directory, name, path, sizeof path) ||
        !file_bytes_read(path, &file)) {
        return false;
    }
    music->allocated = true;
    stream_reset(&music->stream);    /* AIL_init_sample, position 0, pan 0x40 */
    music->volume = 0x40;
    free(music->file);               /* the open track is closed */
    music->file = file.bytes;
    music->file_size = file.size;
    music->cursor = 0;
    music->part = 0;
    music_read(music, music->buffers, AUD_HEADER_BYTES);    /* the header is skipped, never read */
    music->ima.predictor = 0;        /* InitIma 0x4ac540 */
    music->ima.step_index = 0;
    for (int part = 0; part < MUSIC_BUFFERS; part++) music->lengths[part] = fill_music_buffer(music, part);
    return true;
}

void audio_set_music_volume(Audio *audio, int volume)
{
    if (!audio->enabled || audio->music.file == NULL) return;
    audio->music.volume = volume;
}

void audio_play_music_file(Audio *audio, const char *stem)
{
    /* 0x459020: no music in a skirmish or network mission (faithful);
       the CD gate of the retail game has no counterpart here */
    if (audio->in_game && !audio->campaign) return;
    if (audio_play_music(audio, stem)) {
        audio_set_music_volume(audio, audio->in_game ? audio->music_volume : 100);
        return;
    }
    audio->music_stem[0] = 0;
}

void audio_set_track(Audio *audio, const char *stem)
{
    snprintf(audio->music_stem, sizeof audio->music_stem, "%s", stem != NULL ? stem : "");
}

void audio_set_music_directory(Audio *audio, const char *directory)
{
    snprintf(audio->music_directory, sizeof audio->music_directory, "%s", directory != NULL ? directory : "");
}

void audio_set_game(Audio *audio, bool in_game, bool campaign, bool mission_running)
{
    audio->in_game = in_game;
    audio->campaign = campaign;
    audio->mission_running = mission_running;
}

void audio_stop_music(Audio *audio)
{
    MusicPlayer *music = &audio->music;
    if (!audio->enabled || music->file == NULL) return;
    free(music->file);
    music->file = NULL;
    stream_reset(&music->stream);
}

/* 0x458e70 UpdateMusic: hand the next buffer to Miles (always its full
   0x8000 bytes, faithful: a short last buffer adds its zero padding) and
   refill it; at the end of the file the track starts over, and in a
   running campaign mission the end raises gTrackEnded. */
static void update_music(Audio *audio)
{
    MusicPlayer *music = &audio->music;
    if (!audio->enabled || !music->allocated || music->file == NULL) return;
    int n = stream_buffer_ready(&music->stream);
    if (n == -1) return;
    size_t offset = (size_t)music->part * STREAM_BUFFER_BYTES;
    stream_load(&music->stream, n, music->buffers + offset, STREAM_BUFFER_BYTES);
    music->lengths[music->part] = fill_music_buffer(music, music->part);
    if (music->lengths[music->part] == 0) {
        music->cursor = AUD_HEADER_BYTES;    /* ResFseek(f, 12, SEEK_SET) */
        music->lengths[music->part] = fill_music_buffer(music, music->part);
        if (audio->in_game && audio->campaign && audio->mission_running) audio->music_track_ended = true;
    }
    music->part = (music->part + 1) % MUSIC_BUFFERS;
}

void audio_frame(Audio *audio)
{
    update_music(audio);
    update_speech(audio);
}

bool audio_take_speech_instantly(Audio *audio, int *sound)
{
    if (!audio->enabled || audio->speech_playing || all_queues_empty(audio)) return false;
    return dequeue(audio, sound);
}

void audio_update_speech(Audio *audio)
{
    if (audio->instant_speech) {
        int taken;
        (void)audio_take_speech_instantly(audio, &taken);
        return;
    }
    update_speech(audio);
}

/* Another UpdateSpeech call would hand Miles the next speech buffer: the
   stream plays and AIL_sample_buffer_ready names a free buffer. */
static bool speech_buffer_free(const Audio *audio)
{
    return !audio->speech_from_cache && audio->channels[0].streaming &&
           stream_buffer_ready(&audio->speech_stream) != -1;
}

bool audio_wait_for_speech(Audio *audio)
{
    /* the original calls UpdateSpeech thousands of times a millisecond, so
       it fills every free buffer at once; once both are loaded more calls
       change nothing until the mixer has played one */
    while (audio->speech_playing) {
        audio_update_speech(audio);
        if (audio->speech_playing && !speech_buffer_free(audio)) return true;
    }
    return false;
}

bool audio_begin_speech_drain(Audio *audio, SpeechDrainStage *stage)
{
    audio_update_speech(audio);    /* 0x431a37 / 0x431c38 */
    *stage = SPEECH_DRAIN_FIRST_WAIT;
    return audio_continue_speech_drain(audio, stage);
}

bool audio_continue_speech_drain(Audio *audio, SpeechDrainStage *stage)
{
    if (*stage == SPEECH_DRAIN_FIRST_WAIT) {
        if (audio_wait_for_speech(audio)) return true;
        audio_update_speech(audio);    /* 0x431a53 / 0x431c54: the next request starts */
        *stage = SPEECH_DRAIN_SECOND_WAIT;
    }
    if (*stage == SPEECH_DRAIN_SECOND_WAIT) {
        if (audio_wait_for_speech(audio)) return true;
        *stage = SPEECH_DRAIN_IDLE;
    }
    return false;
}

/* TrackForHouse (0x469b10, names compared ignoring case): the house's own
   tracks for gSideId 0 / 1 / 2, plus the shared ones for every side. */
static bool track_for_house(const char *name, int side)
{
    static const char *const SHARED[] = {"arakatak.aud", "fightpwr.aud", "fremen.aud", "landsand.aud", "robotix.aud",
                                         "spicesct.aud", "undercon.aud", "waitgame.aud", "soldappr.aud", "plotting.aud",
                                         "ambush.aud"};
    if (side == 0 && text_compare_nocase(name, "atregain.aud") == 0) return true;
    if (side == 1 && (text_compare_nocase(name, "hark_bat.aud") == 0 || text_compare_nocase(name, "risehark.aud") == 0)) return true;
    if (side == 2 && text_compare_nocase(name, "entordos.aud") == 0) return true;
    for (size_t i = 0; i < sizeof SHARED / sizeof SHARED[0]; i++) {
        if (text_compare_nocase(name, SHARED[i]) == 0) return true;
    }
    return false;
}

#define MUSIC_LIST_ENTRIES 50           /* bounded here; the original's 15-byte rows have no bound */
#define MUSIC_NAME_SIZE 16

typedef struct TrackList {
    char names[MUSIC_LIST_ENTRIES][MUSIC_NAME_SIZE];
    int count;
    int side;
} TrackList;

static bool collect_track(const char *name, void *context)
{
    TrackList *list = context;
    if (strlen(name) >= MUSIC_NAME_SIZE || !track_for_house(name, list->side)) return true;
    snprintf(list->names[list->count], MUSIC_NAME_SIZE, "%s", name);
    list->count++;
    return list->count < MUSIC_LIST_ENTRIES;
}

static int compare_names(const void *a, const void *b)
{
    return text_compare_nocase((const char *)a, (const char *)b);
}

/* _strnicmp(candidate, current, strlen(current)) == 0 (0x469a52). */
static bool starts_with_current(const char *candidate, const char *current)
{
    size_t length = strlen(current);
    for (size_t i = 0; i < length; i++) {
        if (tolower((unsigned char)candidate[i]) != tolower((unsigned char)current[i])) return false;
    }
    return true;
}

void audio_next_track(Audio *audio, Rng *rng, int side)
{
    if (!audio->music_track_ended) return;
    audio->music_track_ended = false;
    static TrackList list;
    list.count = 0;
    list.side = side;
    if (audio->music_directory[0] == 0 || !file_list_directory(audio->music_directory, ".aud", collect_track, &list)) return;
    if (list.count == 0) return;    /* "No music tracks found" */
    qsort(list.names, (size_t)list.count, sizeof list.names[0], compare_names);
    bool any_other = false;
    for (int i = 0; i < list.count; i++) any_other |= !starts_with_current(list.names[i], audio->music_stem);
    if (!any_other) return;         /* the original would draw forever here */
    const char *pick;
    do {
        pick = list.names[(uint32_t)rng_next(rng) % (uint32_t)list.count];
    } while (starts_with_current(pick, audio->music_stem));
    /* 0x469abe: the name without ".aud" becomes the current track */
    char stem[MUSIC_NAME_SIZE];
    snprintf(stem, sizeof stem, "%.*s", (int)strlen(pick) - 4, pick);
    audio_set_track(audio, stem);
    audio_play_music_file(audio, stem);
}

/* ---- the mixer (port only: Miles mixes in the original) ---- */

static int16_t clamp_sample(int32_t value)
{
    return (int16_t)(value > 32767 ? 32767 : value < -32768 ? -32768 : value);
}

/* Add one sample at volume 0..100 (127 is Miles's full scale) and pan 0..0x7f. */
static void mix_sample(int16_t *frame, int32_t sample, int volume, int pan)
{
    int left_gain = volume * (0x7f - pan) * 2 / 0x7f;
    int right_gain = volume * pan * 2 / 0x7f;
    frame[0] = clamp_sample(frame[0] + sample * left_gain / 254);
    frame[1] = clamp_sample(frame[1] + sample * right_gain / 254);
}

void audio_mix(Audio *audio, int16_t *out, int frames)
{
    memset(out, 0, sizeof(int16_t) * 2 * (size_t)frames);
    if (!audio->enabled) return;
    for (int c = 0; c < AUDIO_CHANNELS; c++) {
        AudioChannel *channel = &audio->channels[c];
        if (channel->streaming) {
            for (int f = 0; f < frames; f++) {
                int32_t sample;
                if (!stream_next_sample(&audio->speech_stream, &sample)) break;
                mix_sample(out + f * 2, sample, channel->volume, PAN_CENTRE);
            }
            continue;
        }
        if (!channel->busy || channel->pcm == NULL) continue;
        const PcmSound *sound = channel->pcm;
        uint32_t step = (uint32_t)(((uint64_t)(uint32_t)sound->sample_rate << 16) / AUDIO_RATE);
        for (int f = 0; f < frames; f++) {
            if (channel->position >= sound->frame_count) {
                channel->busy = false;
                break;
            }
            int32_t sample = sound->samples[channel->position * (size_t)sound->channels];
            channel->fraction += step;
            channel->position += channel->fraction >> 16;
            channel->fraction &= 0xffff;
            mix_sample(out + f * 2, sample, channel->volume, channel->pan);
        }
        if (channel->position >= sound->frame_count) channel->busy = false;
    }
    if (audio->music.allocated) {
        for (int f = 0; f < frames; f++) {
            int32_t sample;
            if (!stream_next_sample(&audio->music.stream, &sample)) break;
            mix_sample(out + f * 2, sample, audio->music.volume, PAN_CENTRE);
        }
    }
}
