# Coverage v2: audio (area 11)

Comparison of the port with `engine-spec-v2/11-audio/` (`sample-manager.md`,
`sound-rs.md`, `positional.md`, `speech.md`, `music.md`, `ima-adpcm.md`),
2026-11-13. One row per start of the area's `scope.tsv` (57: 41 functions
and 16 pieces of DecodeIma). Status words: **EXACT**, **FIXED**,
**MISSING->ADDED**, **DIFFERENT-kept** (reason given; listed in
`docs/KNOWN-DIFFERENCES.md`), **N/A-in-port**.

The Miles Sound System calls are imports. The port models them in
`src/audio/audio.c`: a channel is "playing" (`AIL_sample_status & 4`)
while its WAV or its stream holds samples; a stream has two buffers that
`AIL_sample_buffer_ready` names in turn once played and that
`AIL_load_sample_buffer` points at without a copy (read from MSS32.DLL
on 2026-11-13: it keeps the pointer and length, 0x2000cab0 / 0x2000e9f0);
the mixer adds the channels at the volume and pan the game passes. The
rest of the model is listed in KNOWN-DIFFERENCES ("the Miles model",
awaiting decision as a port-only substitute for Miles). Fatal paths (Error_412d70 ends the program) are not reproduced
and are listed there too ("fatal paths of the sound code").

## Summary

| Status | Starts |
|--------|-------:|
| EXACT | 8 |
| FIXED | 14 |
| MISSING->ADDED | 15 |
| DIFFERENT-kept | 2 |
| N/A-in-port | 18 |
| **Total** | **57** |

The port's sound code was a whole-file mixer: every sample decoded once
and cached for ever, speech and music played as complete PCM, the voice
queue drained whenever channel 0 was free. It now follows the
transcription: the sixteen 64 KB cache slots with CacheSample's
least-recently-used rule and its give-up quirk, PlaySampleOnChannel's
stop / cache / start order, the speech streamer with its 64 KB file
buffer, its two 0x8000-byte halves and the `gSpeechPlaying` flag, the
music streamer with three 0x8000-byte buffers, the zero-padded last
buffer, the loop at offset 12 and `gTrackEnded`, PlayMusicFile's refusal
in a skirmish, DecodeIma's output-byte count with the odd last nibble.

## SOUND.RS

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x457a80 | OpenSoundRs | `src/data/sound_rs.c:11` `sound_rs_parse`, `src/audio/audio.c:155` `audio_init` | DIFFERENT-kept | Same layout walk (dword size, entries until `4 + size`). Read once at start-up instead of before the first cache fill; the archive is found ignoring case. A missing archive leaves the effects silent instead of ending the program (KNOWN-DIFFERENCES "fatal paths of the sound code"). |
| 0x457be0 | FindSoundRsEntry | `src/data/sound_rs.c:55` `sound_rs_find` | FIXED | The list runs from the last directory entry to the first, so a duplicate name resolves to the last (the port took the first); the node name is the entry name without its last four characters compared with `_stricmp` (the port stopped at the first '.'). |
| 0x457c20 | ReadSoundRsEntry | `src/data/sound_rs.c:73` `sound_rs_decode` | EXACT | Seek to the absolute offset, `size` bytes. The port decodes the RIFF WAVE for its mixer (Miles parses it in the original). |

