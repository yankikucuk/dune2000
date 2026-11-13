# Coverage v2: movies (area 13)

Comparison of the port with `engine-spec-v2/13-movies/` (`vqa-format.md`,
`player.md`, `open-and-header.md`, `load-frame.md`, `play.md`,
`decoders.md`, `sound-stream.md`, `buffers.md`, and the platform pages
`sound-handle.md`, `file-io.md`, `display.md`, `blit.md`), 2026-11-13. One
row per start of the area's `scope.tsv` (233). Status words as in
`audio.md`.

The port's film code is `src/data/vqa.c` (the reader and decoder) and the
movie part of `src/main.c` (`start_movie`, `play_movie`, `movie_clock`,
`stop_movie`). Most of the area is the DirectDraw / DirectSound /
multimedia-timer glue, the file object, the buffer rings and the colour
conversion of a 5-6-5 display; they are N/A-in-port (the port reads the
film into memory, shows 5-5-5 through SDL and pushes the sound to the SDL
device), and their defects listed in `overview.md` do not arise.

## Frames and sound against decode_vqa.py

Every film of `source/MOVIES` was decoded with the port (a scratch tool
linked against `libdune2000_core.a`) and its first, middle and last
pictures compared word by word with `tools/decode_vqa.py`'s PNGs
(`engine-spec-v2/build/vqa/`): **43 films, 129 pictures, 0 pixels
differ**. The port's sound of `T_TITL_E` equals `T_TITL_E.wav` sample for
sample (141 120 samples). The scratch tool and its output lived under the
session's scratch directory, outside the repository; the gated test
`tests/test_vqa.c` `test_real_film` decodes the title film with
`DUNE2000_MISSIONS` set.

## Summary

| Status | Starts |
|--------|-------:|
| EXACT | 12 |
| FIXED | 14 |
| MISSING->ADDED | 2 |
| DIFFERENT-kept | 3 |
| N/A-in-port | 202 |
| **Total** | **233** |


## sound-handle.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x4010b0 | SoundPlayedBytes_4010b0 | `src/main.c` `movie_clock`, `src/data/vqa.c` `vqa_sound_clock` | FIXED | The played sound is the movie clock: the port counts the samples it handed to the device minus those still queued (the driver counted the DirectSound play cursor). |
| 0x4011d0 | SoundCallback_4011d0 | - | N/A-in-port | DirectSound driver callback; SDL plays the pushed samples. |
| 0x401280 | SoundOpen_401280 | - | N/A-in-port | DirectSound buffer open (and its "record left in use" quirk). |
| 0x401390 | SoundClose_401390 | - | N/A-in-port | Driver close. |
| 0x4013f0 | SoundStart_4013f0 | - | N/A-in-port | Driver start. |
| 0x4015b0 | SoundQueue_4015b0 | - | N/A-in-port | Driver queue: the port pushes each frame's 1470 samples. |
| 0x401620 | SoundPause_401620 | - | N/A-in-port | Driver pause. |
| 0x401670 | SoundResume_401670 | - | N/A-in-port | Driver resume (returns 0, leaves the pause flag). |
| 0x4016c0 | SoundRelease_4016c0 | - | N/A-in-port | Driver release. |
| 0x401740 | SoundTimerProc_401740 | - | N/A-in-port | Multimedia timer feeding the DirectSound buffer. |
| 0x4018e0 | SoundWriteBlock_4018e0 | - | N/A-in-port | Block write with the wrap quirks 0x401983 / 0x40198d / 0x4019f8 (platform; not reproduced). |
| 0x401a10 | SystemClock_401a10 | - | N/A-in-port | System clock of the driver. |
| 0x401a20 | sub_401a20 | - | N/A-in-port | Driver helper. |

## display.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x40a500 | MovieSoundInit_40a500 | - | N/A-in-port | DirectSound primary buffer at 22050 Hz mono 16-bit; the port's device is opened once (stereo 22050). A failure turns the film sound off in both (option bit 3 / no device). |
| 0x40a650 | MovieSoundShutdown_40a650 | - | N/A-in-port | Movie sound shutdown. |

