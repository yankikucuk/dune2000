#include "render/map_view.h"
#include "core/shroud.h"
#include "core/unit.h"
#include "core/building.h"

static int floor_div(int value, int divisor)
{
    int quotient = value / divisor;
    if ((value % divisor != 0) && ((value < 0) != (divisor < 0))) {
        quotient--;
    }
    return quotient;
}

void map_view_clamp(MapView *view, const Map *map)
{
    int max_x = map->width * TILE_SIZE - VIEW_WIDTH;
    int max_y = map->height * TILE_SIZE - VIEW_HEIGHT;
    if (max_x < 0) max_x = 0;
    if (max_y < 0) max_y = 0;
    if (view->scroll_x < 0) view->scroll_x = 0;
    if (view->scroll_y < 0) view->scroll_y = 0;
    if (view->scroll_x > max_x) view->scroll_x = max_x;
    if (view->scroll_y > max_y) view->scroll_y = max_y;
}

void map_view_draw_tiles(Framebuffer *buffer, const MapView *view, const Map *map,
                         const Resource *tileset, bool draw_shroud)
{
    const ClipRect clip = {0, VIEW_TOP, VIEW_WIDTH, VIEW_TOP + VIEW_HEIGHT};
    /* fracX / fracY = scroll mod 32 with the signed-mod idiom of 0x40b5b4. */
    int fraction_x = view->scroll_x - floor_div(view->scroll_x, TILE_SIZE) * TILE_SIZE;
    int fraction_y = view->scroll_y - floor_div(view->scroll_y, TILE_SIZE) * TILE_SIZE;
    int first_tile_x = (view->scroll_x - fraction_x) / TILE_SIZE;
    int first_tile_y = (view->scroll_y - fraction_y) / TILE_SIZE;
    for (int y = -fraction_y, tile_y = first_tile_y; y < VIEW_HEIGHT + TILE_SIZE; y += TILE_SIZE, tile_y++) {
        for (int x = -fraction_x, tile_x = first_tile_x; x < VIEW_WIDTH + TILE_SIZE; x += TILE_SIZE, tile_x++) {
            if (!map_contains(map, tile_x, tile_y)) {
                continue;
            }
            const MapCell *cell = &map->cells[tile_y * map->width + tile_x];
            if (draw_shroud && (cell->shroud & 0xf) == 1) {
                continue;
            }
            if (cell->tile >= tileset->count) {
                continue;
            }
            const ResourceImage *image = &tileset->images[cell->tile];
            if (image->pixels == NULL) continue;
            if (image->depth == 16) {
                /* <tileset>.R16 in 16-bit mode (BlitTImageCopy 16 -> 16) */
                if (buffer->true_colour) {
                    framebuffer_blit_rgb15(buffer, &clip, x, y + VIEW_TOP, (const uint16_t *)(const void *)image->pixels,
                                           image->width, image->height, false);
                }
            } else {
                framebuffer_blit_opaque(buffer, &clip, x, y + VIEW_TOP, image->pixels, image->width, image->height);
            }
        }
    }
}

