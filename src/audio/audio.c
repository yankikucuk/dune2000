#include "audio/audio.h"
#include "data/file_bytes.h"
#include "data/uib.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define VIEW_TILES_X 15
#define VIEW_TILES_Y 11
#define PAN_CENTRE 0x40
#define PAN_MINIMUM 0x10
#define VOLUME_ON_SCREEN 50
#define POLICY_ALWAYS_STEAL 0
#define POLICY_NEVER_STEAL 1
#define POLICY_STEAL_QUIETER 2

bool audio_init(Audio *audio, const GameData *data, const char *data_directory, int local_house)
{
    memset(audio, 0, sizeof *audio);
    audio->data = data;
    snprintf(audio->directory, sizeof audio->directory, "%s", data_directory);
    audio->sfx_volume = 100;
    audio->music_volume = 100;
    audio->enabled = true;
    audio->local_house = local_house;
    audio->map_width = 64;
    audio->music_rotation_house = -1;
    audio->music_random = 0x2545f491u;
    char music[1200];
    file_path_join(music, sizeof music, data_directory, "music");
    snprintf(audio->music_directory, sizeof audio->music_directory, "%s", music);
    for (int c = 0; c < AUDIO_CHANNELS; c++) audio->channels[c].sound = -1;
    char path[1200];
    file_path_join(path, sizeof path, data_directory, "GAMESFX/SOUND.RS");
    audio->effects_loaded = sound_rs_load(path, &audio->effects);    /* "Could not find sound.rs" disables effects */
    return audio->effects_loaded;
}

void audio_free(Audio *audio)
{
    for (int i = 0; i < SOUND_CACHE_SLOTS; i++) {
        if (audio->cached[i]) pcm_free(&audio->cache[i]);
    }
    if (audio->music_loaded) pcm_free(&audio->music);
    if (audio->effects_loaded) sound_rs_free(&audio->effects);
    memset(audio, 0, sizeof *audio);
}

int audio_sound_id(const Audio *audio, const char *key)
{
    return uib_find_key(&audio->data->samples, key);
}

/* Load a registry entry: the .AUD speech file first, the WAV archive as fallback (spec 5.1). */
static const PcmSound *sound_of(Audio *audio, int sound)
{
    if (sound < 0 || sound >= SOUND_CACHE_SLOTS || sound >= (int)audio->data->samples.count) return NULL;
    if (audio->cached[sound]) return &audio->cache[sound];
    if (audio->missing[sound]) return NULL;
    const char *stem = audio->data->samples.entries[sound].value;
    char name[64], path[1200];
    snprintf(name, sizeof name, "GAMESFX/%s.AUD", stem);
    file_path_join(path, sizeof path, audio->directory, name);
    bool ok = aud_load(path, &audio->cache[sound]);
    if (!ok) {
        for (char *p = name; *p; p++) {
            if (*p >= 'a' && *p <= 'z') *p = (char)(*p - 'a' + 'A');
        }
        file_path_join(path, sizeof path, audio->directory, name);
        ok = aud_load(path, &audio->cache[sound]);
    }
    if (!ok && audio->effects_loaded) {
        int entry = sound_rs_find(&audio->effects, stem);
        ok = entry >= 0 && sound_rs_decode(&audio->effects, entry, &audio->cache[sound]);
    }
    if (!ok) {
        audio->missing[sound] = true;
        return NULL;
    }
    audio->cached[sound] = true;
    return &audio->cache[sound];
}

int audio_play_sample(Audio *audio, int sound, int pan, int volume, int first_channel, int last_channel, int policy)
{
    if (!audio->enabled || sound_of(audio, sound) == NULL) return -1;
    int chosen = -1;
    int quietest = 0x7fffffff;
    int quiet_channel = -1;
    for (int c = first_channel; c <= last_channel && c < AUDIO_CHANNELS; c++) {
        AudioChannel *channel = &audio->channels[c];
        if (!channel->busy) {
            chosen = c;
            break;
        }
        if (channel->volume < quietest) {
            quietest = channel->volume;
            quiet_channel = c;
        }
    }
    if (chosen < 0) {
        if (policy == POLICY_NEVER_STEAL || quiet_channel < 0) return -1;
        if (policy == POLICY_STEAL_QUIETER && quietest >= volume) return -1;
        chosen = quiet_channel;
    }
    AudioChannel *channel = &audio->channels[chosen];
    channel->sound = sound;
    channel->position = 0;
    channel->fraction = 0;
    channel->pan = pan;
    channel->volume = volume;
    channel->busy = true;
    audio->last_played[sound] = audio->tick;
    return chosen;
}

