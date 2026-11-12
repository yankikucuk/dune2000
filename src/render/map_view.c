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

#define CRATER_WEAR_MINIMUM 0x10
#define CRATER_VARIANTS 32

int map_view_crater_sprite(const SpriteIndex *index, const MapCell *cell, int tile_x, int tile_y)
{
    /* MapCell.concrete_damage is the cell's wear byte (+9), raised by
       DamageTiles for every surface, not only concrete */
    if (cell->concrete_damage <= CRATER_WEAR_MINIMUM) return SPRITE_NONE;
    int variant = (cell->concrete_damage >> 4) + 16 * ((tile_x + tile_y) & 1);
    if (variant >= CRATER_VARIANTS) return SPRITE_NONE;
    if (cell->flags & CELL_BUILD_ON) return index->crater[0][variant];
    if (cell->flags & CELL_SAND) return index->crater[1][variant];
    return SPRITE_NONE;
}

/* The crater over a cell just drawn (0x40b6cf .. 0x40b7d4): BlitClipTImage
   (no hot spot) shifted by the jitter of (x + y) & 15 in both axes; the
   original's second index is a running tile x + tile y + 16, so both
   tables are read at the same index. */
static void draw_crater(Framebuffer *buffer, const ClipRect *clip, const CraterSprites *craters, const MapCell *cell,
                        int tile_x, int tile_y, int x, int y)
{
    int sprite = map_view_crater_sprite(craters->index, cell, tile_x, tile_y);
    if (sprite == SPRITE_NONE || (size_t)sprite >= craters->sprites->count) return;
    int jitter = (tile_x + tile_y) & 15;
    framebuffer_blit_image(buffer, clip, &craters->sprites->images[sprite], x + craters->jitter_x[jitter],
                           y + craters->jitter_y[jitter], NULL);
}

void map_view_draw_tiles(Framebuffer *buffer, const MapView *view, const Map *map,
                         const Resource *tileset, bool draw_shroud, const CraterSprites *craters)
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
            if (craters != NULL) draw_crater(buffer, &clip, craters, cell, tile_x, tile_y, x, y + VIEW_TOP);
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

#define CONTROL_GROUP_NONE_FROM 10      /* +0x28 values of 10 and up (0xff) mean no group */

/* An aircraft of the air pass (0x4120cc .. 0x412223): the body plainly
   (BlitClipTImage, no flash or stealth), then the control group digit at
   the image's top left at ground level, two pixels in. */
static void draw_aircraft(Framebuffer *buffer, const ClipRect *clip, const Resource *sprites, const SpriteIndex *index,
                          int body, int screen_x, int screen_y, int ground_y, const SideColours *colours, uint8_t group)
{
    if (body == SPRITE_NONE || (size_t)body >= sprites->count) return;
    const ResourceImage *image = &sprites->images[body];
    blit_sprite(buffer, clip, sprites, body, screen_x, screen_y, colours);
    if (group >= CONTROL_GROUP_NONE_FROM) return;
    int digit = index->digit[group];
    if (digit == SPRITE_NONE || (size_t)digit >= sprites->count) return;
    framebuffer_blit_image(buffer, clip, &sprites->images[digit], screen_x - image->hot_spot_x + 2, ground_y - image->hot_spot_y,
                           NULL);
}

/* One unit in one layer of BlitVehicles / the air pass: layer 0 the
   ground units (display list), 1 the aircraft shadows, carried units and
   aircraft below 20 px, 2 the aircraft from 20 px up (0x411da0 with 0 / 1). */