void map_view_draw_shroud(Framebuffer *buffer, const MapView *view, const Map *map,
                          const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade)
{
    const ClipRect clip = {0, VIEW_TOP, VIEW_WIDTH, VIEW_TOP + VIEW_HEIGHT};
    int fraction_x = view->scroll_x - floor_div(view->scroll_x, TILE_SIZE) * TILE_SIZE;
    int fraction_y = view->scroll_y - floor_div(view->scroll_y, TILE_SIZE) * TILE_SIZE;
    int first_tile_x = (view->scroll_x - fraction_x) / TILE_SIZE;
    int first_tile_y = (view->scroll_y - fraction_y) / TILE_SIZE;
    for (int y = -fraction_y, tile_y = first_tile_y; y < VIEW_HEIGHT + TILE_SIZE; y += TILE_SIZE, tile_y++) {
        for (int x = -fraction_x, tile_x = first_tile_x; x < VIEW_WIDTH + TILE_SIZE; x += TILE_SIZE, tile_x++) {
            if (!map_contains(map, tile_x, tile_y)) {
                continue;
            }
            const MapCell *cell = &map->cells[tile_y * map->width + tile_x];
            unsigned shape = cell->shroud & 0xf;
            if (shape == 0) {
                continue;
            }
            unsigned variant = cell->shroud >> 4;
            int sprite = index->shroud[variant * 16 + shape];
            if (sprite == SPRITE_NONE || (size_t)sprite >= sprites->count) {
                continue;
            }
            const ResourceImage *image = &sprites->images[sprite];
            if (image->pixels == NULL || image->depth != 8) {
                continue;
            }
            if (shape == 1) {
                /* fully hidden: the solid shroud image copied over everything
                   drawn so far (BlitTImage 0x4196a0, a plain copy), so aircraft,
                   explosions and tall sprites reaching into unexplored cells
                   stay hidden like the original */
                framebuffer_blit_opaque(buffer, &clip, x, y + VIEW_TOP, image->pixels, image->width, image->height);
            } else {
                framebuffer_blit_shade(buffer, &clip, x, y + VIEW_TOP, image->pixels, image->width, image->height, shade->darken);
            }
        }
    }
}

#define SPECIAL_ID_EX_HARV 64           /* 0x6cec58: EX_HARV, the refinery docking frames */
#define EXPLOSION_HIGH_LAYER (20 << 16)  /* explosions this high are drawn after the aircraft (0x40fb6e) */

/* The side whose colours the next sprites take (set per side by the draw loops). */
typedef struct SideColours {
    const uint8_t *remap;      /* 8-bit mode: 240..255 -> the side's palette block */
    const uint8_t *half;       /* 8-bit mode: the shadow table HALF */
    const uint16_t *house;     /* 16-bit mode: the side's 16 COLOURS.BIN entries for 240..255 */
} SideColours;

/* A sprite in a side's colour: index 0 transparent; in 8-bit mode through the
   house remap, in 16-bit mode with its own palette (DATA.R16) and the side's
   colours in entries 240..255 plus the index-1 shadow (spec 4.7). */
static void blit_sprite(Framebuffer *buffer, const ClipRect *clip, const Resource *sprites, int sprite, int x, int y,
                        const SideColours *colours)
{
    if (sprite == SPRITE_NONE || (size_t)sprite >= sprites->count) {
        return;
    }
    const ResourceImage *image = &sprites->images[sprite];
    if (image->pixels == NULL) return;
    if (buffer->true_colour && (image->palette != NULL || image->depth == 16)) {
        framebuffer_blit_image(buffer, clip, image, x - image->hot_spot_x, y - image->hot_spot_y, colours->house);
        return;
    }
    if (image->depth != 8) return;
    framebuffer_blit_remap_shadow(buffer, clip, x - image->hot_spot_x, y - image->hot_spot_y, image->pixels,
                                  image->width, image->height, colours->remap, colours->half);
}

/* The draw mode of a unit's body and turret (display list 0x410d74 ..
   0x410f6b, turret 0x4110bf ..): the greyscale flash while +0x1d & 2;
   plain when neither cloaked nor fading; the own side's cloaked units
   shimmer through the stealth map (index + tick) & 15; foreign units fade
   with a threshold of timer / 2 (11 - timer / 2 while hidden) and are not
   drawn at all once fully cloaked; while the timer runs the real sprite
   shows through the unstealth dissolve mask. */
