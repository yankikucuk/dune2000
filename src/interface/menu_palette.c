#include "interface/menu_palette.h"

#include <stdlib.h>
#include <string.h>

#define PICTURE_SAMPLES 65536

typedef struct ColourBox {
    uint32_t *first;
    size_t count;
} ColourBox;

static int channel_of(uint32_t colour, int channel)
{
    return (int)((colour >> (16 - 8 * channel)) & 0xff);
}

static int sort_channel;
static int compare_channel(const void *a, const void *b)
{
    return channel_of(*(const uint32_t *)a, sort_channel) - channel_of(*(const uint32_t *)b, sort_channel);
}

/* The widest channel of a box and its range. */
static int widest_channel(const ColourBox *box, int *range)
{
    int low[3] = {255, 255, 255}, high[3] = {0, 0, 0};
    for (size_t i = 0; i < box->count; i++) {
        for (int c = 0; c < 3; c++) {
            int value = channel_of(box->first[i], c);
            if (value < low[c]) low[c] = value;
            if (value > high[c]) high[c] = value;
        }
    }
    int best = 0;
    for (int c = 1; c < 3; c++) {
        if (high[c] - low[c] > high[best] - low[best]) best = c;
    }
    *range = high[best] - low[best];
    return best;
}

int menu_palette_named_index(int row)
{
    return row >= 1 && row <= MENU_NAMED_COLOURS ? row : -1;
}

void menu_palette_build(Palette *out, const UibTable *colours, UiImage *const *images, int image_count)
{
    memset(out, 0, sizeof *out);
    int named = colours != NULL ? (int)colours->count - 1 : 0;
    if (named > MENU_NAMED_COLOURS) named = MENU_NAMED_COLOURS;
    if (named < 0) named = 0;
    for (int row = 1; row <= named; row++) {
        uint32_t packed = colours->entries[row].extra[0];
        out->blue[row] = (uint8_t)(packed & 0xff);
        out->green[row] = (uint8_t)((packed >> 8) & 0xff);
        out->red[row] = (uint8_t)((packed >> 16) & 0xff);
    }
    int first_free = MENU_NAMED_COLOURS + 1;
    int free_entries = 256 - first_free;

    /* sample every picture on its own: small pictures (buttons, boxes) entirely,
       large ones (backgrounds) thinned to PICTURE_SAMPLES, so the few colours of
       a button are not drowned by a full-screen background */
    size_t capacity = 0;
    for (int i = 0; i < image_count; i++) {
        if (images[i] == NULL || images[i]->rgba == NULL) continue;
        size_t pixels = (size_t)images[i]->width * (size_t)images[i]->height;
        capacity += pixels < PICTURE_SAMPLES ? pixels : PICTURE_SAMPLES + 1;
    }
    if (capacity == 0) {
        for (int i = first_free; i < 256; i++) out->red[i] = out->green[i] = out->blue[i] = (uint8_t)((i - first_free) * 2);
        return;
    }
    uint32_t *samples = malloc(sizeof *samples * capacity);
    if (samples == NULL) return;
    size_t count = 0;
    for (int i = 0; i < image_count; i++) {
        const UiImage *image = images[i];
        if (image == NULL || image->rgba == NULL) continue;
        size_t pixels = (size_t)image->width * (size_t)image->height;
        size_t step = pixels / PICTURE_SAMPLES + 1;
        for (size_t p = 0; p < pixels; p += step) {
            const uint8_t *c = image->rgba + p * 4;
            if (c[3] == 0) continue;
            samples[count++] = ((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | c[2];
        }
    }

    /* median cut: split the box with the widest channel range until the entries are used */
    ColourBox *boxes = malloc(sizeof *boxes * (size_t)free_entries);
    int box_count = 0;
    if (count > 0) boxes[box_count++] = (ColourBox){samples, count};
    while (box_count < free_entries) {
        int split = -1, split_channel = 0, best_range = 0;
        for (int b = 0; b < box_count; b++) {
            if (boxes[b].count < 2) continue;
            int range;
            int channel = widest_channel(&boxes[b], &range);
            if (range > best_range) {
                best_range = range;
                split = b;
                split_channel = channel;
            }
        }
        if (split < 0) break;
        sort_channel = split_channel;
        qsort(boxes[split].first, boxes[split].count, sizeof *samples, compare_channel);
        size_t half = boxes[split].count / 2;
        boxes[box_count++] = (ColourBox){boxes[split].first + half, boxes[split].count - half};
        boxes[split].count = half;
    }
    for (int b = 0; b < box_count; b++) {
        uint64_t sum[3] = {0, 0, 0};
        for (size_t i = 0; i < boxes[b].count; i++) {
            for (int c = 0; c < 3; c++) sum[c] += (uint64_t)channel_of(boxes[b].first[i], c);
        }
        size_t n = boxes[b].count > 0 ? boxes[b].count : 1;
        out->red[first_free + b] = (uint8_t)(sum[0] / n);
        out->green[first_free + b] = (uint8_t)(sum[1] / n);
        out->blue[first_free + b] = (uint8_t)(sum[2] / n);
    }
    free(boxes);
    free(samples);
}