void audio_play_effect_at(Audio *audio, int sound, int tile_x, int tile_y)
{
    int dx = tile_x - audio->view_centre_x;
    int dy = tile_y - audio->view_centre_y;
    bool on_screen = abs(dx) <= VIEW_TILES_X / 2 + 1 && abs(dy) <= VIEW_TILES_Y / 2 + 1;
    int width = audio->map_width > 0 ? audio->map_width : 64;
    int pan = PAN_CENTRE;
    int volume = VOLUME_ON_SCREEN;
    if (!on_screen) {
        int shift = 64 * abs(dx) / width;
        pan = dx < 0 ? PAN_CENTRE - shift : PAN_CENTRE + shift;
        if (pan < PAN_MINIMUM) pan = PAN_MINIMUM;
        if (pan > 0x7f - PAN_MINIMUM) pan = 0x7f - PAN_MINIMUM;
        int distance = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
        volume = 35 - 35 * distance / width;
        if (volume < 5) volume = 5;
    }
    volume = volume * audio->sfx_volume / 100;
    audio_play_sample(audio, sound, pan, volume, 1, AUDIO_CHANNELS - 1, POLICY_STEAL_QUIETER);
}

static bool voice_queued_or_playing(const Audio *audio, int sound)
{
    for (int q = 0; q < 2; q++) {
        for (int i = 0; i < audio->queues[q].count; i++) {
            if (audio->queues[q].sounds[i] == sound) return true;
        }
    }
    return audio->channels[0].busy && audio->channels[0].sound == sound;
}

void audio_queue_voice(Audio *audio, int sound, bool unique, int interval, int priority)
{
    if (!audio->enabled || sound < 0 || sound >= SOUND_CACHE_SLOTS) return;
    if (interval > 0) {
        /* 0x45879a: the time stamp moves before the duplicate check, so a
           request dropped as a duplicate still restarts the interval */
        if (audio->last_played[sound] != 0 && audio->tick - audio->last_played[sound] < (uint32_t)interval) return;
        audio->last_played[sound] = audio->tick;
    }
    if (!unique) {
        if (audio->queues[0].count > 0 || audio->queues[1].count > 0 || audio->channels[0].busy) return;
    } else if (voice_queued_or_playing(audio, sound)) {
        return;
    }
    VoiceQueue *queue = &audio->queues[priority ? 1 : 0];
    if (queue->count >= VOICE_QUEUE_SLOTS) return;
    queue->sounds[queue->count++] = sound;
}

/* The driver of the voice queues (0x4589e0): one speech sample on channel 0 at a time. */
static void drive_voice_queue(Audio *audio)
{
    if (audio->channels[0].busy) return;
    for (int q = 1; q >= 0; q--) {
        VoiceQueue *queue = &audio->queues[q];
        if (queue->count == 0) continue;
        int sound = queue->sounds[0];
        memmove(queue->sounds, queue->sounds + 1, sizeof(int) * (size_t)(queue->count - 1));
        queue->count--;
        audio_play_sample(audio, sound, PAN_CENTRE, 127 * audio->sfx_volume / 100, 0, 0, POLICY_ALWAYS_STEAL);
        return;
    }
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
    /* the power transition effects go through the voice queue as
       non-unique entries (0x4328c0 -> 0x458760(id, 0, 0, 0)): dropped while
       anything is queued or speaking, never on top of the EVA voice */
    const char *effect = message == MESSAGE_POWER_DOWN ? "S_POWERDOWN"
                       : message == MESSAGE_POWER_UP ? "S_POWERUP"
                       : message == MESSAGE_RADAR_ONLINE ? "S_RADARONLINE" : NULL;
    if (effect != NULL) {
        audio_queue_voice(audio, audio_sound_id(audio, effect), false, 0, 0);
        return;
    }
    const char *key = message_key(message);
    if (key == NULL) return;
    static const char PREFIX[3] = {'S', 'H', 'O'};
    char full[64];
    snprintf(full, sizeof full, "%c_%s", PREFIX[audio->local_house < 3 ? audio->local_house : 0], key);
    int sound = audio_sound_id(audio, full);
    if (sound < 0) return;
    bool unique = true;
    int interval = 0, priority = 0;
    switch (message) {
    case MESSAGE_LOW_POWER: case MESSAGE_SILOS_NEEDED: case MESSAGE_LOW_MONEY: interval = 2000; break;
    case MESSAGE_UNDER_ATTACK: case MESSAGE_HARVESTER_ATTACKED: interval = 300; break;
    case MESSAGE_REINFORCE: priority = 1; break;
    case MESSAGE_BUILDING: case MESSAGE_TRAINING: case MESSAGE_ON_HOLD: case MESSAGE_CANCELLED: case MESSAGE_SELL:
    case MESSAGE_REPAIR_UNIT: case MESSAGE_UNIT_REPAIRED: case MESSAGE_CANT_BUILD: case MESSAGE_PORT_ORDER:
    case MESSAGE_BUILD_UPGRADE:
        unique = false;
        break;
    default: break;
    }
    audio_queue_voice(audio, sound, unique, interval, priority);
}