static void blit_unit_sprite(Framebuffer *buffer, const ClipRect *clip, const Resource *sprites, const SpriteIndex *index,
                             int sprite, int x, int y, const SideColours *colours, const ShadeTables *shade,
                             const World *world, const Unit *unit, int side, uint16_t object_index)
{
    if (sprite == SPRITE_NONE || (size_t)sprite >= sprites->count) return;
    const ResourceImage *image = &sprites->images[sprite];
    if (image->pixels == NULL) return;
    int left = x - image->hot_spot_x, top = y - image->hot_spot_y;
    if (unit->flash_countdown & 2) {
        framebuffer_blit_grey(buffer, clip, image, left, top, shade->grey);
        return;
    }
    bool hidden = (unit->flags & UNIT_HIDDEN) != 0;
    int timer = unit->cloak_timer;
    if (!hidden && timer == 0) {
        blit_sprite(buffer, clip, sprites, sprite, x, y, colours);
        return;
    }
    const ResourceImage *stealth = NULL;
    int stealth_sprite = index->stealth[(object_index + world->ticks) & 15];
    if (stealth_sprite != SPRITE_NONE && (size_t)stealth_sprite < sprites->count) stealth = &sprites->images[stealth_sprite];
    if (side == world->local_side) {
        framebuffer_blit_stealth(buffer, clip, image, left, top, stealth, 0, shade->darken);
    } else if (timer != 0) {
        int threshold = hidden ? 11 - (timer >> 1) : timer >> 1;
        framebuffer_blit_stealth(buffer, clip, image, left, top, stealth, threshold, shade->darken);
    }
    if (timer != 0) {
        int step = timer >> 1;
        int mask_index = hidden ? 11 - step : step;
        if (mask_index < 0) mask_index = 0;
        if (mask_index > 11) mask_index = 11;
        int mask_sprite = index->unstealth[mask_index];
        if (mask_sprite != SPRITE_NONE && (size_t)mask_sprite < sprites->count) {
            framebuffer_blit_masked(buffer, clip, image, left, top, &sprites->images[mask_sprite], colours->remap,
                                    colours->half, colours->house);
        }
    }
}

/* Rounds a 16.16 value towards zero, as the original's cdq / and / sar does. */
static int fixed_to_int(int32_t value)
{
    return (value + (value < 0 ? 0xffff : 0)) >> 16;
}

