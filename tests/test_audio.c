/* Audio (engine-spec-v2 area 11): DecodeIma, SOUND.RS, the 16-slot sample
   cache, channel choice, positional sound, the speech rings and streamer,
   and the music streamer. Fixtures are written under audio_fixture/ in
   the test output directory (test_support.h). */
#include "audio/audio.h"
#include "data/aud.h"
#include "data/file_bytes.h"
#include "data/sound_rs.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

static void put_u16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put_u32(uint8_t *p, unsigned v) { put_u16(p, v & 0xffff); put_u16(p + 2, v >> 16); }

static void write_file(const char *path, const uint8_t *bytes, size_t size)
{
    FILE *stream = fopen(path, "wb");
    EXPECT(stream != NULL);
    fwrite(bytes, 1, size, stream);
    fclose(stream);
}

/* A 16-bit mono 22050 Hz WAV of `frames` samples of `value`, into `out`; returns its size. */
static size_t make_wave(uint8_t *out, int frames, int16_t value)
{
    memcpy(out, "RIFF", 4); put_u32(out + 4, (unsigned)(36 + frames * 2)); memcpy(out + 8, "WAVE", 4);
    memcpy(out + 12, "fmt ", 4); put_u32(out + 16, 16);
    put_u16(out + 20, 1); put_u16(out + 22, 1); put_u32(out + 24, 22050); put_u32(out + 28, 44100);
    put_u16(out + 32, 2); put_u16(out + 34, 16);
    memcpy(out + 36, "data", 4); put_u32(out + 40, (unsigned)(frames * 2));
    for (int i = 0; i < frames; i++) put_u16(out + 44 + i * 2, (uint16_t)value);
    return 44 + (size_t)frames * 2;
}

/* SOUND.RS with `count` WAVs named E0.WAV .. and a duplicate name DUP.WAV
   twice (values 111 then 222). */
static void write_sound_rs(const char *path, int count, int frames)
{
    static uint8_t archive[200000];
    char names[40][16];
    int total = count + 2;
    for (int i = 0; i < count; i++) snprintf(names[i], sizeof names[i], "E%d.WAV", i);
    snprintf(names[count], sizeof names[count], "DUP.WAV");
    snprintf(names[count + 1], sizeof names[count + 1], "dup.wav");
    size_t directory = 0;
    for (int i = 0; i < total; i++) directory += strlen(names[i]) + 1 + 8;
    put_u32(archive, (unsigned)directory);
    size_t cursor = 4, data = 4 + directory;
    for (int i = 0; i < total; i++) {
        size_t length = strlen(names[i]) + 1;
        memcpy(archive + cursor, names[i], length);
        int16_t value = (int16_t)(i < count ? 1000 + i : i == count ? 111 : 222);
        size_t size = make_wave(archive + data, frames, value);
        put_u32(archive + cursor + length, (unsigned)data);
        put_u32(archive + cursor + length + 4, (unsigned)size);
        cursor += length + 8;
        data += size;
    }
    write_file(path, archive, data);
}

/* An AUD of verbatim chunks: `chunks` chunks of `samples` samples of `value`. */
static size_t make_aud(uint8_t *out, int chunks, int samples, int16_t value)
{
    memset(out, 0, 12);
    size_t cursor = 12;
    for (int c = 0; c < chunks; c++) {
        put_u16(out + cursor, (unsigned)(samples * 2));
        put_u16(out + cursor + 2, (unsigned)(samples * 2));
        put_u32(out + cursor + 4, 0xdeaf);
        for (int i = 0; i < samples; i++) put_u16(out + cursor + 8 + i * 2, (uint16_t)value);
        cursor += 8 + (size_t)samples * 2;
    }
    return cursor;
}

static GameData *make_data(void)
{
    /* ids 0..19 the effects E0..E19, 20 the duplicate, 21 a speech file,
       22..24 its house variants, 25 S_MONEYTICK, 26 a speech id with neither file */
    static UibEntry entries[27];
    static char keys[27][16], files[27][16];
    for (int i = 0; i < 20; i++) {
        snprintf(keys[i], sizeof keys[i], "FX%d", i);
        snprintf(files[i], sizeof files[i], "e%d", i);
    }
    snprintf(keys[20], 16, "DUPFX"); snprintf(files[20], 16, "dup");
    snprintf(keys[21], 16, "S_TALK"); snprintf(files[21], 16, "talk");
    snprintf(keys[22], 16, "S_BUILDING"); snprintf(files[22], 16, "ai_build");
    snprintf(keys[23], 16, "H_BUILDING"); snprintf(files[23], 16, "hi_build");
    snprintf(keys[24], 16, "O_BUILDING"); snprintf(files[24], 16, "oi_build");
    snprintf(keys[25], 16, "S_MONEYTICK"); snprintf(files[25], 16, "e0");
    snprintf(keys[26], 16, "S_NOFILE"); snprintf(files[26], 16, "nofile");
    for (int i = 0; i < 27; i++) {
        entries[i].key = keys[i];
        entries[i].value = files[i];
    }
    GameData *data = calloc(1, sizeof *data);
    data->samples.entries = entries;
    data->samples.count = 27;
    return data;
}