void audio_unit_response(Audio *audio, const World *world, const uint16_t *units, int count, bool confirm)
{
    /* PlayUnitResponse (0x4874fb): the side's unit list in order, the
       highest priority winning with >=, so the last of equals speaks */
    const Side *side = &world->sides[world->local_side];
    int best_set = -1;
    const UnitTemplate *best = NULL;
    for (uint16_t index = side_first(side, OBJECT_UNIT); index != NO_OBJECT; index = side_object_const(side, index)->next) {
        bool chosen = false;
        for (int i = 0; i < count && !chosen; i++) chosen = units[i] == index;
        if (!chosen) continue;
        const UnitTemplate *template = &world->data->templates.units[side_object_const(side, index)->as.unit.template_index];
        if (template->voice_set >= best_set) {
            best_set = template->voice_set;
            best = template;
        }
    }
    if (best == NULL) return;
    int variant = (int)(audio->tick % 3);
    int house = audio->local_house < 3 ? audio->local_house : 0;
    int sound = confirm ? best->confirm_voice[house * 3 + variant] : best->selection_voice[house * 3 + variant];
    audio_queue_voice(audio, sound, false, 0, 0);
}

void audio_update(Audio *audio, World *world, int scroll_x, int scroll_y)
{
    audio->tick = world->ticks;
    audio->map_width = world->map.width;
    audio->view_centre_x = scroll_x / 32 + VIEW_TILES_X / 2;
    audio->view_centre_y = scroll_y / 32 + VIEW_TILES_Y / 2;
    SoundEvent event;
    while (sound_events_pop(&world->sounds, &event)) {
        switch (event.kind) {
        case SOUND_EFFECT_AT_TILE: audio_play_effect_at(audio, event.sound, event.x, event.y); break;
        case SOUND_EFFECT_IF_SEEN: {
            bool on_screen = abs(event.x - audio->view_centre_x) <= VIEW_TILES_X / 2
                          && abs(event.y - audio->view_centre_y) <= VIEW_TILES_Y / 2;
            bool playing = false;
            for (int c = 0; c < AUDIO_CHANNELS; c++) playing |= audio->channels[c].busy && audio->channels[c].sound == event.sound;
            if (on_screen && !playing) audio_play_effect_at(audio, event.sound, event.x, event.y);    /* IsSamplePlaying 0x458410 */
            break;
        }
        case SOUND_VOICE_IF_SEEN:
            if (abs(event.x - audio->view_centre_x) <= VIEW_TILES_X / 2 && abs(event.y - audio->view_centre_y) <= VIEW_TILES_Y / 2) {
                audio_queue_voice(audio, event.sound, event.unique != 0, event.interval, event.priority);
            }
            break;
        case SOUND_VOICE: audio_queue_voice(audio, event.sound, event.unique != 0, event.interval, event.priority); break;
        default: audio_queue_voice(audio, event.sound, false, 0, 0); break;
        }
    }
    drive_voice_queue(audio);
}

void audio_play_music(Audio *audio, const char *stem)
{
    if (audio->music_loaded) {
        pcm_free(&audio->music);
        audio->music_loaded = false;
    }
    snprintf(audio->music_stem, sizeof audio->music_stem, "%s", stem);
    audio->music_position = 0;
    if (audio->music_directory[0] == 0) return;
    char name[64], path[1200];
    snprintf(name, sizeof name, "%s.aud", stem);
    if (!file_find_nocase(audio->music_directory, name, path, sizeof path)) return;
    audio->music_loaded = aud_load(path, &audio->music);
}

void audio_set_music_directory(Audio *audio, const char *directory)
{
    snprintf(audio->music_directory, sizeof audio->music_directory, "%s", directory != NULL ? directory : "");
}

void audio_set_music_rotation(Audio *audio, int house)
{
    audio->music_rotation_house = house;
}

