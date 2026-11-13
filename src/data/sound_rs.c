#include "data/sound_rs.h"
#include "data/file_bytes.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static uint16_t read_u16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t read_u32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

bool sound_rs_parse(const uint8_t *bytes, size_t size, SoundRs *out)
{
    memset(out, 0, sizeof *out);
    if (size < 4) return false;
    uint32_t directory_size = read_u32(bytes);
    if (4 + (size_t)directory_size > size) return false;
    size_t cursor = 4;
    while (cursor < 4 + directory_size && out->count < SOUND_RS_MAX_ENTRIES) {
        size_t name_end = cursor;
        while (name_end < size && bytes[name_end] != 0) name_end++;
        if (name_end + 9 > size) return false;
        SoundRsEntry *entry = &out->entries[out->count];
        size_t length = name_end - cursor;
        if (length >= SOUND_RS_NAME) length = SOUND_RS_NAME - 1;
        memcpy(entry->name, bytes + cursor, length);
        entry->name[length] = 0;
        entry->offset = read_u32(bytes + name_end + 1);
        entry->size = read_u32(bytes + name_end + 5);
        if ((size_t)entry->offset + entry->size > size) return false;
        out->count++;
        cursor = name_end + 9;
    }
    out->bytes = malloc(size);
    if (out->bytes == NULL) return false;
    memcpy(out->bytes, bytes, size);
    out->size = size;
    return true;
}

bool sound_rs_load(const char *path, SoundRs *out)
{
    FileBytes file;
    if (!file_bytes_read(path, &file)) return false;
    bool ok = sound_rs_parse(file.bytes, file.size, out);
    file_bytes_free(&file);
    return ok;
}

void sound_rs_free(SoundRs *archive)
{
    free(archive->bytes);
    memset(archive, 0, sizeof *archive);
}

int sound_rs_find(const SoundRs *archive, const char *stem)
{
    /* OpenSoundRs (0x457a80) pushes every node at the head of its list, so
       FindSoundRsEntry (0x457be0) meets the directory from its last entry
       to its first: a name given twice resolves to the last one. The node
       name is the entry name without its last four characters
       (0x457b88), compared with _stricmp. */
    for (int i = archive->count - 1; i >= 0; i--) {
        const char *name = archive->entries[i].name;
        size_t length = strlen(name);
        if (length < 4) continue;    /* the original would write before the copy */
        size_t n = 0;
        while (n < length - 4 && stem[n] != 0 && toupper((unsigned char)stem[n]) == toupper((unsigned char)name[n])) n++;
        if (n == length - 4 && stem[n] == 0) return i;
    }
    return -1;
}

bool sound_rs_decode(const SoundRs *archive, int entry, PcmSound *out)
{
    memset(out, 0, sizeof *out);
    if (entry < 0 || entry >= archive->count) return false;
    const uint8_t *wave = archive->bytes + archive->entries[entry].offset;
    size_t size = archive->entries[entry].size;
    if (size < 12 || memcmp(wave, "RIFF", 4) != 0 || memcmp(wave + 8, "WAVE", 4) != 0) return false;
    size_t cursor = 12;
    int channels = 1, bits = 16, rate = 22050;
    while (cursor + 8 <= size) {
        uint32_t chunk_size = read_u32(wave + cursor + 4);
        const uint8_t *chunk = wave + cursor + 8;
        if (cursor + 8 + chunk_size > size) chunk_size = (uint32_t)(size - cursor - 8);
        if (memcmp(wave + cursor, "fmt ", 4) == 0 && chunk_size >= 16) {
            channels = read_u16(chunk + 2);
            rate = (int)read_u32(chunk + 4);
            bits = read_u16(chunk + 14);
        } else if (memcmp(wave + cursor, "data", 4) == 0) {
            size_t frames = bits == 8 ? chunk_size / (size_t)channels : chunk_size / 2 / (size_t)channels;
            out->samples = calloc(frames * (size_t)channels + 1, sizeof *out->samples);
            if (out->samples == NULL) return false;
            for (size_t i = 0; i < frames * (size_t)channels; i++) {
                out->samples[i] = bits == 8 ? (int16_t)((chunk[i] - 128) << 8) : (int16_t)read_u16(chunk + i * 2);
            }
            out->frame_count = frames;
            out->channels = channels;
            out->sample_rate = rate;
            return true;
        }
        cursor += 8 + chunk_size + (chunk_size & 1);
    }
    return false;
}
