/* GAMESFX\SOUND.RS (spec 5.3): a directory of plain RIFF WAVE effects. */
#ifndef DUNE2000_DATA_SOUND_RS_H
#define DUNE2000_DATA_SOUND_RS_H

#include "data/aud.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SOUND_RS_MAX_ENTRIES 128
#define SOUND_RS_NAME 32

typedef struct SoundRsEntry {
    char name[SOUND_RS_NAME];   /* e.g. "BUTTON1.WAV" */
    uint32_t offset, size;
} SoundRsEntry;

typedef struct SoundRs {
    uint8_t *bytes;
    size_t size;
    SoundRsEntry entries[SOUND_RS_MAX_ENTRIES];
    int count;
} SoundRs;

bool sound_rs_parse(const uint8_t *bytes, size_t size, SoundRs *out);
bool sound_rs_load(const char *path, SoundRs *out);
void sound_rs_free(SoundRs *archive);

/* Find an entry by stem ("button1" matches "BUTTON1.WAV"), -1 when absent. */
int sound_rs_find(const SoundRs *archive, const char *stem);

/* Decode a RIFF WAVE entry (8 or 16-bit PCM, mono) to 16-bit PCM. */
bool sound_rs_decode(const SoundRs *archive, int entry, PcmSound *out);

#endif