void map_view_draw_units(Framebuffer *buffer, const MapView *view, const World *world,
                         const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade, int layer)
{
    const ClipRect clip = {0, VIEW_TOP, VIEW_WIDTH, VIEW_TOP + VIEW_HEIGHT};
    const Templates *templates = &world->data->templates;
    for (int s = 0; s < SIDE_COUNT; s++) {
        const Side *side = &world->sides[s];
        const SideColours colours = {shade->house[side->colour & 7], shade->half, world->data->house_colours[side->colour & 7]};
        const SideColours *remap = &colours;
        for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(side, i)->next) {
            const Unit *unit = &side_object_const(side, i)->as.unit;
            if (unit->flags & UNIT_NOT_DRAWN) continue;
            bool air = (unit->flags & UNIT_AIR) != 0;
            bool carried = (unit->flags & UNIT_CARRIED) != 0;
            bool high = unit->altitude >= EXPLOSION_HIGH_LAYER;
            /* layer 0: the display list (ground units); layer 1: the first air
               pass (shadows, carried units, aircraft below 20 px); layer 2:
               aircraft from 20 px up (0x411da0 with 0 and 1) */
            bool shadow_only = false;
            if (layer == 0) {
                if (air || carried) continue;
            } else if (layer == 1) {
                if (!air && !carried) continue;
                if (air && high) shadow_only = true;
            } else {
                if (!air || !high) continue;
            }
            /* no shroud test here: like the display list (0x412260) and the
               air pass (0x411da0) every unit is drawn and the shroud pass
               afterwards hides or darkens it */
            const UnitTemplate *template = &templates->units[unit->template_index];
            int element = template->body_element;
            if (element < 0 || element >= MAX_GRAPHICS_ELEMENTS) continue;
            int screen_x = (unit->x >> 16) - view->scroll_x;
            int ground_y = (unit->y >> 16) - view->scroll_y + VIEW_TOP;
            int screen_y = ground_y - (unit->altitude >> 16);
            if (template->special_kind == KIND_HARVESTER && unit->animation_frame != 0) {
                /* docking, unloading and leaving a refinery: the EX_HARV
                   explosion frame replaces the vehicle sprite (0x410a4c) */
                int harvest = templates->special_ids[SPECIAL_ID_EX_HARV];
                int frame = unit->animation_frame < EXPLOSION_FRAMES ? unit->animation_frame : EXPLOSION_FRAMES - 1;
                if (harvest < MAX_EXPLOSION_TEMPLATES) {
                    blit_sprite(buffer, &clip, sprites, index->explosion[harvest][frame], screen_x, screen_y, remap);
                }
                continue;
            }
            int rotation = unit->animation_id >= ANIMATION_DEATH_FIRST
                         ? unit->animation_id - ANIMATION_DEATH_FIRST : template->facing_frame[unit->facing & 31];
            int row = unit->animation_frame;
            if (row >= templates->unit_frames[element]) {
                row = templates->unit_frames[element] > 0 ? templates->unit_frames[element] - 1 : 0;
            }
            if (rotation >= templates->unit_rotations[element]) rotation = 0;
            int body = index->unit[element][row][rotation];
            if (layer == 1 && air && !(unit->flags & UNIT_DEATH_HAND_FLIGHT)) {
                /* the ground shadow of an aircraft (0x41c7a0), without altitude */
                if (body != SPRITE_NONE && (size_t)body < sprites->count) {
                    const ResourceImage *image = &sprites->images[body];
                    framebuffer_blit_shadow(buffer, &clip, image, screen_x - image->hot_spot_x, ground_y - image->hot_spot_y,
                                            shade->half);
                }
            }
            if (layer == 1 && (unit->flags & UNIT_SINGLE_DELIVERY) && (unit->flags & UNIT_DELIVERY_FLIGHT)
                && unit->ticks_stationary < DELIVERY_SLOTS) {
                /* the unit a carryall delivers hangs 10 pixels below it: the
                   delivery record's first template, the carrier's frame and
                   facing (0x411f71) */
                int cargo = side->deliveries[unit->ticks_stationary].units[0];
                if (cargo < templates->unit_count) {
                    const UnitTemplate *cargo_template = &templates->units[cargo];
                    int cargo_element = cargo_template->body_element;
                    if (cargo_element >= 0 && cargo_element < MAX_GRAPHICS_ELEMENTS) {
                        int cargo_rotation = cargo_template->facing_frame[unit->facing & 31];
                        if (cargo_rotation >= templates->unit_rotations[cargo_element]) cargo_rotation = 0;
                        int cargo_row = unit->animation_frame < templates->unit_frames[cargo_element] ? unit->animation_frame : 0;
                        int altitude = ((unit->altitude - (10 << 16)) >> 16) & 0xff;
                        blit_sprite(buffer, &clip, sprites, index->unit[cargo_element][cargo_row][cargo_rotation], screen_x,
                                    ground_y - altitude, remap);
                    }
                }
            }
            if (shadow_only) continue;
            blit_unit_sprite(buffer, &clip, sprites, index, body, screen_x, screen_y, remap, shade, world, unit, s, i);
            int turret = template->turret_element;
            if (turret >= 0 && turret < MAX_GRAPHICS_ELEMENTS) {
                int turret_rotation = template->facing_frame[unit->turret_facing & 31];
                if (turret_rotation >= templates->unit_rotations[turret]) turret_rotation = 0;
                int turret_x = screen_x, turret_y = screen_y;
                if (unit->ticks_since_shot == 0) {
                    /* recoil in the tick of a shot: two pixels back along the
                       turret facing (0x41106d, tables at radius 64) */
                    turret_x -= fixed_to_int(world->trig.sine[unit->turret_facing & 31][64]);
                    turret_y += fixed_to_int(world->trig.cosine[unit->turret_facing & 31][64]);
                }
                blit_unit_sprite(buffer, &clip, sprites, index, index->unit[turret][0][turret_rotation], turret_x, turret_y,
                                 remap, shade, world, unit, s, i);
            }
        }
    }
}

/* A building sprite: the greyscale copy while the building flashes as a
   target (+0x38 & 2), else plain (or additive for the overlay of templates
   with flag 0x800000). */