## Sample manager

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x457cc0 | ISampleManager constructor | `src/audio/audio.c:124` `reset_sample_manager`, `:155` `audio_init` | FIXED | Six channels with id / slot -1, pan and volume 0x40 (the port started at volume 0 and kept no slot). The wave-out device and the no-device quirk are platform: N/A (SDL opens the device). |
| 0x457e00 | AllocSampleCache | `src/audio/audio.c:124` | MISSING->ADDED | Sixteen slots, id -1, last use 0 (the port cached every sound without limit). The 64 KB speech buffers are fields of `Audio`. |
| 0x457e60 | FreeSampleCache | `src/audio/audio.c:124`, `:174` `audio_free` | MISSING->ADDED | |
| 0x457eb0 | LoadSampleCache | `src/audio/audio.c:183` `load_sample_cache` | MISSING->ADDED | Slot range, the SOUND.RS look-up by the sample's file name, id and tick stamped. The size error (`>= 0x10000`) ends the program in the original; the port refuses the sound (KNOWN-DIFFERENCES). Its uninitialised `%s` is part of that fatal message: N/A. |
| 0x457fa0 | CacheSample | `src/audio/audio.c:201` `cache_sample` | MISSING->ADDED | Same id first, then a free slot, then playing channels' slots stamped with the tick and the oldest slot strictly before the tick replaced (lowest index on a tie). Faithful quirk kept: a playing channel whose slot is out of 0..15 (channel 0 streaming speech with slot -1) gives up and the sound is dropped. |
| 0x458090 | PlaySampleOnChannel | `src/audio/audio.c:231` `play_sample_on_channel` | MISSING->ADDED | Stop / end / init first (the old sound stops even when the cache then fails), CacheSample mode 0, id and slot recorded, pan and volume set; the rate is only stored (the WAV's own rate plays). |
| 0x458130 | PlaySample | `src/audio/audio.c:251` `audio_play_sample` | FIXED | `last` raised to `first`, both below 6; the quietest by the Miles volume as a byte starting at 0xff; mode 1 never, mode 0 always, other modes only when quieter. It now plays through CacheSample (the port played any decoded file and stamped the speech repeat-delay table on every play, removed). |
| 0x458250 | SetChannelParams | `src/audio/audio.c:231` | EXACT | Position 0, pan and volume applied with the sound. |
| 0x4582b0 | SetChannelRecord | `src/audio/audio.c:231` | N/A-in-port | The record's position, rate and the two unread fields are not kept; pan and volume are the channel's. |
| 0x458300 | ReleaseSampleManager | `src/audio/audio.c:140` `audio_shutdown_for_movie` | MISSING->ADDED | Called around a film (below) and at exit through `audio_free`. |
| 0x458320 | StopAllChannels | `src/audio/audio.c:124` | MISSING->ADDED | Every channel ended (`channel_init`). |
| 0x458340 | EndChannel | `src/audio/audio.c:112` `channel_init` | EXACT | |
| 0x458370 | InitSound | `src/audio/audio.c:155`, `:148` `audio_restart_after_movie` | FIXED | The movie widget's InitSound after a film (0x475c44) now starts a new sample manager (empty cache, channels reset); the Miles preferences are platform: N/A. |
| 0x4583b0 | ShutdownSound | `src/audio/audio.c:140`, `:174` | FIXED | Before a film: StopMusic, StopAllChannels, a released manager (the port only silenced the music). |
| 0x458410 | IsSamplePlaying | `src/audio/audio.c:278` `audio_sample_playing` | FIXED | Any channel playing the id (the port tested its own busy flag; channel 0's stream counts now). The callers are UpdateUnit's two sounds (`SOUND_EFFECT_IF_SEEN`). |

## Positional sound

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x458460 | PlayPositionalSound | `src/audio/audio.c:287` `audio_play_effect_at`, `:631` `audio_update` | FIXED | Half view `(width / 2) / 32`, centre `viewX / 32 + half` (signed), cells as bytes, all arithmetic unsigned as in the binary; the view size is passed in (the port used fixed 15 x 11 tiles). Pan only outside the view, at least 0x10, mirrored right; volume 50 inside, else `35 - dist * 35 / mapWidth` (at least 5); `* gSFXVolume / 100`; channels 1..5 mode 2. An id with no SOUND.RS entry plays nothing (the port played the speech AUD of an id as an effect). Faithful quirk: the map width scales both axes. |

## Speech

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x4585c0 | ClearSpeechQueues | `src/audio/audio.c:345` | EXACT | |
| 0x4585e0 | SpeechQueueEmpty | `src/audio/audio.c:324` `queue_empty` | DIFFERENT-kept | Same test; the priority error ends the program, the port ignores a priority of 2 or more in PlaySpeech (KNOWN-DIFFERENCES "fatal paths of the sound code"). |
| 0x458620 | AllSpeechQueuesEmpty | `src/audio/audio.c:330` | MISSING->ADDED | Was written out at each use. |
| 0x458640 | SpeechQueued | `src/audio/audio.c:353` `queued_in_ring` | EXACT | |
| 0x4586b0 | QueueSpeech | `src/audio/audio.c:362` `enqueue` | EXACT | Four entries per ring. |
| 0x458710 | DequeueSpeech | `src/audio/audio.c:371` `dequeue` | MISSING->ADDED | Ring 1 first (was inside the port's queue driver). |
| 0x458760 | PlaySpeech | `src/audio/audio.c:383` `audio_queue_voice` | FIXED | `lastPlayed_8` is now written only here (the port also stamped it on every sample played); the money-tick and urgent tests read channel 0's Miles status, which includes the speech stream. The never-written `+8` of a sample entry reads as 0 in the port (UNVERIFIED heap content; KNOWN-DIFFERENCES). |
| 0x458840 | PlayHouseSpeech | `src/audio/audio.c:412` `audio_house_voice` | FIXED | House 0 / 1 / 2 give S_ / H_ / O_; another house plays nothing (the port played the S_ voice). Used by `audio_announce`, PlayUISample's outcome voices and the GAMELOADED voice after a load (the port queued the key `GAMELOADED`, which does not exist). |
| 0x4588c0 | ResetSpeech | `src/audio/audio.c:345` `audio_reset_voice_queues` | FIXED | Also clears the half index and `gSpeechPlaying` (the port kept its playing state); called at mission start, load and mission end. |
| 0x4588e0 | FillSpeechBuffer | `src/audio/audio.c:423` `fill_speech_buffer` | MISSING->ADDED | Chunk walk over the 64 KB file buffer: the magic test, raw copy when `in == out`, DecodeIma otherwise, stop at exactly 0x8000 bytes or the end of the data. A chunk crossing the half is written past it in the original; the port stops at the end of the 64 KB block (no shipped file; KNOWN-DIFFERENCES). `gSpeechChunkLen` (written, never read) is not kept. |
| 0x4589e0 | UpdateSpeech | `src/audio/audio.c:475` `update_speech`, `:791` `audio_frame` | MISSING->ADDED | One sample at a time under `gSpeechPlaying`, channel 0 re-initialised (what played there stops), `GameSFX\<file>.WAV` with the AUD extension after the first '.', one read of at most 64 KB (faithful cut), volume gSFXVolume in a mission or 100, the SOUND.RS fallback on channel 0 (mode 0) and the missing-sample quirk (channel 0 stopped, nothing plays). One buffer per call when Miles has one free. Runs once per frame in the game and the menus (the port drove the queue from the mixer). GameLoop's drain after the outcome voice holds the program (decision 25, `audio_begin_speech_drain`). |
| 0x4874a0 | PlayUnitResponse | `src/audio/audio.c:593` `audio_unit_response` | FIXED | Rank `+0xa4` unsigned with `>=` from 0 (was signed from -1); the variant from the world tick at the call (was the tick of the previous audio update); house 3 or more plays nothing instead of ending the program. |

## Music

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x458c00 | FillMusicBuffer | `src/audio/audio.c:672` `fill_music_buffer` | MISSING->ADDED | The buffer cleared, then 8-byte headers read from the file, the magic test, raw chunks read straight into the buffer, IMA chunks read into the 0x2000-byte chunk buffer and decoded from it (the odd last nibble is a stale byte of that buffer, faithful), stop at exactly 0x8000 bytes or the end of the file. The original overruns the chunk buffer for chunks above 0x2000 bytes (none ship). |
| 0x458cd0 | PlayMusic | `src/audio/audio.c:700` `audio_play_music` | FIXED | Opens the track (the old one is closed only when the new one opens), volume 0x40, the header skipped, the IMA state cleared, three buffers filled. The port decoded the whole file and played it at gCDVolume / 100. |
| 0x458e70 | UpdateMusic | `src/audio/audio.c:774` `update_music` | FIXED | One buffer per call when Miles has one free, always its full 0x8000 bytes (faithful: up to 0.74 s of zero padding at the end of a track), refilled at once; at the end the file seeks to 12 and the same buffer is refilled; `gTrackEnded` only in a running campaign mission. With the buffering the next campaign track starts while about three buffers of the old one were still queued (follows from the code). Miles reads a handed-over part only when it mixes, after the refill, so a track is heard from its fourth part on (2026-11-13, the stream refers to the part instead of copying it). |
| 0x458fb0 | StopMusic | `src/audio/audio.c:761` `audio_stop_music` | EXACT | Closes the file and ends the sample; also at mission end (0x431edd, was missing) and before a film. |
| 0x458ff0 | SetMusicVolume | `src/audio/audio.c:726` `audio_set_music_volume` | MISSING->ADDED | Only while a track is open; GameLoop's gCDVolume after the mission's music and on every change (0x430b8b, 0x430d73) in `src/main.c`. |
| 0x459020 | PlayMusicFile | `src/audio/audio.c:732` `audio_play_music_file` | MISSING->ADDED | Refuses in a mission of a non-campaign game (faithful: no music in a skirmish unless the sound options' list starts a track, which then loops); volume gCDVolume in a mission, 100 in the menus; a failure clears the current track. The CD gate (`g_7908c0`, `g_7908c4`, the CD probe) has no counterpart: N/A. Callers: the mission start (`src/main.c` `start_mission_music`, campaign track or the refused `arakatak`, the name copied to the current track either way), the page stack (`follow_page_music`), NextMusicTrack, the saved-game reader (the port's save holds no track name; KNOWN-DIFFERENCES). |
| 0x4590c0 | StopMusicIfOn | `src/main.c` `follow_page_music` | MISSING->ADDED | Any page other than MAINMENU / SCORE* in the menus stops the music; MAINMENU and SCORE* start their track from the beginning on every change of the top page (OpenPage, ClosePage). The port started them only when the page was opened and never stopped the music. |

NextMusicTrack 0x469870 / PickMusicTrack 0x4698a0 / TrackForHouse 0x469b10
belong to area 8; `audio_next_track` (`src/audio/audio.c:846`) runs every
frame, chooses by the side number (faithful quirk), keeps the case of the
file name for the current track, and sorts the files by name (existing
entry). PlayCDTrack 0x45e610 calls PlayMusic directly (volume 0x40, no
game-type test) and copies the name; StopCDTrack 0x45e5d0 stops and clears
it (`src/main.c` `handle_requests`). PlayUISample 0x45e450 is
`audio_play_ui_sample` (the outcome house voices, else channels 0..5 mode
0 at gSFXVolume in a mission, 100 in the menus; the port used 100 always).
FindSampleId 0x4760c0 answers 0 for an unknown key (`audio_sound_id`; the
port answered -1).

## IMA ADPCM

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x4ac540 | InitIma (and GetImaState 0x4ac563) | `src/audio/audio.c:475`, `:700` (predictor and index cleared) | EXACT | GetImaState has no caller. The two unread fields are not kept. |
| 0x4ac586 | SetImaState | `src/data/vqa.c` (movie player) | N/A-in-port | Only the movie player calls it (area 13). |
| 0x4ac5a0 | DecodeIma | `src/data/aud.c:33` `ima_decode_bytes` | FIXED | The count is output bytes: `count / 2` samples, an odd byte ignored; with an odd sample count the last nibble is the low one of the byte after the chunk (faithful; the port decoded two samples per input byte and so one nibble too many or too few). Tables: the IMA step rule, the same deltas, clamp and index steps as the binary's (proven by `tools/decode_audio.py`). Only 16-bit mono: the other formats return without writing; the port's callers set 16-bit mono as the original's do. |
| 0x4ac5be | piece of DecodeIma | covered by 0x4ac5a0 | N/A-in-port | Not a function. |
| 0x4ac5c8 | piece of DecodeIma | covered by 0x4ac5a0 | N/A-in-port | Not a function (8-bit stereo return). |
| 0x4ac5f0 | piece of DecodeIma | covered by 0x4ac5a0 | N/A-in-port | Not a function (16-bit stereo return). |
| 0x4ac61b | piece of DecodeIma | covered by 0x4ac5a0 | N/A-in-port | Not a function. |
| 0x4ac626 | piece of DecodeIma | covered by 0x4ac5a0 | N/A-in-port | Aligned entry: same samples as a byte-by-byte decode. |
| 0x4ac64c | piece of DecodeIma | covered by 0x4ac5a0 | N/A-in-port | Alignment entry. |
| 0x4ac65c | piece of DecodeIma | covered by 0x4ac5a0 | N/A-in-port | Alignment entry. |
| 0x4ac66c | piece of DecodeIma | covered by 0x4ac5a0 | N/A-in-port | The eight-sample loop. |
| 0x4ac7eb | piece of DecodeIma | covered by 0x4ac5a0 | N/A-in-port | Loop reload. |
| 0x4ac800 | piece of DecodeIma | covered by 0x4ac5a0 | N/A-in-port | Remainder dispatch. |
| 0x4ac8f8 | piece of DecodeIma | covered by 0x4ac5a0 | N/A-in-port | Remainder entry 2. |
| 0x4ac910 | piece of DecodeIma | covered by 0x4ac5a0 | N/A-in-port | Remainder entry 3. |
| 0x4ac92c | piece of DecodeIma | covered by 0x4ac5a0 | N/A-in-port | Remainder entry 4. |
| 0x4ac968 | piece of DecodeIma | covered by 0x4ac5a0 | N/A-in-port | Remainder entry 6. |
| 0x4ac98c | piece of DecodeIma | covered by 0x4ac5a0 | N/A-in-port | Remainder entry 7. |
| 0x4ac9a4 | DecodeIma's jump tables | covered by 0x4ac5a0 | N/A-in-port | Data. |

## Tests

`tests/test_audio.c`: DecodeIma's output-byte count and odd nibble, the
SOUND.RS duplicate rule, the cache (sixteen slots, the same-tick drop, the
least-recently-used replacement, playing slots kept), the channel modes,
positional numbers (the width scaling a vertical distance), the speech
rings, the AUD stream on channel 0, the SOUND.RS fallback, the missing
sample stopping channel 0, the repeat delay stamped by requests only,
house voices, the music's zero-padded buffer and silent unlooped fills,
PlayMusicFile's refusal in a skirmish and the jukebox's PlayMusic, the
campaign rotation. With `DUNE2000_DATA`: all 327 sample ids through
UpdateSpeech give 257 AUD streams, 62 SOUND.RS samples and 8 with neither,
as `tools/decode_audio.py` counts.

## Errata for engine-spec-v2

None found in this area. One reading for `music.md`: since UpdateMusic
refills the buffer it has just handed to Miles, the music only plays from
its start if `AIL_load_sample_buffer` copies the data (or Miles mixes it
before the refill); the port models a copy (UNVERIFIED).