void audio_stop_music(Audio *audio)
{
    if (audio->music_loaded) {
        pcm_free(&audio->music);
        audio->music_loaded = false;
    }
    audio->music_stem[0] = 0;
    audio->music_position = 0;
}

/* TrackForHouse (0x469b10): the shared tracks, plus the house's own ones. */
static bool track_for_house(const char *stem, int house)
{
    static const char *const SHARED[] = {"arakatak", "fightpwr", "fremen", "landsand", "robotix", "spicesct",
                                         "undercon", "waitgame", "soldappr", "plotting", "ambush"};
    for (size_t i = 0; i < sizeof SHARED / sizeof SHARED[0]; i++) if (strcmp(stem, SHARED[i]) == 0) return true;
    if (house == 0) return strcmp(stem, "atregain") == 0;
    if (house == 1) return strcmp(stem, "hark_bat") == 0 || strcmp(stem, "risehark") == 0;
    if (house == 2) return strcmp(stem, "entordos") == 0;
    return false;
}

/* 0x469870: a random accepted track other than the one that ended. */
static void next_track(Audio *audio)
{
    static const char *const ALL[] = {"arakatak", "fightpwr", "fremen", "landsand", "robotix", "spicesct", "undercon",
                                      "waitgame", "soldappr", "plotting", "ambush", "atregain", "hark_bat", "risehark",
                                      "entordos"};
    const int count = (int)(sizeof ALL / sizeof ALL[0]);
    for (int attempt = 0; attempt < 64; attempt++) {
        audio->music_random = audio->music_random * 1103515245u + 12345u;
        const char *stem = ALL[(audio->music_random >> 16) % (unsigned)count];
        if (strcmp(stem, audio->music_stem) == 0 || !track_for_house(stem, audio->music_rotation_house)) continue;
        audio_play_music(audio, stem);
        if (audio->music_loaded) return;
    }
    audio->music_position = 0;    /* nothing else found: replay */
}

void audio_mix(Audio *audio, int16_t *out, int frames)
{
    memset(out, 0, sizeof(int16_t) * 2 * (size_t)frames);
    if (!audio->enabled) return;
    drive_voice_queue(audio);
    for (int c = 0; c < AUDIO_CHANNELS; c++) {
        AudioChannel *channel = &audio->channels[c];
        if (!channel->busy) continue;
        const PcmSound *sound = sound_of(audio, channel->sound);
        if (sound == NULL) {
            channel->busy = false;
            continue;
        }
        int left_gain = channel->volume * (0x7f - channel->pan) * 2 / 0x7f;    /* 0 .. 254 */
        int right_gain = channel->volume * channel->pan * 2 / 0x7f;
        uint32_t step = (uint32_t)(((uint64_t)sound->sample_rate << 16) / AUDIO_RATE);   /* 16.16 frames per output frame */
        for (int f = 0; f < frames; f++) {
            if (channel->position >= sound->frame_count) {
                channel->busy = false;
                break;
            }
            int32_t sample = sound->samples[channel->position * (size_t)sound->channels];
            channel->fraction += step;
            channel->position += channel->fraction >> 16;
            channel->fraction &= 0xffff;
            int32_t left = out[f * 2] + sample * left_gain / 254;
            int32_t right = out[f * 2 + 1] + sample * right_gain / 254;
            out[f * 2] = (int16_t)(left > 32767 ? 32767 : left < -32768 ? -32768 : left);
            out[f * 2 + 1] = (int16_t)(right > 32767 ? 32767 : right < -32768 ? -32768 : right);
        }
    }
    if (audio->music_loaded && audio->music.frame_count > 0) {
        for (int f = 0; f < frames; f++) {
            if (audio->music_position >= audio->music.frame_count) {
                if (audio->music_rotation_house >= 0) next_track(audio);
                else audio->music_position = 0;
                if (!audio->music_loaded || audio->music.frame_count == 0) break;
            }
            size_t frame = audio->music_position;
            int32_t left = audio->music.samples[frame * (size_t)audio->music.channels];
            int32_t right = audio->music.channels > 1 ? audio->music.samples[frame * 2 + 1] : left;
            audio->music_position++;
            int32_t l = out[f * 2] + left * audio->music_volume / 100;
            int32_t r = out[f * 2 + 1] + right * audio->music_volume / 100;
            out[f * 2] = (int16_t)(l > 32767 ? 32767 : l < -32768 ? -32768 : l);
            out[f * 2 + 1] = (int16_t)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
        }
    }
}
