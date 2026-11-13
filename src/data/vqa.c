#include "data/vqa.h"

#include <stdlib.h>
#include <string.h>

#define COMMAND_CAPACITY (1u << 20)

static uint32_t read_be32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
static uint16_t read_le16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

/* ---- LCW ---- */

static bool copy_back(uint8_t *destination, size_t written, size_t from, size_t count, size_t capacity)
{
    if (from >= written || written + count > capacity) return false;
    for (size_t k = 0; k < count; k++) destination[written + k] = destination[from + k];    /* overlapping on purpose */
    return true;
}

size_t lcw_decompress(const uint8_t *source, size_t source_size, uint8_t *destination, size_t capacity)
{
    size_t in = 0, out = 0;
    bool relative = source_size > 0 && source[0] == 0;
    if (relative) in = 1;
    while (in < source_size) {
        uint8_t command = source[in++];
        if ((command & 0x80) == 0) {
            /* short back reference relative to the output end */
            if (in >= source_size) return 0;
            size_t count = ((command & 0x70u) >> 4) + 3;
            size_t distance = ((command & 0x0fu) << 8) | source[in++];
            if (distance > out || !copy_back(destination, out, out - distance, count, capacity)) return 0;
            out += count;
        } else if ((command & 0x40) == 0) {
            size_t count = command & 0x3fu;
            if (count == 0) break;    /* end of stream */
            if (in + count > source_size || out + count > capacity) return 0;
            memcpy(destination + out, source + in, count);
            in += count;
            out += count;
        } else if (command == 0xfe) {
            if (in + 3 > source_size) return 0;
            size_t count = read_le16(source + in);
            uint8_t value = source[in + 2];
            in += 3;
            if (out + count > capacity) return 0;
            memset(destination + out, value, count);
            out += count;
        } else {
            size_t count;
            if (command == 0xff) {
                if (in + 2 > source_size) return 0;
                count = read_le16(source + in);
                in += 2;
            } else {
                count = (command & 0x3fu) + 3;
            }
            if (in + 2 > source_size) return 0;
            size_t position = read_le16(source + in);
            in += 2;
            size_t from = relative ? out - position : position;
            if ((relative && position > out) || !copy_back(destination, out, from, count, capacity)) return 0;
            out += count;
        }
    }
    return out;
}

/* ---- blocks ---- */

typedef struct BlockCursor {
    VqaMovie *movie;
    int position;            /* block index on the picture */
    int total;
} BlockCursor;

static void write_block(BlockCursor *cursor, unsigned entry, int times, bool transparent)
{
    VqaMovie *movie = cursor->movie;
    int columns = movie->width / movie->block_width;
    size_t entry_size = (size_t)movie->block_width * (size_t)movie->block_height * 2;
    for (int t = 0; t < times && cursor->position < cursor->total; t++, cursor->position++) {
        if ((entry + 1) * entry_size > movie->codebook_size) continue;
        const uint8_t *source = movie->codebook + entry * entry_size;
        int bx = cursor->position % columns, by = cursor->position / columns;
        for (int y = 0; y < movie->block_height; y++) {
            uint16_t *row = movie->pixels + (size_t)(by * movie->block_height + y) * (size_t)movie->width + (size_t)bx * (size_t)movie->block_width;
            for (int x = 0; x < movie->block_width; x++) {
                uint16_t value = read_le16(source + (size_t)(y * movie->block_width + x) * 2);
                if (transparent && (value & 0x8000)) continue;
                row[x] = value;
            }
        }
    }
}

/* 0x488c20: one 16-bit command per step, the top three bits select it. */
static void run_commands(VqaMovie *movie, const uint8_t *commands, size_t size)
{
    BlockCursor cursor = {movie, 0, (movie->width / movie->block_width) * (movie->height / movie->block_height)};
    size_t i = 0;
    while (i + 1 < size && cursor.position < cursor.total) {
        uint16_t command = read_le16(commands + i);
        i += 2;
        unsigned value = command & 0x1fffu;
        switch (command & 0xe000u) {
        case 0x0000: cursor.position += (int)(value & 0xffu); break;                          /* skip */
        case 0x2000: write_block(&cursor, value & 0xffu, (int)((value >> 7) & 0x3eu) + 2, false); break;
        case 0x4000: {                                                                           /* one block, then byte indexes */
            int count = (int)((value >> 7) & 0x3eu) + 2;
            write_block(&cursor, command & 0xffu, 1, false);
            for (int k = 0; k < count && i < size; k++) write_block(&cursor, commands[i++], 1, false);
            break;
        }
        case 0x6000: write_block(&cursor, value, 1, false); break;
        case 0x8000: write_block(&cursor, value, 1, true); break;
        case 0xa000: if (i < size) write_block(&cursor, value, commands[i++], false); break;
        case 0xc000: if (i < size) write_block(&cursor, value, commands[i++], true); break;
        default: break;     /* 0xe000: the word is consumed, the destination stays (no shipped film) */
        }
    }
}

/* ---- chunks ---- */

static bool load_codebook(uint8_t **buffer, size_t *size, const uint8_t *data, size_t length, bool compressed)
{
    size_t capacity = 1u << 19;
    uint8_t *target = malloc(capacity);
    if (target == NULL) return false;
    size_t written = compressed ? lcw_decompress(data, length, target, capacity) : (length <= capacity ? length : 0);
    if (!compressed && written) memcpy(target, data, written);
    free(*buffer);
    *buffer = target;
    *size = written;
    return written > 0;
}