static void blit_building_sprite(Framebuffer *buffer, const ClipRect *clip, const Resource *sprites, int sprite, int x, int y,
                                 const SideColours *colours, const ShadeTables *shade, bool flash, bool additive)
{
    if (sprite == SPRITE_NONE || (size_t)sprite >= sprites->count) return;
    const ResourceImage *image = &sprites->images[sprite];
    if (image->pixels == NULL) return;
    if (flash) {
        framebuffer_blit_grey(buffer, clip, image, x - image->hot_spot_x, y - image->hot_spot_y, shade->grey);
    } else if (additive && image->depth == 8) {
        framebuffer_blit_additive(buffer, clip, image, x - image->hot_spot_x, y - image->hot_spot_y, shade->additive);
    } else {
        blit_sprite(buffer, clip, sprites, sprite, x, y, colours);
    }
}

void map_view_draw_buildings(Framebuffer *buffer, const MapView *view, const World *world,
                             const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade)
{
    const ClipRect clip = {0, VIEW_TOP, VIEW_WIDTH, VIEW_TOP + VIEW_HEIGHT};
    const Templates *templates = &world->data->templates;
    for (int s = 0; s < SIDE_COUNT; s++) {
        const Side *side = &world->sides[s];
        const SideColours colours = {shade->house[side->colour & 7], shade->half, world->data->house_colours[side->colour & 7]};
        const SideColours *remap = &colours;
        for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(side, i)->next) {
            const Building *building = &side_object_const(side, i)->as.building;
            const BuildingTemplate *template = &templates->buildings[building->template_index];
            if (template->kind == BUILDING_KIND_CONCRETE) continue;
            int element = template->element;
            if (element < 0 || element >= MAX_GRAPHICS_ELEMENTS) continue;
            /* drawn whatever the shroud: the shroud pass covers it (0x40f540) */
            /* sprites are anchored on the bottom edge of the building (hot spots point below the image) */
            int screen_x = (building->x >> 16) - view->scroll_x;
            int screen_y = (building->y >> 16) - view->scroll_y + VIEW_TOP;
            bool damaged = building->hit_points < template->hit_points / 2;
            bool flash = (building->flash_countdown & 2) != 0;
            int frames = templates->building_element_images[element];
            bool transforming = (building->flags & (BUILDING_BUILD_UP_ANIMATION | BUILDING_SELL_ANIMATION)) != 0;
            int transform_frame = building->build_up_counter / 3;
            if (transform_frame >= ANIMATION_SET_FRAMES) transform_frame = ANIMATION_SET_FRAMES - 1;
            int transform_sprite = index->buildup_set[template->buildup_set][transform_frame];

            /* foundations (0x40f67f): hidden while building up or selling until
               the frame reaches the one the body appears at */
            if (!transforming || transform_frame >= template->buildup_body_frame) {
                int base = frames == 0 && damaged ? index->building_damaged[element][0] : index->building_base[element];
                blit_building_sprite(buffer, &clip, sprites, base, screen_x, screen_y, remap, shade, flash, false);
            }

            /* the display record (0x4107c0 .. 0x41090c): A the body frame,
               B the turret, C the overlay */
            int body = SPRITE_NONE;
            if (frames > 0) {
                int frame = building->frame;
                if (template->kind == BUILDING_KIND_SILO && side->spice_capacity > 0) {
                    frame = 3 * side->spice / side->spice_capacity;
                    if (frame > frames - 1) frame = frames - 1;
                }
                if (frame >= frames) frame = 0;
                body = index->building_frame[element][frame];
                if (damaged && !transforming && index->building_damaged[element][frame] != SPRITE_NONE) {
                    body = index->building_damaged[element][frame];
                }
            }
            int turret_sprite = SPRITE_NONE;
            int turret = template->turret_element;
            if (turret >= 0 && turret < MAX_GRAPHICS_ELEMENTS) {
                int facing_frame = template->turret_facing_frame[building->turret_facing & 31];
                turret_sprite = index->building_frame[turret][facing_frame < BUILDING_FRAMES ? facing_frame : 0];
            }
            int overlay = SPRITE_NONE;
            bool additive = false;
            if (transforming) {
                if (body == SPRITE_NONE || transform_frame < template->buildup_body_frame) {
                    body = transform_sprite;    /* the build-up / sell frame replaces body and turret */
                    turret_sprite = SPRITE_NONE;
                } else {
                    overlay = transform_sprite; /* drawn over the body from that frame on */
                }
            } else if ((building->flags & (BUILDING_FACTORY_BUSY | BUILDING_ONE_SHOT_ACTIVITY))
                       && (building->flags & BUILDING_HAS_ACTIVITY) && !damaged) {
                /* the activity overlay; its rate is read from the template whose
                   index equals the activity set (0x4108c6) */
                int rate_template = template->activity_set;
                int rate = rate_template < templates->building_count ? templates->buildings[rate_template].activity_rate : 1;
                if (rate <= 0) rate = 1;
                int frame = building->activity_counter / rate;
                overlay = index->activity_set[template->activity_set][frame < ANIMATION_SET_FRAMES ? frame : 0];
                additive = (template->initial_flags & BUILDING_DRAW_MODE) != 0;
            }
            /* with a turret the body and the turret move by (+0x60, +0x61) (0x410d1b) */
            int shift_x = turret_sprite != SPRITE_NONE ? template->exit_x : 0;
            int shift_y = turret_sprite != SPRITE_NONE ? template->exit_y : 0;
            blit_building_sprite(buffer, &clip, sprites, body, screen_x + shift_x, screen_y + shift_y, remap, shade, flash, false);
            if (turret_sprite != SPRITE_NONE) {
                blit_building_sprite(buffer, &clip, sprites, turret_sprite, screen_x + template->exit_x, screen_y + template->exit_y,
                                     remap, shade, flash, false);
            }
            blit_building_sprite(buffer, &clip, sprites, overlay, screen_x, screen_y, remap, shade, flash, additive);
            if ((building->flags & BUILDING_REPAIR_ON) && ((i + world->ticks) & 0x20)) {
                /* the repair spanner blinks on every repairing building, centred
                   on the body image, or the base image without one (0x411418) */
                int centre_sprite = body != SPRITE_NONE ? body : index->building_base[element];
                int spanner = index->spanner;
                if (centre_sprite != SPRITE_NONE && (size_t)centre_sprite < sprites->count
                    && spanner != SPRITE_NONE && (size_t)spanner < sprites->count) {
                    const ResourceImage *centre = &sprites->images[centre_sprite];
                    const ResourceImage *mark = &sprites->images[spanner];
                    int x = screen_x + centre->width / 2 - centre->hot_spot_x - mark->width / 2;
                    int y = screen_y + centre->height / 2 - centre->hot_spot_y - mark->height / 2;
                    framebuffer_blit_image(buffer, &clip, mark, x, y, NULL);
                }
            }
        }
    }
}