static void draw_unit(Framebuffer *buffer, const ClipRect *clip, const MapView *view, const World *world,
                      const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade,
                      const SideColours *remap, int s, uint16_t i, int layer)
{
    const Templates *templates = &world->data->templates;
    const Side *side = &world->sides[s];
    const Unit *unit = &side_object_const(side, i)->as.unit;
    if (unit->flags & UNIT_NOT_DRAWN) return;
    bool air = (unit->flags & UNIT_AIR) != 0;
    bool carried = (unit->flags & UNIT_CARRIED) != 0;
    bool high = unit->altitude >= EXPLOSION_HIGH_LAYER;
    bool shadow_only = false;
    if (layer == 0) {
        if (air || carried) return;
    } else if (layer == 1) {
        if (!air && !carried) return;
        if (air && high) shadow_only = true;
    } else {
        if (!air || !high) return;
    }
    /* no shroud test here: like the display list (0x412260) and the air
       pass (0x411da0) every unit is drawn and the shroud pass afterwards
       hides or darkens it */
    const UnitTemplate *template = &templates->units[unit->template_index];
    int element = template->body_element;
    if (element < 0 || element >= MAX_GRAPHICS_ELEMENTS) return;
    int screen_x = (unit->x >> 16) - view->scroll_x;
    int ground_y = (unit->y >> 16) - view->scroll_y + VIEW_TOP;
    int screen_y = ground_y - (unit->altitude >> 16);
    if (template->special_kind == KIND_HARVESTER && unit->animation_frame != 0) {
        /* docking, unloading and leaving a refinery: the EX_HARV explosion
           frame replaces the vehicle sprite (0x410a4c) */
        int harvest = templates->special_ids[SPECIAL_ID_EX_HARV];
        int frame = unit->animation_frame < EXPLOSION_FRAMES ? unit->animation_frame : EXPLOSION_FRAMES - 1;
        if (harvest < MAX_EXPLOSION_TEMPLATES) {
            blit_sprite(buffer, clip, sprites, index->explosion[harvest][frame], screen_x, screen_y, remap);
        }
        return;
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
            framebuffer_blit_shadow(buffer, clip, image, screen_x - image->hot_spot_x, ground_y - image->hot_spot_y, shade->half);
        }
    }
    if (layer == 1 && (unit->flags & UNIT_SINGLE_DELIVERY) && (unit->flags & UNIT_DELIVERY_FLIGHT)
        && unit->ticks_stationary < DELIVERY_SLOTS) {
        /* the unit a carryall delivers hangs 10 pixels below it: the delivery
           record's first template, the carrier's frame and facing (0x411f71) */
        int cargo = side->deliveries[unit->ticks_stationary].units[0];
        if (cargo < templates->unit_count) {
            const UnitTemplate *cargo_template = &templates->units[cargo];
            int cargo_element = cargo_template->body_element;
            if (cargo_element >= 0 && cargo_element < MAX_GRAPHICS_ELEMENTS) {
                int cargo_rotation = cargo_template->facing_frame[unit->facing & 31];
                if (cargo_rotation >= templates->unit_rotations[cargo_element]) cargo_rotation = 0;
                int cargo_row = unit->animation_frame < templates->unit_frames[cargo_element] ? unit->animation_frame : 0;
                int altitude = ((unit->altitude - (10 << 16)) >> 16) & 0xff;
                blit_sprite(buffer, clip, sprites, index->unit[cargo_element][cargo_row][cargo_rotation], screen_x,
                            ground_y - altitude, remap);
            }
        }
    }
    if (shadow_only) return;
    if (air) {
        draw_aircraft(buffer, clip, sprites, index, body, screen_x, screen_y, ground_y, remap, unit->group);
        return;
    }
    blit_unit_sprite(buffer, clip, sprites, index, body, screen_x, screen_y, remap, shade, world, unit, s, i);
    int turret = template->turret_element;
    if (turret >= 0 && turret < MAX_GRAPHICS_ELEMENTS) {
        int turret_rotation = template->facing_frame[unit->turret_facing & 31];
        if (turret_rotation >= templates->unit_rotations[turret]) turret_rotation = 0;
        int turret_x = screen_x, turret_y = screen_y;
        if (unit->ticks_since_shot == 0) {
            /* recoil in the tick of a shot: two pixels back along the turret
               facing (0x41106d, tables at radius 64) */
            turret_x -= fixed_to_int(world->trig.sine[unit->turret_facing & 31][64]);
            turret_y += fixed_to_int(world->trig.cosine[unit->turret_facing & 31][64]);
        }
        blit_unit_sprite(buffer, clip, sprites, index, index->unit[turret][0][turret_rotation], turret_x, turret_y, remap,
                         shade, world, unit, s, i);
    }
}

