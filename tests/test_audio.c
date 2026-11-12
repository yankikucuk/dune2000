/* Audio (spec 5): the AUD decoder, SOUND.RS, channel policy, panning and the voice queues. */
#include "audio/audio.h"
#include "data/aud.h"
#include "data/sound_rs.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static void put_u16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put_u32(uint8_t *p, unsigned v) { put_u16(p, v & 0xffff); put_u16(p + 2, v >> 16); }

static void test_ima_and_aud(void)
{
    /* a constant stream of nibble 0 decays towards zero; nibble 7 then 0xf swing up and down */
    ImaState state = {0, 0};
    uint8_t nibbles[2] = {0x77, 0xff};
    int16_t out[4];
    ima_decode(&state, nibbles, 2, out);
    EXPECT(out[0] > 0 && out[1] > out[0] && out[3] < out[2]);
    /* a two-chunk file: one verbatim chunk and one compressed chunk */
    uint8_t file[64];
    memset(file, 0, sizeof file);
    put_u16(file, 22050);
    put_u32(file + 2, 8 + 4 + 8 + 2);
    put_u32(file + 6, 4 + 4);
    file[10] = 2;
    file[11] = 99;
    uint8_t *chunk = file + 12;
    put_u16(chunk, 4); put_u16(chunk + 2, 4); put_u32(chunk + 4, 0xdeaf);
    int16_t verbatim[2] = {1000, -1000};
    memcpy(chunk + 8, verbatim, 4);
    chunk += 12;
    put_u16(chunk, 2); put_u16(chunk + 2, 4); put_u32(chunk + 4, 0xdeaf);
    chunk[8] = 0x77; chunk[9] = 0xff;
    PcmSound sound;
    EXPECT(aud_decode(file, 12 + 12 + 10, &sound));
    EXPECT(sound.sample_rate == 22050 && sound.channels == 1 && sound.frame_count == 4);
    EXPECT(sound.samples[0] == 1000 && sound.samples[1] == -1000 && sound.samples[2] == out[0]);
    pcm_free(&sound);
    file[16] = 0;    /* break the marker */
    EXPECT(aud_decode(file, 34, &sound) && sound.frame_count == 0);
    pcm_free(&sound);
}

static void test_sound_rs(void)
{
    /* directory: one 8-bit mono WAV called BEEP1.WAV */
    uint8_t wave[44 + 4];
    memcpy(wave, "RIFF", 4); put_u32(wave + 4, 40); memcpy(wave + 8, "WAVE", 4);
    memcpy(wave + 12, "fmt ", 4); put_u32(wave + 16, 16);
    put_u16(wave + 20, 1); put_u16(wave + 22, 1); put_u32(wave + 24, 22050); put_u32(wave + 28, 22050);
    put_u16(wave + 32, 1); put_u16(wave + 34, 8);
    memcpy(wave + 36, "data", 4); put_u32(wave + 40, 4);
    wave[44] = 128; wave[45] = 255; wave[46] = 0; wave[47] = 128;
    const char *name = "BEEP1.WAV";
    size_t directory = strlen(name) + 1 + 8;
    uint8_t archive[128];
    put_u32(archive, (unsigned)directory);
    memcpy(archive + 4, name, strlen(name) + 1);
    put_u32(archive + 4 + strlen(name) + 1, (unsigned)(4 + directory));
    put_u32(archive + 4 + strlen(name) + 5, 48);
    memcpy(archive + 4 + directory, wave, 48);
    SoundRs rs;
    EXPECT(sound_rs_parse(archive, 4 + directory + 48, &rs) && rs.count == 1);
    EXPECT(sound_rs_find(&rs, "beep1") == 0 && sound_rs_find(&rs, "beep") == -1);
    PcmSound sound;
    EXPECT(sound_rs_decode(&rs, 0, &sound) && sound.frame_count == 4 && sound.samples[0] == 0 && sound.samples[1] > 32000 && sound.samples[2] < -32000);
    pcm_free(&sound);
    sound_rs_free(&rs);
}

static GameData *make_data(void)
{
    GameData *data = calloc(1, sizeof *data);
    static UibEntry entries[4] = {{"S_LMG", "mgun2", {0, 0}}, {"S_BUILDUP", "build1", {0, 0}}, {"S_BUILDING", "ai_build", {0, 0}}, {"H_BUILDING", "hi_build", {0, 0}}};
    data->samples.entries = entries;
    data->samples.count = 4;
    return data;
}