static void write_fixture(void)
{
    test_make_directory("audio_fixture");
    test_make_directory("audio_fixture/GAMESFX");
    test_make_directory("audio_fixture/music");
    write_sound_rs("audio_fixture/GAMESFX/SOUND.RS", 20, 100);
    static uint8_t aud[100000];
    write_file("audio_fixture/GAMESFX/TALK.AUD", aud, make_aud(aud, 3, 0x400, 500));
    write_file("audio_fixture/GAMESFX/hi_build.aud", aud, make_aud(aud, 1, 10, 700));
}

/* 0x4ac5a0: count is output bytes; an odd sample count takes the low
   nibble of the byte after the chunk. */
static void test_decode_ima(void)
{
    uint8_t source[3] = {0x77, 0xff, 0x07};
    uint8_t out[10];
    ImaState a = {0, 0}, b = {0, 0};
    ima_decode_bytes(&a, source, 2, 6, out);                    /* three samples, the third from source[1] low */
    int16_t reference[4];
    ima_decode(&b, source, 2, reference);
    EXPECT((int16_t)(out[0] | out[1] << 8) == reference[0] && (int16_t)(out[4] | out[5] << 8) == reference[2]);
    ImaState c = {0, 0};
    ima_decode_bytes(&c, source, 1, 6, out);                    /* past `available` reads 0 */
    ImaState d = {0, 0};
    uint8_t zero_tail[2] = {0x77, 0x00};
    uint8_t expected[6];
    ima_decode_bytes(&d, zero_tail, 2, 6, expected);
    EXPECT(memcmp(out, expected, 6) == 0 && c.predictor == d.predictor && c.step_index == d.step_index);
    ImaState e = {0, 0};
    ima_decode_bytes(&e, source, 3, 7, out);                    /* an odd byte of count is ignored */
    EXPECT(e.predictor == a.predictor);
}

/* 0x457a80 / 0x457be0: a name given twice resolves to the last entry. */
static void test_sound_rs(void)
{
    write_fixture();
    FileBytes file;
    EXPECT(file_bytes_read("audio_fixture/GAMESFX/SOUND.RS", &file));
    SoundRs rs;
    EXPECT(sound_rs_parse(file.bytes, file.size, &rs) && rs.count == 22);
    file_bytes_free(&file);
    EXPECT(sound_rs_find(&rs, "E3") == 3 && sound_rs_find(&rs, "e3") == 3 && sound_rs_find(&rs, "E3.W") == -1);
    EXPECT(sound_rs_find(&rs, "dup") == 21);
    PcmSound sound;
    EXPECT(sound_rs_decode(&rs, 21, &sound) && sound.frame_count == 100 && sound.samples[0] == 222);
    pcm_free(&sound);
    sound_rs_free(&rs);
}

static Audio *make_audio(GameData *data)
{
    Audio *audio = calloc(1, sizeof *audio);
    EXPECT(audio_init(audio, data, "audio_fixture", 0));
    audio->map_width = 64;
    audio->view_half_width = 7;
    audio->view_half_height = 5;
    audio->view_centre_x = 10;
    audio->view_centre_y = 10;
    return audio;
}