/* An explosion or bullet sprite with the draw flags of the record
   (dispatcher 0x40fc71): 0x02 darken, 0x04 lighten, 0x10 50 % blend,
   0x200 additive, otherwise the plain sprite with its shadow pixels. The
   red / green tints (0x40 / 0x80) are not used by any shipped explosion
   and draw plain. */
static void blit_effect(Framebuffer *buffer, const ClipRect *clip, const Resource *sprites, int sprite, int x, int y,
                        uint32_t flags, const SideColours *colours, const ShadeTables *shade)
{
    if (sprite == SPRITE_NONE || (size_t)sprite >= sprites->count) return;
    const ResourceImage *image = &sprites->images[sprite];
    if (image->pixels == NULL) return;
    int left = x - image->hot_spot_x, top = y - image->hot_spot_y;
    if (image->depth == 8 && (flags & 0x02)) {
        framebuffer_blit_shade(buffer, clip, left, top, image->pixels, image->width, image->height, shade->darken);
    } else if (image->depth == 8 && (flags & 0x04)) {
        framebuffer_blit_lighten(buffer, clip, left, top, image->pixels, image->width, image->height, shade->lighten);
    } else if (image->depth == 8 && (flags & 0x10)) {
        framebuffer_blit_blend(buffer, clip, image, left, top, shade->blend, colours->remap);
    } else if (image->depth == 8 && (flags & 0x200)) {
        framebuffer_blit_additive(buffer, clip, image, left, top, shade->additive);
    } else {
        /* house colours: always through the 8-bit remap, in 16-bit mode
           only with flag 0x08 (the sprite keeps its own entries otherwise) */
        SideColours own = *colours;
        if (!(flags & 0x08)) own.house = NULL;
        blit_sprite(buffer, clip, sprites, sprite, x, y, &own);
    }
}