static void test_channels_and_queues(void)
{
    GameData *data = make_data();
    Audio *audio = calloc(1, sizeof *audio);
    audio_init(audio, data, "/nonexistent", 1);
    EXPECT(!audio->effects_loaded);
    /* synthetic cached sounds so nothing is read from disk */
    for (int i = 0; i < 4; i++) {
        audio->cache[i].samples = calloc(100, sizeof(int16_t));
        for (int s = 0; s < 100; s++) audio->cache[i].samples[s] = 1000;
        audio->cache[i].frame_count = 100;
        audio->cache[i].channels = 1;
        audio->cache[i].sample_rate = 22050;
        audio->cached[i] = true;
    }
    EXPECT(audio_sound_id(audio, "S_BUILDUP") == 1 && audio_sound_id(audio, "NOPE") == -1);
    audio->map_width = 64;
    audio->view_centre_x = 10;
    audio->view_centre_y = 10;
    audio_play_effect_at(audio, 0, 10, 10);                     /* on screen: centre pan, volume 50 */
    EXPECT(audio->channels[1].busy && audio->channels[1].pan == 0x40 && audio->channels[1].volume == 50);
    audio_play_effect_at(audio, 0, 50, 10);                     /* far right: panned and quiet */
    EXPECT(audio->channels[2].busy && audio->channels[2].pan > 0x40 && audio->channels[2].volume < 50);
    for (int i = 0; i < 3; i++) audio_play_effect_at(audio, 1, 60, 60);
    EXPECT(audio->channels[5].busy);
    int stolen = audio_play_sample(audio, 1, 0x40, 10, 1, 5, 1);    /* never steal: refused */
    EXPECT(stolen == -1);
    stolen = audio_play_sample(audio, 1, 0x40, 120, 1, 5, 2);       /* louder than the quietest: steals */
    EXPECT(stolen >= 1);
    /* voices: the house prefix, uniqueness and the interval */
    audio_announce(audio, MESSAGE_BUILDING);
    EXPECT(audio_queue_length(&audio->queues[0]) == 1 && audio->queues[0].sounds[0] == 3);   /* H_BUILDING */
    audio_announce(audio, MESSAGE_BUILDING);
    EXPECT(audio_queue_length(&audio->queues[0]) == 1);         /* non-unique: dropped while queued */
    audio_queue_voice(audio, 2, true, 0, 0);
    audio_queue_voice(audio, 2, true, 0, 0);
    EXPECT(audio_queue_length(&audio->queues[0]) == 2);         /* unique: queued once */
    int16_t mix[2 * 60];                                        /* the larger of the two mixes below */
    audio_mix(audio, mix, 50);
    EXPECT(audio->channels[0].busy && mix[0] != 0);             /* the driver started channel 0 */
    audio_mix(audio, mix, 60);
    EXPECT(!audio->channels[0].busy);                           /* 100 frames played out */
    audio_free(audio);
    free(audio);
    free(data);
}


/* Write a verbatim two-frame AUD track (values a, b) under `path`. */
static void write_track(const char *path, int16_t a, int16_t b)
{
    uint8_t file[32];
    memset(file, 0, sizeof file);
    put_u16(file, 22050);
    put_u32(file + 2, 12);
    put_u32(file + 6, 4);
    file[10] = 2;
    file[11] = 99;
    uint8_t *chunk = file + 12;
    put_u16(chunk, 4); put_u16(chunk + 2, 4); put_u32(chunk + 4, 0xdeaf);
    memcpy(chunk + 8, &a, 2);
    memcpy(chunk + 10, &b, 2);
    FILE *stream = fopen(path, "wb");
    EXPECT(stream != NULL);
    fwrite(file, 1, 24, stream);
    fclose(stream);
}

/* Music: tracks are found in the music directory ignoring case and every
   track loops (0x458f24); in a campaign game a track's end asks for a new
   one (0x458f8c), picked with the game's random numbers among the tracks
   TrackForHouse accepts, never the one that ended (0x4698a0). */