/* 0x457fa0 / 0x458130 / 0x458460: the cache, the channel modes, positional numbers. */
static void test_cache_and_channels(void)
{
    GameData *data = make_data();
    Audio *audio = make_audio(data);
    audio->tick = 5;
    EXPECT(audio_play_sample(audio, 0, 0x40, 50, 1, 5, 2) == 1);
    EXPECT(audio->channels[1].slot == 0 && audio->slots[0].id == 0 && audio->slots[0].last_used == 5);
    /* fill the other fifteen slots this tick through channel 0 */
    for (int id = 1; id < 16; id++) audio_play_sample(audio, id, 0x40, 100, 0, 0, 0);
    EXPECT(audio->slots[15].id == 15);
    /* all slots used this tick: a new sound is dropped */
    EXPECT(audio_play_sample(audio, 16, 0x40, 100, 0, 0, 0) == 0 && !audio->channels[0].busy);
    /* a later tick replaces the oldest slot not playing (slot 1: channel 1 keeps slot 0) */
    audio->tick = 6;
    for (int s = 2; s < 16; s++) audio->slots[s].last_used = 6;
    audio_play_sample(audio, 16, 0x40, 100, 0, 0, 0);
    EXPECT(audio->slots[1].id == 16 && audio->slots[0].id == 0 && audio->channels[0].busy);
    /* modes: never replace, replace only a quieter channel */
    for (int c = 1; c <= 5; c++) audio_play_sample(audio, 0, 0x40, 30 + c, c, c, 0);
    EXPECT(audio_play_sample(audio, 0, 0x40, 90, 1, 5, 1) == -1);
    EXPECT(audio_play_sample(audio, 0, 0x40, 31, 1, 5, 2) == -1);    /* the quietest (31) is not quieter */
    EXPECT(audio_play_sample(audio, 0, 0x40, 32, 1, 5, 2) == 1);
    EXPECT(audio_sample_playing(audio, 0) && !audio_sample_playing(audio, 19));
    /* positional: pan and volume outside the view, the map width scaling both */
    for (int c = 0; c < AUDIO_CHANNELS; c++) audio->channels[c].busy = false;
    audio_play_effect_at(audio, 2, 17, 15);
    EXPECT(audio->channels[1].pan == 0x40 && audio->channels[1].volume == 50);
    audio_play_effect_at(audio, 2, 18, 10);
    EXPECT(audio->channels[2].pan == 0x80 - (0x40 - 8 * 64 / 64) && audio->channels[2].volume == 35 - 8 * 35 / 64);
    audio_play_effect_at(audio, 2, 10, 30);                        /* dy 20 > 5, scaled by the width */
    EXPECT(audio->channels[3].pan == 0x40 && audio->channels[3].volume == 35 - 20 * 35 / 64);
    audio->sfx_volume = 50;
    audio_play_effect_at(audio, 2, 10, 10);
    EXPECT(audio->channels[4].volume == 25);
    audio_play_effect_at(audio, -1, 10, 10);
    EXPECT(!audio->channels[5].busy);
    /* a speech id has no SOUND.RS entry: an effect of it plays nothing */
    audio_play_effect_at(audio, 21, 10, 10);
    EXPECT(!audio->channels[5].busy);
    audio_free(audio);
    free(audio);
    free(data);
}

/* Mix until speech stops, at most `limit` frames per call; returns the frames mixed. */
static int run_speech(Audio *audio, int16_t *mix, int limit)
{
    int frames = 0;
    for (int i = 0; i < 100 && audio->speech_playing; i++) {
        audio_mix(audio, mix, limit);
        frames += limit;
        audio_frame(audio);
    }
    return frames;
}

/* 0x458760 .. 0x4589e0: the rings, the AUD stream on channel 0, the
   SOUND.RS fallback, repeat delays and house voices. */
