#include "data/sprites.h"

#include <string.h>

typedef struct Consumer {
    int next;
    int limit;
} Consumer;

static int take(Consumer *c)
{
    if (c->next >= c->limit) {
        return SPRITE_NONE;
    }
    return c->next++;
}

static void fill(int *table, int count, int capacity, Consumer *c)
{
    for (int i = 0; i < capacity; i++) {
        table[i] = SPRITE_NONE;
    }
    for (int i = 0; i < count && i < capacity; i++) {
        table[i] = take(c);
    }
}

bool sprite_index_build(SpriteIndex *out, const Templates *t, const Resource *sheet)
{
    memset(out, 0xff, sizeof *out);   /* every slot SPRITE_NONE */
    Consumer c = {0, (int)sheet->count};

    /* 1. single images */
    out->placement_ok = take(&c);
    out->placement_blocked = take(&c);
    out->placement_concrete = take(&c);
    out->spanner = take(&c);
    out->blank_icon = take(&c);
    for (int i = 0; i < 4; i++) out->selection_corner[i] = take(&c);
    /* 2..11 fixed groups */
    fill(out->health_bar, 6, 6, &c);
    fill(out->blob, 2, 2, &c);
    fill(out->digit, 10, 10, &c);
    fill(out->small_digit, 11, 11, &c);
    fill(out->shroud, 64, 64, &c);
    fill(out->crate, 8, 8, &c);
    fill(out->marker, 4, 4, &c);
    /* gCraterImages_6d0728 has two columns (8-byte rows): the walk fills
       column 0 (rock, cell flag 0x8000) with 32 images, then column 1
       (sand) with the next 32 (0x44993b..0x449965) */
    for (int column = 0; column < 2; column++) {
        for (int i = 0; i < 32; i++) out->crater[column][i] = take(&c);
    }
    fill(out->stealth, 16, 16, &c);
    fill(out->unstealth, 12, 12, &c);
    /* 12. unit graphics */
    for (int e = 0; e < t->unit_element_count && e < MAX_GRAPHICS_ELEMENTS; e++) {
        for (int a = 0; a < t->unit_frames[e] && a < UNIT_ANIMATION_ROWS; a++) {
            for (int r = 0; r < t->unit_rotations[e] && r < UNIT_ROTATIONS; r++) {
                out->unit[e][a][r] = take(&c);
            }
        }
    }
    /* 13. building graphics */
    for (int e = 0; e < t->building_element_count && e < MAX_GRAPHICS_ELEMENTS; e++) {
        out->building_base[e] = take(&c);
        int n = t->building_element_images[e];
        for (int i = 0; i < n && i < BUILDING_FRAMES; i++) out->building_frame[e][i] = take(&c);
        for (int i = 0; i < n && i < BUILDING_FRAMES; i++) out->building_damaged[e][i] = take(&c);
    }
    /* 14. bullets */
    for (int e = 0; e < t->bullet_count && e < MAX_BULLET_TEMPLATES; e++) {
        int n = t->bullet_facing_frames[e];
        for (int i = 0; i < n && i < BULLET_FRAMES; i++) out->bullet[e][i] = take(&c);
    }
    /* 15. explosions */
    for (int e = 0; e < t->explosion_element_count && e < MAX_EXPLOSION_TEMPLATES; e++) {
        int n = t->explosion_frames[e];
        for (int i = 0; i < n && i < EXPLOSION_FRAMES; i++) out->explosion[e][i] = take(&c);
    }
    /* 16. icons and animation sets */
    for (int i = 0; i < t->unit_count && i < MAX_UNIT_TEMPLATES; i++) out->unit_icon[i] = take(&c);
    fill(out->queue_slot, 10, 10, &c);
    for (int i = 0; i < t->building_count && i < MAX_BUILDING_TEMPLATES; i++) out->building_icon[i] = take(&c);
    out->construction_icon = take(&c);
    /* the construction and active-animation rows of the building templates,
       counted by the template count byte 0x78e07c (0x449c01, 0x449c59) */
    for (int set = 0; set < t->building_count && set < MAX_BUILDING_TEMPLATES; set++) {
        int n = t->building_buildup_frames[set];
        for (int i = 0; i < n && i < ANIMATION_SET_FRAMES; i++) out->buildup_set[set][i] = take(&c);
    }
    for (int set = 0; set < t->building_count && set < MAX_BUILDING_TEMPLATES; set++) {
        int n = t->building_activity_frames[set];
        for (int i = 0; i < n && i < ANIMATION_SET_FRAMES; i++) out->activity_set[set][i] = take(&c);
    }
    out->consumed = c.next;
    return c.next <= c.limit;
}
