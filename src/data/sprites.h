/* Sprite sheet index of DATA.R8 / DATA.R16 (spec 4.3): maps the loader's
   fixed consumption order onto resource entry indexes. */
#ifndef DUNE2000_DATA_SPRITES_H
#define DUNE2000_DATA_SPRITES_H

#include "data/resource.h"
#include "data/templates.h"

#include <stdbool.h>

#define SPRITE_NONE (-1)
#define UNIT_ANIMATION_ROWS 35
#define UNIT_ROTATIONS 32
#define BUILDING_FRAMES 32
#define BULLET_FRAMES 32
#define EXPLOSION_FRAMES 40
#define ANIMATION_SET_FRAMES 42

typedef struct SpriteIndex {
    int placement_ok, placement_blocked, placement_concrete;   /* block*.bmp markers */
    int spanner, blank_icon;
    int selection_corner[4];               /* tl, tr, bl, br */
    int health_bar[6];
    int blob[2];
    int digit[10];
    int small_digit[11];
    int shroud[64];
    int crate[8];
    int marker[4];                         /* 0x77ab98.. (upgrade, carryall wait, ...) */
    int crater[2][32];                     /* [column: 0 rock (flag 0x8000), 1 sand][variant] */
    int stealth[16];
    int unstealth[12];
    int unit[MAX_GRAPHICS_ELEMENTS][UNIT_ANIMATION_ROWS][UNIT_ROTATIONS];
    int building_base[MAX_GRAPHICS_ELEMENTS];
    int building_frame[MAX_GRAPHICS_ELEMENTS][BUILDING_FRAMES];
    int building_damaged[MAX_GRAPHICS_ELEMENTS][BUILDING_FRAMES];
    int bullet[MAX_BULLET_TEMPLATES][BULLET_FRAMES];
    int explosion[MAX_EXPLOSION_TEMPLATES][EXPLOSION_FRAMES];
    int unit_icon[MAX_UNIT_TEMPLATES];
    int queue_slot[10];
    int building_icon[MAX_BUILDING_TEMPLATES];
    int construction_icon;
    int buildup_set[100][ANIMATION_SET_FRAMES];
    int activity_set[100][ANIMATION_SET_FRAMES];
    int consumed;                          /* entries consumed; must equal the resource count */
} SpriteIndex;

/* Assign resource entry indexes following LoadTImageResource. Returns false
   when the resource has fewer entries than the templates require. */
bool sprite_index_build(SpriteIndex *out, const Templates *templates, const Resource *sheet);

#endif