static void test_speech(void)
{
    GameData *data = make_data();
    Audio *audio = make_audio(data);
    static int16_t mix[2 * 4096];
    audio_queue_voice(audio, 21, true, 0, 0);
    audio_queue_voice(audio, 21, true, 0, 0);
    EXPECT(audio_queue_length(&audio->queues[0]) == 1);         /* urgent: queued once */
    audio_frame(audio);
    EXPECT(audio->speech_playing && audio->channels[0].streaming && audio->channels[0].sound == 21);
    EXPECT(audio->channels[0].volume == 100);                    /* the menus: 100 */
    audio_mix(audio, mix, 16);
    EXPECT(mix[0] != 0);
    audio_queue_voice(audio, 21, true, 0, 0);
    EXPECT(audio_queue_length(&audio->queues[0]) == 0);         /* urgent and speaking now: dropped */
    audio_queue_voice(audio, 25, false, 0, 0);
    EXPECT(audio_queue_length(&audio->queues[0]) == 0);         /* the money tick never queues behind speech */
    audio_queue_voice(audio, 0, false, 0, 0);
    EXPECT(audio_queue_length(&audio->queues[0]) == 1);         /* a response while channel 0 speaks */
    audio_queue_voice(audio, 1, false, 0, 0);
    EXPECT(audio_queue_length(&audio->queues[0]) == 1);         /* a ring holds something: dropped */
    /* the whole file plays (3 x 0x400 samples), then the flag drops */
    int frames = run_speech(audio, mix, 4096) + 16;
    EXPECT(!audio->speech_playing && frames >= 3 * 0x400);
    audio_reset_voice_queues(audio);
    /* repeat delay: lastPlayed_8 is stamped by the request, not by playing */
    audio->tick = 100;
    audio_play_sample(audio, 3, 0x40, 50, 1, 5, 0);
    audio_queue_voice(audio, 3, true, 50, 1);
    EXPECT(audio_queue_length(&audio->queues[1]) == 1 && audio->last_requested[3] == 100);
    audio_reset_voice_queues(audio);
    audio->tick = 149;
    audio_queue_voice(audio, 3, true, 50, 1);
    EXPECT(audio_queue_length(&audio->queues[1]) == 0);
    audio->tick = 150;
    audio_queue_voice(audio, 3, true, 50, 1);
    EXPECT(audio_queue_length(&audio->queues[1]) == 1);
    /* no AUD: the SOUND.RS sample on channel 0 (ring 1 first) */
    audio_frame(audio);
    EXPECT(audio->speech_playing && audio->speech_from_cache && audio->channels[0].busy && audio->channels[0].sound == 3);
    run_speech(audio, mix, 4096);
    EXPECT(!audio->speech_playing);
    /* neither file: channel 0 is stopped and nothing plays */
    audio_play_sample(audio, 4, 0x40, 50, 0, 0, 0);
    audio_queue_voice(audio, 26, true, 0, 0);
    audio_frame(audio);
    EXPECT(!audio->channels[0].busy && audio->channels[0].sound == 4);
    audio_frame(audio);
    EXPECT(!audio->speech_playing);
    /* house voices: S_ / H_ / O_ by house 0 / 1 / 2, nothing for another house */
    audio->local_house = 1;
    audio_house_voice(audio, "BUILDING", true, 0, 0);
    EXPECT(audio->queues[0].sounds[audio->queues[0].tail] == 23);
    audio_reset_voice_queues(audio);
    audio->local_house = 3;
    audio_house_voice(audio, "BUILDING", true, 0, 0);
    EXPECT(audio_queue_length(&audio->queues[0]) == 0);
    /* in a mission speech plays at gSFXVolume */
    audio->local_house = 1;
    audio->in_game = true;
    audio->sfx_volume = 60;
    audio_house_voice(audio, "BUILDING", true, 0, 0);
    audio_frame(audio);
    EXPECT(audio->channels[0].streaming && audio->channels[0].volume == 60);
    audio_free(audio);
    free(audio);
    free(data);
}

/* Write a verbatim track of `samples` samples of `value`. */
static void write_track(const char *path, int samples, int16_t value)
{
    static uint8_t file[0x30000];
    write_file(path, file, make_aud(file, 1, samples, value));
}

/* UpdateMusic 0x458e70 hands part p to Miles and refills part p at once;
   Miles keeps the pointer (MSS32.DLL 0x2000cab0) and mixes later, so the
   first sound heard is the fourth 0x8000-byte part of the track, the one
   written over the first while it waited. Six parts of 0x4000 samples,
   part k holding the value 100 * (k + 1), in chunks of 0x1000 samples. */
static void test_music_reads_refilled_parts(void)
{
    static uint8_t file[12 + 24 * (8 + 0x2000)];
    memset(file, 0, 12);
    size_t cursor = 12;
    for (int chunk = 0; chunk < 24; chunk++) {
        put_u16(file + cursor, 0x2000);
        put_u16(file + cursor + 2, 0x2000);
        put_u32(file + cursor + 4, 0xdeaf);
        for (int i = 0; i < 0x1000; i++) put_u16(file + cursor + 8 + i * 2, (uint16_t)(100 * (chunk / 4 + 1)));
        cursor += 8 + 0x2000;
    }
    write_file("audio_fixture/music/PARTS.AUD", file, cursor);
    GameData *data = make_data();
    Audio *audio = make_audio(data);
    audio_set_music_directory(audio, "audio_fixture/music");
    EXPECT(audio_play_music(audio, "parts"));
    static int16_t mix[2 * 0x4000];
    audio_frame(audio);
    audio_mix(audio, mix, 1);
    int16_t fourth = mix[0];
    audio_frame(audio);
    audio_mix(audio, mix, 0x4000);    /* the rest of the fourth part, then the fifth */
    EXPECT(fourth != 0 && mix[0] == fourth);
    audio_mix(audio, mix, 1);
    EXPECT(mix[0] != fourth && mix[0] != 0);
    /* the values scale with the volume alike, so the fifth part is louder by 5 / 4 */
    EXPECT(mix[0] * 4 / 5 == fourth || mix[0] * 4 / 5 == fourth + 1 || mix[0] * 4 / 5 == fourth - 1);
    audio_free(audio);
    free(audio);
    free(data);
}