static SideColours side_colours(const World *world, const ShadeTables *shade, int s)
{
    const Side *side = &world->sides[s];
    SideColours colours = {shade->house[side->colour & 7], shade->half, world->data->house_colours[side->colour & 7]};
    return colours;
}

void map_view_draw_units(Framebuffer *buffer, const MapView *view, const World *world,
                         const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade, int layer)
{
    const ClipRect clip = {0, VIEW_TOP, VIEW_WIDTH, VIEW_TOP + VIEW_HEIGHT};
    for (int s = 0; s < SIDE_COUNT; s++) {
        const SideColours colours = side_colours(world, shade, s);
        const Side *side = &world->sides[s];
        for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(side, i)->next) {
            draw_unit(buffer, &clip, view, world, sprites, index, shade, &colours, s, i, layer);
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

/* The values a building's foundation and display record share. */
typedef struct BuildingLook {
    const BuildingTemplate *template;
    int element;
    int screen_x, screen_y;     /* the bottom-left corner on the screen */
    bool damaged, flash, transforming;
    int frames, transform_frame, transform_sprite;
} BuildingLook;

static bool building_look(const World *world, const MapView *view, const SpriteIndex *index, const Building *building,
                          BuildingLook *look)
{
    const Templates *templates = &world->data->templates;
    look->template = &templates->buildings[building->template_index];
    if (look->template->kind == BUILDING_KIND_CONCRETE) return false;
    look->element = look->template->element;
    if (look->element < 0 || look->element >= MAX_GRAPHICS_ELEMENTS) return false;
    /* drawn whatever the shroud: the shroud pass covers it; sprites are
       anchored on the bottom edge of the building (hot spots point below) */
    look->screen_x = (building->x >> 16) - view->scroll_x;
    look->screen_y = (building->y >> 16) - view->scroll_y + VIEW_TOP;
    look->damaged = building->hit_points < look->template->hit_points / 2;
    look->flash = (building->flash_countdown & 2) != 0;
    look->frames = templates->building_element_images[look->element];
    look->transforming = (building->flags & (BUILDING_BUILD_UP_ANIMATION | BUILDING_SELL_ANIMATION)) != 0;
    look->transform_frame = building->build_up_counter / 3;
    if (look->transform_frame >= ANIMATION_SET_FRAMES) look->transform_frame = ANIMATION_SET_FRAMES - 1;
    look->transform_sprite = index->buildup_set[look->template->buildup_set][look->transform_frame];
    return true;
}

/* Foundations (0x40f540): the base image (the damaged base below half hit
   points for elements without frames), hidden while building up or selling
   until the frame reaches the one the body appears at (0x40f67f). */
static void draw_foundation(Framebuffer *buffer, const ClipRect *clip, const World *world, const MapView *view,
                            const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade,
                            const SideColours *remap, const Building *building)
{
    BuildingLook look;
    if (!building_look(world, view, index, building, &look)) return;
    if (look.transforming && look.transform_frame < look.template->buildup_body_frame) return;
    int base = look.frames == 0 && look.damaged ? index->building_damaged[look.element][0] : index->building_base[look.element];
    blit_building_sprite(buffer, clip, sprites, base, look.screen_x, look.screen_y, remap, shade, look.flash, false);
}

/* A building's display record (0x4107c0 .. 0x41090c, drawn at 0x410c0b ..
   0x411440): A the body frame, B the turret, C the overlay, then the
   blinking repair spanner. Returns image A as the record holds it: the
   undamaged body frame, or the build-up frame while that replaces the
   body; SPRITE_NONE for elements without frames. */
static int draw_building_record(Framebuffer *buffer, const ClipRect *clip, const World *world, const MapView *view,
                                const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade,
                                const SideColours *remap, const Side *side, uint16_t i)
{
    const Templates *templates = &world->data->templates;
    const Building *building = &side_object_const(side, i)->as.building;
    BuildingLook look;
    if (!building_look(world, view, index, building, &look)) return SPRITE_NONE;
    const BuildingTemplate *template = look.template;
    int element = look.element;
    int body = SPRITE_NONE, image_a = SPRITE_NONE;
    if (look.frames > 0) {
        int frame = building->frame;
        if (template->kind == BUILDING_KIND_SILO && side->spice_capacity > 0) {
            frame = 3 * side->spice / side->spice_capacity;
            if (frame > look.frames - 1) frame = look.frames - 1;
        }
        if (frame >= look.frames) frame = 0;
        body = index->building_frame[element][frame];
        image_a = body;
        if (look.damaged && !look.transforming && index->building_damaged[element][frame] != SPRITE_NONE) {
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
    if (look.transforming) {
        if (body == SPRITE_NONE || look.transform_frame < template->buildup_body_frame) {
            body = look.transform_sprite;    /* the build-up / sell frame replaces body and turret */
            image_a = body;
            turret_sprite = SPRITE_NONE;
        } else {
            overlay = look.transform_sprite; /* drawn over the body from that frame on */
        }
    } else if ((building->flags & (BUILDING_FACTORY_BUSY | BUILDING_ONE_SHOT_ACTIVITY))
               && (building->flags & BUILDING_HAS_ACTIVITY) && !look.damaged) {
        /* the activity overlay; its rate is read from the template whose index
           equals the activity set (0x4108c6) */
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
    int x = look.screen_x, y = look.screen_y;
    blit_building_sprite(buffer, clip, sprites, body, x + shift_x, y + shift_y, remap, shade, look.flash, false);
    if (turret_sprite != SPRITE_NONE) {
        blit_building_sprite(buffer, clip, sprites, turret_sprite, x + template->exit_x, y + template->exit_y, remap, shade,
                             look.flash, false);
    }
    blit_building_sprite(buffer, clip, sprites, overlay, x, y, remap, shade, look.flash, additive);
    if ((building->flags & BUILDING_REPAIR_ON) && ((i + world->ticks) & 0x20)) {
        /* the repair spanner blinks on every repairing building, centred on
           the body image, or the base image without one (0x411418) */
        int centre_sprite = body != SPRITE_NONE ? body : index->building_base[element];
        int spanner = index->spanner;
        if (centre_sprite != SPRITE_NONE && (size_t)centre_sprite < sprites->count
            && spanner != SPRITE_NONE && (size_t)spanner < sprites->count) {
            const ResourceImage *centre = &sprites->images[centre_sprite];
            const ResourceImage *mark = &sprites->images[spanner];
            framebuffer_blit_image(buffer, clip, mark, x + centre->width / 2 - centre->hot_spot_x - mark->width / 2,
                                   y + centre->height / 2 - centre->hot_spot_y - mark->height / 2, NULL);
        }
    }
    return image_a;
}

/* One entry of the display list (0x4fcd40, 1,000 records of 52 bytes). */
typedef struct DisplayRecord {
    uint8_t kind;               /* OBJECT_BUILDING or OBJECT_UNIT */
    uint8_t side;
    uint16_t index;
    int x, y;                   /* the screen position */
    int sort_y;
    int next;                   /* -1 at the tail */
} DisplayRecord;

#define DISPLAY_LIST_SIZE 1000
#define DISPLAY_MARGIN 128      /* objects this far outside the view still join the list */

/* AddToDisplayList (0x412260): objects within 128 px of the view go in
   before the first record whose key is greater or equal, so of equal keys
   the one added last is drawn first. */
static void display_add(DisplayRecord *records, int *count, int *head, uint8_t kind, int side, uint16_t index,
                        int x, int y, int sort_y)
{
    if (x - DISPLAY_MARGIN >= VIEW_WIDTH || x + DISPLAY_MARGIN <= 0) return;
    if (y - DISPLAY_MARGIN >= VIEW_TOP + VIEW_HEIGHT || y + DISPLAY_MARGIN <= VIEW_TOP) return;
    if (*count >= DISPLAY_LIST_SIZE) return;    /* "Sort list too large" */
    int slot = (*count)++;
    records[slot] = (DisplayRecord){kind, (uint8_t)side, index, x, y, sort_y, -1};
    int previous = -1, current = *head;
    while (current >= 0 && records[current].sort_y < sort_y) {
        previous = current;
        current = records[current].next;
    }
    records[slot].next = current;
    if (previous < 0) *head = slot;
    else records[previous].next = slot;
}

/* The sand specks (0x4457d0): one pixel each inside the view and not on a
   fully hidden cell; the colour is the tile pixel, darkened by row 2 of
   the DARKEN table in 8-bit mode or scaled by 0.85 per channel in 16-bit
   mode (0x4458d0). */
static void draw_particles(Framebuffer *buffer, const MapView *view, const World *world, const Resource *tiles,
                           const ShadeTables *shade)
{
    const ParticleList *list = &world->particles;
    if (list->count == 0) return;
    for (int i = 0; i < PARTICLE_COUNT; i++) {
        const Particle *particle = &list->items[i];
        if (!particle->active) continue;
        int map_x = (int)particle->x, map_y = (int)particle->y;
        int x = map_x - view->scroll_x, y = map_y + VIEW_TOP - view->scroll_y;
        if (x <= 0 || x >= VIEW_WIDTH || y <= VIEW_TOP || y >= VIEW_TOP + VIEW_HEIGHT) continue;
        int cell_x = map_x >> 5, cell_y = map_y >> 5;
        if (map_contains(&world->map, cell_x, cell_y) && shroud_is_hidden(&world->map.cells[cell_y * world->map.width + cell_x])) {
            continue;
        }
        if (particle->tile >= tiles->count) continue;
        const ResourceImage *tile = &tiles->images[particle->tile];
        if (tile->pixels == NULL || particle->tile_x >= tile->width || particle->tile_y >= tile->height) continue;
        int offset = y * SCREEN_WIDTH + x;
        int source = particle->tile_y * tile->width + particle->tile_x;
        if (tile->depth == 16) {
            uint16_t colour = ((const uint16_t *)(const void *)tile->pixels)[source];
            int red = (int)(((colour >> 10) & 31) * 0.85f), green = (int)(((colour >> 5) & 31) * 0.85f);
            int blue = (int)((colour & 31) * 0.85f);
            if (buffer->true_colour) buffer->rgb[offset] = (uint16_t)((red << 10) | (green << 5) | blue);
        } else {
            uint8_t colour = shade->darken[2][tile->pixels[source]];
            framebuffer_put(buffer, x, y, colour);
        }
    }
}

/* BlitVehicles' first loop (0x410639 .. 0x410694): every active special
   entry shows Crate.bmp cell `+4` (0 for crates, 4 .. 7 for a spice bloom's
   stages) at its cell, without hot spot. */
static void draw_specials(Framebuffer *buffer, const ClipRect *clip, const MapView *view, const World *world,
                          const Resource *sprites, const SpriteIndex *index)
{
    for (int i = 0; i < SPECIAL_COUNT; i++) {
        const SpecialEntry *entry = &world->specials.entries[i];
        if (entry->active != 1 || entry->puff_count >= 8) continue;
        int sprite = index->crate[entry->puff_count];
        if (sprite == SPRITE_NONE || (size_t)sprite >= sprites->count) continue;
        framebuffer_blit_image(buffer, clip, &sprites->images[sprite], entry->x * TILE_SIZE - view->scroll_x,
                               entry->y * TILE_SIZE + VIEW_TOP - view->scroll_y, NULL);
    }
}

void map_view_draw_ground(Framebuffer *buffer, const MapView *view, const World *world,
                          const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade,
                          const Resource *tiles, DisplayRecordHook hook, void *context)
{
    const ClipRect clip = {0, VIEW_TOP, VIEW_WIDTH, VIEW_TOP + VIEW_HEIGHT};
    /* infantry under a vehicle first (0x4126d0) */
    for (int s = 0; s < SIDE_COUNT; s++) {
        const SideColours colours = side_colours(world, shade, s);
        const Side *side = &world->sides[s];
        for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(side, i)->next) {
            if (side_object_const(side, i)->as.unit.flags & UNIT_UNDER_VEHICLE) {
                draw_unit(buffer, &clip, view, world, sprites, index, shade, &colours, s, i, 0);
            }
        }
    }
    /* the foundations of every building (0x40f540) */
    for (int s = 0; s < SIDE_COUNT; s++) {
        const SideColours colours = side_colours(world, shade, s);
        const Side *side = &world->sides[s];
        for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(side, i)->next) {
            draw_foundation(buffer, &clip, world, view, sprites, index, shade, &colours, &side_object_const(side, i)->as.building);
        }
    }
    /* the sand particles (0x4457d0) */
    draw_particles(buffer, view, world, tiles, shade);
    draw_specials(buffer, &clip, view, world, sprites, index);
    /* the display list: per side the buildings, then the ground units, sorted
       by their screen y (skirted buildings 32 px higher) */
    static DisplayRecord records[DISPLAY_LIST_SIZE];
    int count = 0, head = -1;
    const Templates *templates = &world->data->templates;
    for (int s = 0; s < SIDE_COUNT; s++) {
        const Side *side = &world->sides[s];
        for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(side, i)->next) {
            const Building *building = &side_object_const(side, i)->as.building;
            const BuildingTemplate *template = &templates->buildings[building->template_index];
            if (template->kind == BUILDING_KIND_CONCRETE || (building->flags & BUILDING_CAPTURE_MARK)) continue;
            int x = (building->x >> 16) - view->scroll_x;
            int y = (building->y >> 16) - view->scroll_y + VIEW_TOP;
            int sort_y = (template->initial_flags & BUILDING_HAS_SKIRT) ? y - 32 : y;
            display_add(records, &count, &head, OBJECT_BUILDING, s, i, x, y, sort_y);
        }
        for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(side, i)->next) {
            const Unit *unit = &side_object_const(side, i)->as.unit;
            if (unit->flags & (UNIT_AIR | UNIT_CARRIED | UNIT_NOT_DRAWN | UNIT_UNDER_VEHICLE)) continue;
            int x = (unit->x >> 16) - view->scroll_x;
            int y = (unit->y >> 16) - (unit->altitude >> 16) - view->scroll_y + VIEW_TOP;
            display_add(records, &count, &head, OBJECT_UNIT, s, i, x, y, y);
        }
    }
    for (int r = head; r >= 0; r = records[r].next) {
        const SideColours colours = side_colours(world, shade, records[r].side);
        const Side *side = &world->sides[records[r].side];
        DisplayRecordInfo info = {(ObjectKind)records[r].kind, records[r].side, records[r].index, records[r].x,
                                  records[r].y, SPRITE_NONE};
        if (records[r].kind == OBJECT_BUILDING) {
            info.image_a = draw_building_record(buffer, &clip, world, view, sprites, index, shade, &colours, side,
                                                records[r].index);
        } else {
            draw_unit(buffer, &clip, view, world, sprites, index, shade, &colours, records[r].side, records[r].index, 0);
        }
        if (hook != NULL) hook(context, &info);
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
            /* 0x40f850: the sonic wave (0x800) turns its sprite into a lens over
               the frame; otherwise the ground shadow (flag 0x02), then the bullet
               at its height, additive with flag 0x200 */
            if (bullet->flags & 0x800) {
                framebuffer_blit_lens(buffer, &clip, x - image->hot_spot_x, y - image->hot_spot_y, image->width, shade->half);
                continue;
            }
            if (bullet->flags & 0x02) {
                framebuffer_blit_shadow(buffer, &clip, image, x - image->hot_spot_x, ground_y - image->hot_spot_y, shade->half);
            }
            blit_effect(buffer, &clip, sprites, sprite, x, y, bullet->flags & 0x200, &colours, shade);
        }
    }
}