## blit.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x40a690 | ClippedCopy_40a690 | - | N/A-in-port | Clipped copy of the drawn picture to the shown surface; the port presents `movie_picture` through SDL. |
| 0x40a700 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a709 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a719 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a729 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a738 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a7b1 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a7ba | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a7d0 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a7e6 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a7fd | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a883 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a88c | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a8f1 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a8ff | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a90d | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a91b | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a929 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a937 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a945 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a953 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a961 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a96f | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a97d | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a98b | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a999 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a9a7 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a9b5 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a9c3 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a9d1 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a9df | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a9ed | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40a9fb | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40aa09 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40aa17 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40aa25 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40aa33 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40aa41 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40aa4f | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40aa5d | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40aa6b | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40aa79 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40aa87 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40aa95 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40aaa3 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40aae9 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40aaf2 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40ab6e | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40ab7c | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40ab8a | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40ab98 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40aba6 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40abb4 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40abc2 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40abd0 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40abde | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40abec | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40abfa | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40ac08 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40ac16 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40ac24 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40ac32 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40ac40 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40ac4e | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40ac5c | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40ac6a | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40ac78 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40ac86 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40ac94 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40aca2 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40acb0 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40acbe | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40accc | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40acda | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40ace8 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40acf6 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40ad04 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40ad12 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |
| 0x40ad20 | piece of ClippedCopy | - | N/A-in-port | Piece of ClippedCopy 0x40a690. |

## display.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x40ad50 | Buffer_ctor_40ad50 | - | N/A-in-port | Buffer record. |
| 0x40ad60 | Buffer_dtor_40ad60 | - | N/A-in-port | Buffer record. |

## blit.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x40ad80 | FillSurface_40ad80 | - | N/A-in-port | Surface fill (its height-0 loop never runs in retail). |
| 0x40adb8 | piece of FillSurface | - | N/A-in-port | Piece of FillSurface 0x40ad80. |