/* 0x458cd0 / 0x458e70 / 0x459020 / 0x469870: the gate, the padding of the
   last buffer, the loop, the campaign rotation. */
static void test_music(void)
{
    GameData *data = make_data();
    Audio *audio = make_audio(data);
    write_track("audio_fixture/music/OPTIONS.AUD", 100, 1000);
    write_track("audio_fixture/music/arakatak.aud", 100, 3000);
    write_track("audio_fixture/music/ATREGAIN.AUD", 100, 5000);
    write_track("audio_fixture/music/HARK_BAT.AUD", 100, 7000);
    audio_set_music_directory(audio, "audio_fixture/music");
    audio_play_music_file(audio, "options");
    EXPECT(audio->music.file != NULL && audio->music.volume == 100 && audio->music.lengths[0] == 200);
    /* the first buffer: 100 samples, then the zero padding to 0x4000, then the loop */
    static int16_t mix[2 * 0x4000];
    audio_frame(audio);
    audio_frame(audio);
    audio_mix(audio, mix, 0x4000);
    EXPECT(mix[0] != 0 && mix[99 * 2] == mix[0] && mix[100 * 2] == 0 && mix[0x3fff * 2] == 0);
    int16_t track_sample = mix[0];
    /* Miles reads the second buffer only now: UpdateMusic refilled that
       part right after handing it over (the end of the file loops), so the
       track plays again where PlayMusic's own fill had left silence */
    audio_mix(audio, mix, 1);
    EXPECT(mix[0] == track_sample);
    EXPECT(!audio->music_track_ended);                           /* not in a mission */
    /* a skirmish mission: PlayMusicFile refuses, the jukebox's PlayMusic does not */
    audio_set_game(audio, true, false, true);
    audio_stop_music(audio);
    audio_play_music_file(audio, "arakatak");
    EXPECT(audio->music.file == NULL);
    EXPECT(audio_play_music(audio, "arakatak") && audio->music.volume == 0x40);
    for (int i = 0; i < 5; i++) audio_frame(audio);
    EXPECT(!audio->music_track_ended);                           /* loops without asking */
    /* a running campaign mission: the end raises the flag, the pick uses the game's rand */
    audio_set_game(audio, true, true, true);
    audio_play_music_file(audio, "arakatak");
    audio_set_track(audio, "arakatak");
    audio_frame(audio);
    audio_frame(audio);
    EXPECT(audio->music_track_ended);
    Rng rng, copy;
    rng_seed(&rng, 7);
    copy = rng;
    audio_next_track(audio, &rng, 0);
    EXPECT(!audio->music_track_ended && strcmp(audio->music_stem, "ATREGAIN") == 0 && rng.seed != copy.seed);
    audio_set_track(audio, "hark_bat");
    audio->music_track_ended = true;
    audio_next_track(audio, &rng, 1);
    EXPECT(strcmp(audio->music_stem, "arakatak") == 0);
    /* nothing else to pick: the track stays (the original draws for ever) */
    remove("audio_fixture/music/ATREGAIN.AUD");
    audio->music_track_ended = true;
    audio_next_track(audio, &rng, 0);
    EXPECT(strcmp(audio->music_stem, "arakatak") == 0);
    /* a missing file clears the current track */
    audio_play_music_file(audio, "missing");
    EXPECT(audio->music_stem[0] == 0);
    audio_free(audio);
    free(audio);
    free(data);
}

/* With DUNE2000_DATA: every samples.uib id through UpdateSpeech. 257 ids
   stream an AUD, 62 play their SOUND.RS WAV, 8 have neither
   (engine-spec-v2 11-audio/overview.md, tools/decode_audio.py). */