static void decode_frame(VqaMovie *movie, const uint8_t *body, size_t size)
{
    size_t at = 0;
    while (at + 8 <= size) {
        const uint8_t *tag = body + at;
        size_t length = read_be32(body + at + 4);
        const uint8_t *data = body + at + 8;
        if (at + 8 + length > size) break;
        if (memcmp(tag, "CBFZ", 4) == 0 || memcmp(tag, "CBF0", 4) == 0) {
            load_codebook(&movie->codebook, &movie->codebook_size, data, length, tag[3] == 'Z');
        } else if (memcmp(tag, "VPRZ", 4) == 0 || memcmp(tag, "VPTZ", 4) == 0) {
            size_t commands = lcw_decompress(data, length, movie->scratch, movie->scratch_capacity);
            run_commands(movie, movie->scratch, commands);
        } else if (memcmp(tag, "VPTR", 4) == 0 || memcmp(tag, "VPRR", 4) == 0) {
            run_commands(movie, data, length);
        }
        at += 8 + length + (length & 1);
    }
}

static void decode_sound(VqaMovie *movie, const uint8_t *data, size_t length)
{
    int samples = (int)length * 2;
    if (movie->audio_samples + samples > movie->audio_capacity) {
        int capacity = movie->audio_samples + samples + 4096;
        int16_t *grown = realloc(movie->audio, sizeof *grown * (size_t)capacity);
        if (grown == NULL) return;
        movie->audio = grown;
        movie->audio_capacity = capacity;
    }
    ima_decode(&movie->ima, data, length, movie->audio + movie->audio_samples);
    movie->audio_samples += samples;
}

bool vqa_open(const char *path, VqaMovie *out)
{
    memset(out, 0, sizeof *out);
    if (!file_bytes_read(path, &out->file)) return false;
    const uint8_t *b = out->file.bytes;
    if (out->file.size < 12 + 8 + 42 || memcmp(b, "FORM", 4) != 0 || memcmp(b + 8, "WVQA", 4) != 0 || memcmp(b + 12, "VQHD", 4) != 0) {
        vqa_close(out);
        return false;
    }
    const uint8_t *header = b + 20;
    out->frame_count = read_le16(header + 4);
    out->width = read_le16(header + 6);
    out->height = read_le16(header + 8);
    out->block_width = header[10];
    out->block_height = header[11];
    out->fps = header[12] > 0 ? header[12] : 15;
    out->audio_rate = (read_le16(header + 2) & 1) ? read_le16(header + 24) : 0;
    if (out->width <= 0 || out->height <= 0 || out->block_width <= 0 || out->block_height <= 0) {
        vqa_close(out);
        return false;
    }
    out->pixels = calloc((size_t)out->width * (size_t)out->height, sizeof *out->pixels);
    out->scratch_capacity = COMMAND_CAPACITY;
    out->scratch = malloc(out->scratch_capacity);
    out->offset = 12;
    if (out->pixels == NULL || out->scratch == NULL) {
        vqa_close(out);
        return false;
    }
    return true;
}

bool vqa_next_frame(VqaMovie *movie)
{
    movie->audio_samples = 0;
    const uint8_t *b = movie->file.bytes;
    while (movie->offset + 8 <= movie->file.size) {
        const uint8_t *tag = b + movie->offset;
        size_t length = read_be32(b + movie->offset + 4);
        const uint8_t *data = b + movie->offset + 8;
        if (movie->offset + 8 + length > movie->file.size) return false;
        movie->offset += 8 + length + (length & 1);
        if (memcmp(tag, "SN2J", 4) == 0) {
            /* Sn2jChunk 0x4a7dc0 -> SetImaState 0x4ac586: u16 index times 32, u32 predictor */
            if (length >= 6) {
                movie->ima.step_index = read_le16(data) >> 5;
                if (movie->ima.step_index > 88) movie->ima.step_index = 88;
                movie->ima.predictor = (int32_t)((uint32_t)data[2] | ((uint32_t)data[3] << 8) | ((uint32_t)data[4] << 16) |
                                                 ((uint32_t)data[5] << 24));
            }
        } else if (memcmp(tag, "SND2", 4) == 0) {
            decode_sound(movie, data, length);
        } else if (memcmp(tag, "VQFL", 4) == 0) {
            /* the codebook of this frame (the VQFR follows in the same frame) */
            if (length >= 8) {
                size_t inner = read_be32(data + 4);
                if (inner + 8 <= length) {
                    load_codebook(&movie->pending_codebook, &movie->pending_size, data + 8, inner, data[3] == 'Z');
                }
            }
        } else if (memcmp(tag, "VQFR", 4) == 0) {
            if (movie->pending_codebook != NULL) {
                free(movie->codebook);
                movie->codebook = movie->pending_codebook;
                movie->codebook_size = movie->pending_size;
                movie->pending_codebook = NULL;
                movie->pending_size = 0;
            }
            decode_frame(movie, data, length);
            movie->frame++;
            return true;
        }
    }
    return false;
}

long vqa_frame_due(int frame, int fps)
{
    return fps > 0 ? (long)frame * 60 / fps : 0;
}

long vqa_sound_clock(long played_samples, int rate)
{
    if (played_samples < 0 || rate <= 0) return 0;
    return played_samples * 60 / rate;
}

void vqa_close(VqaMovie *movie)
{
    file_bytes_free(&movie->file);
    free(movie->codebook);
    free(movie->pending_codebook);
    free(movie->scratch);
    free(movie->pixels);
    free(movie->audio);
    memset(movie, 0, sizeof *movie);
}