static void test_music(void)
{
    GameData *data = calloc(1, sizeof *data);
    Audio *audio = calloc(1, sizeof *audio);
    audio_init(audio, data, "/nonexistent", 0);
    test_make_directory("test_music_dir");
    write_track("test_music_dir/OPTIONS.AUD", 1000, 2000);
    write_track("test_music_dir/arakatak.aud", 3000, 4000);
    write_track("test_music_dir/ATREGAIN.AUD", 5000, 6000);
    write_track("test_music_dir/HARK_BAT.AUD", 7000, 8000);
    audio_set_music_directory(audio, "test_music_dir");
    audio_play_music(audio, "options");
    EXPECT(audio->music_loaded && audio->music.frame_count == 2 && audio->music_gain == 100);
    int16_t mix[2 * 6];
    audio_mix(audio, mix, 6);
    /* volume 100 of 127 at the centre pan through the channel law */
    EXPECT(mix[0] == 1000 * (100 * 63 * 2 / 127) / 254 && mix[1] == 1000 * (100 * 64 * 2 / 127) / 254);
    EXPECT(mix[4] == mix[0] && mix[8] == mix[0]);                    /* loops */
    EXPECT(!audio->music_track_ended);                                /* not in a game */
    /* a skirmish game loops without asking */
    audio->in_game = true;
    audio_set_campaign_music(audio, false);
    audio_mix(audio, mix, 6);
    EXPECT(!audio->music_track_ended);
    /* a campaign game: the end raises the flag, the pick uses the game RNG */
    audio_set_campaign_music(audio, true);
    audio_play_music(audio, "arakatak");
    audio_mix(audio, mix, 3);
    EXPECT(audio->music_track_ended && strcmp(audio->music_stem, "arakatak") == 0);
    Rng rng, copy;
    rng_seed(&rng, 7);
    copy = rng;
    audio_next_track(audio, &rng, 0);
    EXPECT(!audio->music_track_ended && strcmp(audio->music_stem, "atregain") == 0);    /* the only other one of side 0 */
    EXPECT(rng.seed != copy.seed);
    /* side 1: hark_bat and arakatak; from hark_bat the pick is arakatak */
    audio_play_music(audio, "hark_bat");
    audio->music_track_ended = true;
    audio_next_track(audio, &rng, 1);
    EXPECT(strcmp(audio->music_stem, "arakatak") == 0);
    /* nothing else to pick: the track stays (the original would loop forever) */
    remove("test_music_dir/ATREGAIN.AUD");
    audio->music_track_ended = true;
    audio_next_track(audio, &rng, 0);
    EXPECT(strcmp(audio->music_stem, "arakatak") == 0);
    audio_play_music(audio, "missing");
    EXPECT(!audio->music_loaded);
    audio_free(audio);
    free(audio);
    free(data);
}

/* 0x458760 .. 0x4589e0: non-unique requests queue behind a speaking
   channel 0, a ring holds four, unique duplicates are checked in their
   own ring only, and the rings can be reset. */
static void test_voice_rings(void)
{
    GameData *data = make_data();
    Audio *audio = calloc(1, sizeof *audio);
    audio_init(audio, data, "/nonexistent", 0);
    for (int i = 0; i < 4; i++) {
        audio->cache[i].samples = calloc(100, sizeof(int16_t));
        audio->cache[i].frame_count = 100;
        audio->cache[i].channels = 1;
        audio->cache[i].sample_rate = 22050;
        audio->cached[i] = true;
    }
    audio_queue_voice(audio, 1, true, 0, 0);
    int16_t mix[2 * 10];
    audio_mix(audio, mix, 10);
    EXPECT(audio->channels[0].busy && audio->channels[0].sound == 1 && audio->channels[0].volume == 100);
    audio_queue_voice(audio, 2, false, 0, 0);                    /* a unit answer while channel 0 speaks */
    EXPECT(audio_queue_length(&audio->queues[0]) == 1);
    audio_queue_voice(audio, 3, false, 0, 0);                    /* the ring holds something: dropped */
    EXPECT(audio_queue_length(&audio->queues[0]) == 1);
    static const int SOUNDS[6] = {0, 2, 3, 5, 6, 7};
    for (int i = 0; i < 6; i++) audio_queue_voice(audio, SOUNDS[i], true, 0, 1);
    EXPECT(audio_queue_length(&audio->queues[1]) == 4);          /* 0, 2, 3, 5: full with one slot free */
    audio_queue_voice(audio, 3, true, 0, 0);                     /* 3 waits in the other ring only */
    EXPECT(audio_queue_length(&audio->queues[0]) == 2);
    audio_reset_voice_queues(audio);
    EXPECT(!audio_speech_pending(audio) == !audio->channels[0].busy && audio_queue_length(&audio->queues[1]) == 0);
    /* in the game speech plays at gSFXVolume */
    audio->channels[0].busy = false;
    audio->in_game = true;
    audio->sfx_volume = 60;
    audio_queue_voice(audio, 3, true, 0, 0);
    audio_mix(audio, mix, 10);
    EXPECT(audio->channels[0].sound == 3 && audio->channels[0].volume == 60);
    /* positional: 7 x 5 tiles around the centre are on screen, the right pan stops at 0x70 */
    audio->sfx_volume = 100;
    audio->map_width = 64;
    audio->view_centre_x = 10;
    audio->view_centre_y = 10;
    audio_play_effect_at(audio, 0, 17, 15);
    EXPECT(audio->channels[1].pan == 0x40 && audio->channels[1].volume == 50);
    audio_play_effect_at(audio, 0, 18, 10);
    EXPECT(audio->channels[2].pan == 0x80 - (0x40 - 8 * 64 / 64) && audio->channels[2].volume == 35 - 8 * 35 / 64);
    audio_play_effect_at(audio, 0, 63, 10);
    EXPECT(audio->channels[3].pan == 0x70);
    audio_free(audio);
    free(audio);
    free(data);
}

int main(void)
{
    test_ima_and_aud();
    test_sound_rs();
    test_channels_and_queues();
    test_music();
    test_voice_rings();
    return 0;
}