void map_view_draw_explosions(Framebuffer *buffer, const MapView *view, const World *world,
                              const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade, bool high_layer)
{
    const ClipRect clip = {0, VIEW_TOP, VIEW_WIDTH, VIEW_TOP + VIEW_HEIGHT};
    for (int s = 0; s < SIDE_COUNT; s++) {
        const Side *side = &world->sides[s];
        const SideColours colours = {shade->house[side->colour & 7], shade->half, world->data->house_colours[side->colour & 7]};
        for (uint16_t i = side_first(side, OBJECT_EXPLOSION); i != NO_OBJECT; i = side_object_const(side, i)->next) {
            const Explosion *explosion = &side_object_const(side, i)->as.explosion;
            if ((explosion->height >= EXPLOSION_HIGH_LAYER) != high_layer) continue;
            if (explosion->flags & 0x820) continue;    /* held (0x20) or a muzzle flash in its dark beat (0x800) */
            if (explosion->type >= MAX_EXPLOSION_TEMPLATES || explosion->frame >= EXPLOSION_FRAMES) continue;
            int x = (explosion->x >> 16) - view->scroll_x;
            int y = (explosion->y >> 16) - (explosion->height >> 16) - view->scroll_y + VIEW_TOP;
            blit_effect(buffer, &clip, sprites, index->explosion[explosion->type][explosion->frame], x, y, explosion->flags,
                        &colours, shade);
        }
    }
}

void map_view_draw_bullets(Framebuffer *buffer, const MapView *view, const World *world,
                           const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade)
{
    const ClipRect clip = {0, VIEW_TOP, VIEW_WIDTH, VIEW_TOP + VIEW_HEIGHT};
    const Templates *templates = &world->data->templates;
    for (int s = 0; s < SIDE_COUNT; s++) {
        const Side *side = &world->sides[s];
        const SideColours colours = {shade->house[side->colour & 7], shade->half, world->data->house_colours[side->colour & 7]};
        for (uint16_t i = side_first(side, OBJECT_BULLET); i != NO_OBJECT; i = side_object_const(side, i)->next) {
            const Bullet *bullet = &side_object_const(side, i)->as.bullet;
            if (bullet->start_delay != 0 || bullet->type >= templates->bullet_count) continue;
            int element = (int8_t)templates->bullets[bullet->type].element;
            if (element < 0 || element >= MAX_BULLET_TEMPLATES || bullet->frame >= BULLET_FRAMES) continue;
            int sprite = index->bullet[element][bullet->frame];
            if (sprite == SPRITE_NONE || (size_t)sprite >= sprites->count) continue;
            int x = (bullet->x >> 16) - view->scroll_x;
            int ground_y = (bullet->y >> 16) - view->scroll_y + VIEW_TOP;
            int y = ground_y - (bullet->height >> 16);
            const ResourceImage *image = &sprites->images[sprite];
            /* 0x40f850: the ground shadow (flag 0x02), then the bullet at its
               height, additive with flag 0x200; the sonic lens (0x800) is not
               reproduced and the wave draws plain */
            if (bullet->flags & 0x02) {
                framebuffer_blit_shadow(buffer, &clip, image, x - image->hot_spot_x, ground_y - image->hot_spot_y, shade->half);
            }
            blit_effect(buffer, &clip, sprites, sprite, x, y, bullet->flags & 0x200, &colours, shade);
        }
    }
}
