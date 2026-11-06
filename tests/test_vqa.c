/* The VQA reader (spec 4.6): LCW in both modes, the block commands of
   0x488c20, codebook replacement from VQFL and the IMA sound. */
#include "data/vqa.h"
#include "test_support.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t *put_be32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; return p + 4; }
static uint8_t *put_le16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); return p + 2; }
static uint8_t *chunk(uint8_t *p, const char *tag, const uint8_t *data, uint32_t size)
{
    memcpy(p, tag, 4);
    p = put_be32(p + 4, size);
    memcpy(p, data, size);
    p += size;
    if (size & 1) *p++ = 0;
    return p;
}

static void test_lcw(void)
{
    /* absolute: literal "abc", copy 4 from position 0, fill 3 x 'z', end */
    const uint8_t absolute[] = {0x83, 'a', 'b', 'c', 0xc1, 0x00, 0x00, 0xfe, 0x03, 0x00, 'z', 0x80};
    uint8_t out[32];
    size_t n = lcw_decompress(absolute, sizeof absolute, out, sizeof out);
    EXPECT(n == 10 && memcmp(out, "abcabcazzz", 10) == 0);
    /* relative (leading 0): literal "xy", short back reference distance 2 count 3, long copy 3 from 5 back */
    const uint8_t relative[] = {0x00, 0x82, 'x', 'y', 0x00, 0x02, 0xc0, 0x05, 0x00, 0x80};
    n = lcw_decompress(relative, sizeof relative, out, sizeof out);
    EXPECT(n == 8 && memcmp(out, "xyxyxxyx", 8) == 0);
    /* a reference before the start is refused */
    const uint8_t bad[] = {0x00, 0x00, 0x05, 0x80};
    EXPECT(lcw_decompress(bad, sizeof bad, out, sizeof out) == 0);
}

/* A 8 x 4 film in 4 x 2 blocks (2 x 2 blocks), three entries of one colour each. */
static void test_movie(void)
{
    static uint8_t file[4096];
    uint8_t *p = file + 12;
    uint8_t header[42] = {0};
    put_le16(header, 2);
    put_le16(header + 2, 1);           /* sound */
    put_le16(header + 4, 2);           /* frames */
    put_le16(header + 6, 8);
    put_le16(header + 8, 4);
    header[10] = 4; header[11] = 2; header[12] = 15;
    put_le16(header + 24, 22050);
    p = chunk(p, "VQHD", header, sizeof header);

    uint8_t sound[4] = {0x77, 0x77, 0x00, 0x00};
    p = chunk(p, "SND2", sound, sizeof sound);
    /* frame 1: codebook (raw) with entries 0, 1, 2 filled with 0x0001, 0x0002, 0x8000 (transparent) */
    uint8_t codebook[3 * 16];
    for (int e = 0; e < 3; e++) for (int i = 0; i < 8; i++) put_le16(codebook + e * 16 + i * 2, e == 2 ? 0x8000 : (unsigned)(e + 1));
    uint8_t commands[8], *c = commands;
    c = put_le16(c, 0x2000 | 0);            /* entry 0 twice (count 2): blocks 0, 1 */
    c = put_le16(c, 0x6000 | 1);            /* entry 1 once: block 2 */
    c = put_le16(c, 0x6000 | 0);            /* entry 0 once: block 3 */
    uint8_t frame[256], *f = frame;
    f = chunk(f, "CBF0", codebook, sizeof codebook);
    f = chunk(f, "VPTR", commands, (uint32_t)(c - commands));
    p = chunk(p, "VQFR", frame, (uint32_t)(f - frame));
    /* a replacement codebook: entry 0 becomes 0x0007 */
    uint8_t replacement[16];
    for (int i = 0; i < 8; i++) put_le16(replacement + i * 2, 7);
    uint8_t load[64], *l = load;
    l = chunk(l, "CBF0", replacement, sizeof replacement);
    p = chunk(p, "VQFL", load, (uint32_t)(l - load));
    /* frame 2: skip 3 blocks, entry 0 (now 0x0007) on block 3 */
    c = commands;
    c = put_le16(c, 0x0000 | 3);
    c = put_le16(c, 0x6000 | 0);
    f = frame;
    f = chunk(f, "VPTR", commands, (uint32_t)(c - commands));
    p = chunk(p, "VQFR", frame, (uint32_t)(f - frame));
    memcpy(file, "FORM", 4);
    put_be32(file + 4, (uint32_t)(p - file - 8));
    memcpy(file + 8, "WVQA", 4);

    FILE *stream = fopen("test_movie.vqa", "wb");
    EXPECT(stream != NULL);
    fwrite(file, 1, (size_t)(p - file), stream);
    fclose(stream);

    VqaMovie movie;
    EXPECT(vqa_open("test_movie.vqa", &movie));
    EXPECT(movie.width == 8 && movie.height == 4 && movie.block_width == 4 && movie.block_height == 2 && movie.audio_rate == 22050);
    EXPECT(vqa_next_frame(&movie));
    EXPECT(movie.audio_samples == 8 && movie.audio[1] > movie.audio[0]);
    EXPECT(movie.pixels[0] == 1 && movie.pixels[7] == 1 && movie.pixels[8 * 2] == 2 && movie.pixels[8 * 3 + 7] == 1);
    EXPECT(vqa_next_frame(&movie));
    EXPECT(movie.pixels[0] == 1 && movie.pixels[8 * 2] == 2 && movie.pixels[8 * 2 + 4] == 7 && movie.pixels[8 * 3 + 7] == 7);
    EXPECT(!vqa_next_frame(&movie));
    vqa_close(&movie);
    remove("test_movie.vqa");
}

int main(void)
{
    test_lcw();
    test_movie();
    printf("vqa ok\n");
    return 0;
}