static void test_real_samples(void)
{
    const char *directory = getenv("DUNE2000_DATA");
    if (directory == NULL || directory[0] == 0) return;
    GameData *data = calloc(1, sizeof *data);
    char error[256];
    EXPECT(game_data_load(data, directory, error, sizeof error));
    Audio *audio = calloc(1, sizeof *audio);
    EXPECT(audio_init(audio, data, directory, 0) && audio->effects.count == 57);
    int streamed = 0, cached = 0, neither = 0;
    for (int id = 0; id < (int)data->samples.count; id++) {
        audio->tick = (uint32_t)id + 1;    /* a new tick each time: the 16 slots are reused */
        audio_reset_voice_queues(audio);
        audio_queue_voice(audio, id, true, 0, 0);
        audio_frame(audio);
        if (audio->channels[0].streaming && audio->channels[0].sound == id) streamed++;
        else if (audio->speech_from_cache && audio->channels[0].busy && audio->channels[0].sound == id) cached++;
        else neither++;
    }
    EXPECT(streamed == 257 && cached == 62 && neither == 8);
    audio_free(audio);
    free(audio);
    game_data_free(data);
    free(data);
}

/* Mix `step` frames at a time while the drain holds; returns the frames mixed. */
static int run_drain(Audio *audio, SpeechDrainStage *stage, int16_t *mix, int step)
{
    int frames = 0;
    for (int i = 0; i < 1000 && audio_continue_speech_drain(audio, stage); i++) {
        audio_mix(audio, mix, step);
        frames += step;
    }
    return frames;
}

/* GameLoop's drain after the outcome voice (0x431a37..0x431a6d) and the
   busy loop `while (gSpeechPlaying) UpdateSpeech();` it is made of. */
static void test_speech_drain(void)
{
    GameData *data = make_data();
    Audio *audio = make_audio(data);
    static int16_t mix[2 * 4096];
    SpeechDrainStage stage = SPEECH_DRAIN_IDLE;
    /* nothing speaks: the first UpdateSpeech starts the outcome voice and
       the spinning loop hands Miles both buffers at once */
    audio_queue_voice(audio, 21, true, 0, 0);
    EXPECT(audio_begin_speech_drain(audio, &stage) && stage == SPEECH_DRAIN_FIRST_WAIT);
    EXPECT(audio->speech_playing && audio->speech_stream.loaded[0] && audio->speech_stream.loaded[1]);
    /* the hold lasts as long as the voice: 3 x 0x400 samples */
    int frames = run_drain(audio, &stage, mix, 256);
    EXPECT(!audio->speech_playing && stage == SPEECH_DRAIN_IDLE && frames >= 3 * 0x400 && frames < 3 * 0x400 + 2 * 256);
    /* a voice already speaking: the first wait lets it end, the second
       UpdateSpeech starts the outcome voice and the second wait plays it */
    audio_queue_voice(audio, 3, true, 0, 1);
    audio_frame(audio);
    EXPECT(audio->speech_playing && audio->speech_from_cache && audio->channels[0].sound == 3);
    audio_queue_voice(audio, 21, true, 0, 0);
    EXPECT(audio_begin_speech_drain(audio, &stage) && audio->channels[0].sound == 3);
    while (audio->channels[0].sound == 3 && audio_continue_speech_drain(audio, &stage)) audio_mix(audio, mix, 16);
    EXPECT(stage == SPEECH_DRAIN_SECOND_WAIT && audio->speech_playing && audio->channels[0].sound == 21);
    frames = run_drain(audio, &stage, mix, 256);
    EXPECT(!audio->speech_playing && audio_queue_length(&audio->queues[0]) == 0 && frames >= 3 * 0x400 - 256);
    /* nothing to say: no hold at all */
    EXPECT(!audio_begin_speech_drain(audio, &stage) && stage == SPEECH_DRAIN_IDLE);
    /* the rig's instant speech: the requests are taken and the drain is over at once */
    audio->instant_speech = true;
    audio_queue_voice(audio, 21, true, 0, 0);
    audio_queue_voice(audio, 22, true, 0, 1);
    EXPECT(!audio_begin_speech_drain(audio, &stage) && stage == SPEECH_DRAIN_IDLE);
    EXPECT(audio_queue_length(&audio->queues[0]) == 0 && audio_queue_length(&audio->queues[1]) == 0 && !audio->speech_playing);
    audio_free(audio);
    free(audio);
    free(data);
}

int main(void)
{
    test_enter_output_directory();
    test_decode_ima();
    test_sound_rs();
    test_cache_and_channels();
    test_speech();
    test_speech_drain();
    test_music();
    test_music_reads_refilled_parts();
    test_real_samples();
    return 0;
}