## display.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x40ae00 | static initializer (C runtime list 0x4d7 | - | N/A-in-port | Static initializer. |
| 0x40ae10 | SurfaceListInit_40ae10 | - | N/A-in-port | Surface list. |
| 0x40ae20 | SetMovieVideoMode_40ae20 | - | N/A-in-port | Display mode set for the film (16-bit 640 x 400); the port keeps its window. |
| 0x40af20 | ResetVideoMode_40af20 | - | N/A-in-port | Display mode reset. |
| 0x40af50 | MoviePixelLayout_40af50 | - | N/A-in-port | Pixel layout of the movie surfaces. |
| 0x40af60 | SetMoviePalette_40af60 | - | N/A-in-port | Palette path (colour modes 0 / 1). |
| 0x40b000 | SurfaceList_ctor_40b000 | - | N/A-in-port | Surface list. |
| 0x40b020 | SurfaceList_Add_40b020 | - | N/A-in-port | Surface list. |
| 0x40b060 | SurfaceList_Remove_40b060 | - | N/A-in-port | Surface list. |
| 0x40b090 | SurfaceList_Contains_40b090 | - | N/A-in-port | Surface list. |
| 0x40b0c0 | SurfaceList_PixelLayout_40b0c0 | - | N/A-in-port | Pixel format of the display: the port shows 5-5-5, which is format 3 (identity table). |
| 0x40b190 | SurfaceList_Restore_40b190 | - | N/A-in-port | Surface restore. |
| 0x40b1f0 | CheckDDResult_40b1f0 | - | N/A-in-port | DirectDraw result check (prints the object pointer as the code). |
| 0x413700 | Surface_UnlockView_413700 | - | N/A-in-port | Surface view. |
| 0x413740 | static initializer (C runtime list 0x4d7 | - | N/A-in-port | Static initializer. |
| 0x413750 | MovieTimerInit_413750 | - | N/A-in-port | Movie timer. |
| 0x413760 | Timer_ctor_413760 | - | N/A-in-port | Timer record. |
| 0x413770 | Timer_Elapsed_413770 | - | N/A-in-port | Timer (0xffffffff when no time passed). |
| 0x413790 | MovieMs_413790 | - | N/A-in-port | Milliseconds: `platform_ticks_ms`. |
| 0x4137a0 | MovieTicks60_4137a0 | `src/main.c` `movie_clock` | FIXED | The 1/60 s clock without sound: wall time since `movie_clock_ms` (the port counted frames from the start time and caught up by dropping pictures). |
| 0x4137c0 | SurfaceBase_ctor_4137c0 | - | N/A-in-port | Surface record. |
| 0x4137d0 | SurfaceBase_dtor_4137d0 | - | N/A-in-port | Surface record. |
| 0x4137f0 | Surface_SetView_4137f0 | - | N/A-in-port | Surface view. |
| 0x4138a0 | Surface_CreateDD_4138a0 | - | N/A-in-port | DirectDraw surface (overwrites `g_79418c`). |
| 0x413960 | Surface_Init_413960 | - | N/A-in-port | Surface record. |
| 0x4139e0 | Surface_ctor_4139e0 | - | N/A-in-port | Surface record. |
| 0x413a50 | Surface_ctorFlags_413a50 | - | N/A-in-port | Surface record. |
| 0x413ac0 | Surface_dtor_413ac0 | - | N/A-in-port | Surface destructor (loops on a locked surface). |
| 0x413b90 | Surface_Lock_413b90 | - | N/A-in-port | Surface lock. |
| 0x413c80 | Surface_Unlock_413c80 | - | N/A-in-port | Surface unlock. |
| 0x413cf0 | sub_413cf0 | - | N/A-in-port | Surface blit of the present path. |

## player.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x441e40 | MovieLog_441e40 | - | N/A-in-port | Gated log (off in retail). |
| 0x4421c0 | PlayMovie_4421c0 | `src/main.c` `start_movie`, `play_movie`, `stop_movie` | FIXED | Open, the play loop, close; the film shows in the window at 640 x 400 (the display mode change and the height replacement 0x4423f3 are platform). The sample manager is shut down before and restarted after (0x475b18 / 0x475c44, audio.md). |
| 0x4425d0 | MovieGetDrawBuffer_4425d0 | - | N/A-in-port | Event 6: draw buffer lock; the port draws into `movie.pixels`. |
| 0x4425f0 | MovieImageField18_4425f0 | - | N/A-in-port | Image field. |
| 0x442600 | MovieReleaseDrawBuffer_442600 | - | N/A-in-port | Event 7: unlock. |
| 0x442610 | MoviePresentFrame_442610 | `src/main.c` `play_movie` | FIXED | Presents the last shown frame every pass; the drawing buffer (one frame ahead) and the shown picture are separate, as `g_6b2454` / `g_6b2458` are (the port presented the decode buffer). |
| 0x442d80 | ReturnZero | - | N/A-in-port | Stub returning 0. |
| 0x445490 | ResetMovieOptions_445490 | - | N/A-in-port | Option bits (bit 8 the 640 x 400 size, bit 3 sound off when MovieSoundInit failed: the port plays without sound when no device opened). |
| 0x4454d0 | SetMovieOption_4454d0 | - | N/A-in-port | Option bits. |
| 0x4454f0 | ClearMovieOption_4454f0 | - | N/A-in-port | Option bits. |
| 0x445520 | TestMovieOption_445520 | - | N/A-in-port | Option bits. |

## decoders.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x487fa0 | BuildColourTable_487fa0 | - | N/A-in-port | Colour table: format 3 (5-5-5) is the identity, so the 15-bit words are shown as they are. |
| 0x4880c0 | jump table of BuildColourTable_487fa0; c | - | N/A-in-port | Jump table of 0x487fa0. |
| 0x4880d0 | FreeColourTable_4880d0 | - | N/A-in-port | Colour table free (its uninitialised flag quirk does not arise). |
| 0x4880f0 | ConvertCodebook_4880f0 | - | N/A-in-port | Codebook conversion: identity for format 3; the bit-15 quirk never meets a shipped word. |

## display.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x489090 | MovieSurfacesCreate_489090 | - | N/A-in-port | Movie surfaces and display mode. |
| 0x4894b0 | MovieSurfacesFree_4894b0 | - | N/A-in-port | Movie surfaces free. |

## player.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x489550 | PickScreenSize_489550 | - | N/A-in-port | Screen size 640 x 400 (option bit 8). |
| 0x4896d0 | VQAClass_ctor_4896d0 | - | N/A-in-port | Player record (its stale stack draw buffer is never written through). |
| 0x4899b0 | VQAClass_dtor_4899b0 | - | N/A-in-port | Player record. |
| 0x489cb0 | VQAClass_Open_489cb0 | `src/data/vqa.c` `vqa_open` | EXACT | Opens the film, reads the header. |
| 0x489e00 | VQAClass_Play_489e00 | `src/main.c` `play_movie` | FIXED | One PlayStep per pass of the loop; only Escape ends the film (g_79403b; the port also took Enter and a click); a frame number >= 0 is presented. Kept: the port does not pause while the window is inactive (KNOWN-DIFFERENCES). |
| 0x48a130 | VQAClass_Close_48a130 | `src/data/vqa.c` `vqa_close` | EXACT |  |
| 0x48a180 | sub_48a180 | - | N/A-in-port | Helper of the player record. |
| 0x48a190 | VQAClass_GetColourMode_48a190 | - | N/A-in-port | Colour mode getter. |
| 0x48a1a0 | VQAClass_SetDrawArea_48a1a0 | - | N/A-in-port | Draw area. |
| 0x48a240 | VQAClass_SetPixelFormat_48a240 | - | N/A-in-port | Pixel format. |
| 0x48a250 | VQAClass_OnCodebook_48a250 | - | N/A-in-port | Event 3: codebook conversion (identity for 5-5-5). |
| 0x48a280 | VQAClass_GetWidth_48a280 | - | N/A-in-port | Getter. |
| 0x48a290 | VQAClass_GetHeight_48a290 | - | N/A-in-port | Getter. |
| 0x48a2a0 | VQAClass_GetDrawBuffer_48a2a0 | - | N/A-in-port | Getter. |
| 0x48a2b0 | VQAClass_ReleaseDrawBuffer_48a2b0 | - | N/A-in-port | Getter. |

## file-io.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x48a2c0 | Player_FileOp_48a2c0 | - | N/A-in-port | File callback: the port reads the whole film into memory. |
| 0x48a43c | jump table of Player_FileOp_48a2c0 (0x48 | - | N/A-in-port | Jump table and read callback entry. |

## player.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x48a4a0 | VqaAllocCb_48a4a0 | - | N/A-in-port | Allocation callback. |
| 0x48a4e4 | jump table of VqaAllocCb_48a4a0; covered | - | N/A-in-port | Jump table. |
| 0x48a500 | VqaEventCb_48a500 | - | N/A-in-port | Event callback (lock, unlock, codebook). |
| 0x48a590 | sub_48a590 | - | N/A-in-port | Helper. |
| 0x4a0d70 | builds the player's file object at this+ | - | N/A-in-port | File object of the player. |

## file-io.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x4a0d80 | MovieFile_dtor_4a0d80 | - | N/A-in-port | File object. |
| 0x4a0dd0 | MovieFile_Open_4a0dd0 | - | N/A-in-port | File open (ignores a failed status call). |
| 0x4a0ef0 | MovieFile_Close_4a0ef0 | - | N/A-in-port | File close. |
| 0x4a0fa0 | MovieFile_Read_4a0fa0 | - | N/A-in-port | File read (0 on a short read). |
| 0x4a1070 | MovieFile_Seek_4a1070 | - | N/A-in-port | File seek. |
| 0x4a1130 | MovieFile_Size_4a1130 | - | N/A-in-port | File size. |
| 0x4a11b0 | MovieFile_Reset_4a11b0 | - | N/A-in-port | File object reset. |

## open-and-header.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x4a3730 | CopyDefaultConfig_4a3730 | - | N/A-in-port | Default config. |
| 0x4a3750 | VqaOpen_4a3750 | `src/data/vqa.c` `vqa_open` | DIFFERENT-kept | FORM / WVQA, VQHD fields (frames, width, height, block size, frames per second, sound flag and rate). The port reads the header chunks it needs and walks the frames in file order; it does not require VQHD length 0x2a and does not read LINF / CINF / FINF (every shipped film keeps its frames in file order and reads a codebook exactly in its codebook frames, so the result is the same; KNOWN-DIFFERENCES). |
| 0x4a3ef0 | VqaClose_4a3ef0 | `src/data/vqa.c` `vqa_close` | EXACT |  |

## play.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x4a3fa0 | PlayStep_4a3fa0 | `src/main.c` `play_movie` | FIXED | Mode 1: one frame read ahead with its sound, then the frame after the last shown one when it is due (the port read every due frame at once and showed only the latest). |
| 0x4a4540 | SetDrawBuffer_4a4540 | - | N/A-in-port | Draw buffer. |

## open-and-header.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x4a4880 | sub_4a4880 | - | N/A-in-port | Header helper. |
| 0x4a4930 | sub_4a4930 | - | N/A-in-port | Header helper. |
| 0x4a4950 | SetEndFrame_4a4950 | - | N/A-in-port | End frame (the last frame of the film). |
| 0x4a4990 | GetBlockInfo_4a4990 | - | N/A-in-port | Block size getter. |

## play.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x4a49d0 | ShowFrame_4a49d0 | `src/main.c` `play_movie` | FIXED | The frame becomes the shown picture (copied to `movie_picture`). |

## load-frame.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x4a4ba0 | LoadFrame_4a4ba0 | `src/data/vqa.c` `vqa_next_frame`, `src/main.c` `play_movie` | EXACT | One frame ahead; a codebook read in a frame (its VQFL or its VQFR) is that frame's codebook (0x4a4e0f, 0x4a5049). The comment that said "from the next frame" is corrected. |
| 0x4a4e40 | ReadFrameChunks_4a4e40 | `src/data/vqa.c` `vqa_next_frame` | FIXED | SN2J now sets the IMA index and predictor (the port skipped it); SND2, VQFL and VQFR as before. |

## open-and-header.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x4a5860 | sub_4a5860 | - | N/A-in-port | Preload at open. |

## load-frame.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x4a5a30 | IsLinfFrame_4a5a30 | - | N/A-in-port | LIND frame test: with the shipped films a frame is a codebook frame exactly when it reads a codebook, which is what the port goes by. |
| 0x4a62c0 | ReadContainer_4a62c0 | `src/data/vqa.c` `decode_frame` | DIFFERENT-kept | CBFZ, VPRZ, VPTR as the original. The port also takes CBF0 / VPTZ / VPRR and skips other sub-chunks where the original fails the frame (-4); no shipped film has them. |

## open-and-header.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x4a6610 | ReadLinf_4a6610 | - | N/A-in-port | LINF (see 0x4a5a30). |
| 0x4a6760 | ReadLinh_4a6760 | - | N/A-in-port | LINH. |
| 0x4a6790 | ReadLind_4a6790 | - | N/A-in-port | LIND. |
| 0x4a70a0 | ReadCinf_4a70a0 | - | N/A-in-port | CINF: read for the loop code only. |
| 0x4a7200 | ReadCinh_4a7200 | - | N/A-in-port | CINH. |
| 0x4a7230 | ReadCind_4a7230 | - | N/A-in-port | CIND. |
| 0x4a7410 | ReadFinf_4a7410 | - | N/A-in-port | FINF: the port reads the frames in file order, where FINF points. |

## load-frame.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x4a74c0 | LoadCodebookPacked_4a74c0 | `src/data/vqa.c` `load_codebook` | EXACT |  |
| 0x4a7910 | LoadPointers_4a7910 | `src/data/vqa.c` `decode_frame` (VPTR) | EXACT |  |
| 0x4a7950 | LoadPointersPacked_4a7950 | `src/data/vqa.c` `decode_frame` (VPRZ) | EXACT |  |

## sound-stream.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x4a7c40 | Snd2Chunk_4a7c40 | `src/data/vqa.c` `decode_sound` | EXACT | DecodeIma with 4 x length output bytes: two samples per byte, low nibble first. |
| 0x4a7dc0 | Sn2jChunk_4a7dc0 | `src/data/vqa.c` `vqa_next_frame` (SN2J) | MISSING->ADDED | u16 index (times 32) and u32 predictor into the IMA state (SetImaState 0x4ac586). |

## open-and-header.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x4a7e50 | sub_4a7e50 | - | N/A-in-port | Helper. |
| 0x4a7e60 | ChooseDrawers_4a7e60 | `src/data/vqa.c` `run_commands` | EXACT | The run-length drawers by block size (4x4, 4x2); its always -1 result and the overwritten 0x4a8b30 do not matter. |

## play.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x4a8150 | DrawFrame_4a8150 | `src/data/vqa.c` `decode_frame` | EXACT | Draws the pointer stream with the frame's codebook. |
| 0x4a82a0 | FrameTiming_4a82a0 | `src/data/vqa.c` `vqa_frame_due`, `src/main.c` `play_movie` | MISSING->ADDED | A frame is due when the clock reaches (lastShown + 1) * 60 / fps, every 4 ticks at 15 frames/s. |
| 0x4a85f0 | FrameDue_4a85f0 | `src/main.c` `play_movie` | FIXED | No frame is dropped (option bit 2 skips the drop loop); without sound the clock is pulled back to a late frame. The port dropped pictures to catch up. |
| 0x4a87c0 | FramesAhead_4a87c0 | - | N/A-in-port | Frames read ahead: the port reads one. |
| 0x4a8820 | MarkShown_4a8820 | - | N/A-in-port | Shown mark: `movie_shown`. |
| 0x4a8840 | StepBack_4a8840 | - | N/A-in-port | Step back (loop code). |
| 0x4a8860 | DecompressFrame_4a8860 | `src/data/vqa.c` `decode_frame`, `load_codebook` | EXACT | Unpacks the codebook and the VPRZ stream with Decompress (see 0x4ac9d4). |
| 0x4a8a10 | UnpackFrame_4a8a10 | `src/data/vqa.c` `decode_frame` | EXACT |  |
| 0x4a8a60 | PresentFrame_4a8a60 | `src/main.c` `play_movie` | FIXED | See 0x442610. |

## sound-stream.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x4a8b40 | SoundOpen_4a8b40 | - | N/A-in-port | Sound ring open. |
| 0x4a8bf0 | SoundClose_4a8bf0 | - | N/A-in-port | Sound ring close. |
| 0x4a8c40 | SoundStart_4a8c40 | - | N/A-in-port | Sound start (its never-true "opened" test). |
| 0x4a8c70 | SoundPause_4a8c70 | - | N/A-in-port | Sound pause. |
| 0x4a8ca0 | SoundStop_4a8ca0 | - | N/A-in-port | Sound stop. |
| 0x4a8cd0 | SoundFlushStage_4a8cd0 | - | N/A-in-port | Staging copy into the 64 KB ring; the port pushes the frame's samples to the device queue. An empty ring pauses the picture in both (the clock stops with the sound). |
| 0x4a8e70 | SoundFill_4a8e70 | - | N/A-in-port | Ring fill (its discarded offsets and the silence count). |
| 0x4a8fc0 | SoundPlayed_4a8fc0 | `src/main.c` `movie_clock` | FIXED | Played sound for the clock (see 0x4010b0). |

## buffers.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x4a9090 | AllocBuffers_4a9090 | - | N/A-in-port | Codebook and frame rings, unpack buffers (and their double-free quirks). |
| 0x4a9890 | FreeBuffers_4a9890 | - | N/A-in-port | Buffer free. |
| 0x4a9de0 | SetupDraw_4a9de0 | - | N/A-in-port | Draw set-up. |
| 0x4a9f80 | sub_4a9f80 | - | N/A-in-port | Helper. |
| 0x4aa240 | MemReadCb_4aa240 | - | N/A-in-port | Memory read callback. |
| 0x4aa320 | SetClock_4aa320 | - | N/A-in-port | Clock base (start of the film: `movie_clock_ms`, the sound count 0). |
| 0x4aa350 | AddClock_4aa350 | - | N/A-in-port | Clock adjustment (the pull-back without sound is in `play_movie`). |
| 0x4aa360 | GetClock_4aa360 | `src/main.c` `movie_clock` | FIXED | The clock in 1/60 s: the sound clock, or the wall clock without sound. |

## decoders.md

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x4abca0 | DrawBlocksRle4x4_4abca0 | `src/data/vqa.c` `run_commands` | FIXED | Commands 0x0000..0xc000 as the transcription (no shipped 0x8000 / 0xc000); 0xe000 now consumes its word and goes on (the port stopped the stream). Blocks are placed by index, which equals the exact row-end compare because no shipped run crosses a row end. |
| 0x4ac1a0 | DrawBlocksRle4x2_4ac1a0 | `src/data/vqa.c` `run_commands` | FIXED | The 4x2 drawer: same commands; see 0x4abca0. |
| 0x4ac9d4 | Decompress_4ac9d4 | `src/data/vqa.c` `lcw_decompress` | DIFFERENT-kept | All commands and the leading-zero form as the transcription. The port stops at the end of the chunk where the original reads on into the bytes after the codebook chunk until the codebook buffer is full (no shipped CBFZ has the end code); the entries made from those bytes are never drawn, so the pictures are the same. Where the original stops at the limit, the port refuses the stream (never reached with its buffer sizes). |
| 0x4aca50 | tail of Decompress_4ac9d4 (end code | - | N/A-in-port | Tail of 0x4ac9d4, covered by its row. |

## What changed

* **Timing** (FrameTiming 0x4a82a0, FrameDue 0x4a85f0, GetClock 0x4aa360,
  SoundClock 0x401000): the port showed the latest of the frames due by
  the wall clock and so dropped pictures whenever a pass came late. It now
  reads one frame ahead with its sound and presents each frame once the
  movie clock reaches `frame * 60 / fps`; the clock is the film's sound
  played so far, so the picture follows the sound and waits when the
  sound waits. No frame is dropped; without sound the clock is pulled back
  to a late frame.
* **Keys**: only Escape ends a film (`g_79403b`); Enter and a click no
  longer do.
* **SN2J** (0x4a7dc0): the IMA index and predictor are set before each
  frame's sound (the port carried its own state on).
* **Pointer command 0xe000** consumes its word and goes on (the port
  stopped the stream; no film has it).
* **Codebook timing**: the port already used a VQFL's codebook in its own
  frame; its comments said "from the next frame" and are corrected.

## Tests

`tests/test_vqa.c`: LCW in both forms, the block commands, a VQFL
codebook used by its own frame, SN2J setting index and predictor, 0xe000
going on, FrameTiming's due ticks and the sound clock; with
`DUNE2000_MISSIONS` the title film decodes all frames with 1470 samples
each.

## Errata for engine-spec-v2

None found.
