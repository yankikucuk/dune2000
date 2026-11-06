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

void map_view_draw_units(Framebuffer *buffer, const MapView *view, const World *world,
                         const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade)
{
    const ClipRect clip = {0, VIEW_TOP, VIEW_WIDTH, VIEW_TOP + VIEW_HEIGHT};
    const Templates *templates = &world->data->templates;
    for (int pass = 0; pass < 2; pass++) {          /* ground units first, then air */
        for (int s = 0; s < SIDE_COUNT; s++) {
            const Side *side = &world->sides[s];
            const SideColours colours = {shade->house[side->colour & 7], shade->half, world->data->house_colours[side->colour & 7]};
            const SideColours *remap = &colours;
            for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(side, i)->next) {
                const Unit *unit = &side_object_const(side, i)->as.unit;
                bool air = (unit->flags & UNIT_AIR) != 0;
                if (air != (pass == 1) || (unit->flags & UNIT_NOT_DRAWN)) {
                    continue;
                }
                /* no shroud test here: like the display list (0x412260) and the
                   air pass (0x411da0) every unit is drawn and the shroud pass
                   afterwards hides or darkens it */
                const UnitTemplate *template = &templates->units[unit->template_index];
                int element = template->body_element;
                if (element < 0 || element >= MAX_GRAPHICS_ELEMENTS) {
                    continue;
                }
                int screen_x = (unit->x >> 16) - view->scroll_x;
                int screen_y = (unit->y >> 16) - (unit->altitude >> 16) - view->scroll_y + VIEW_TOP;
                int rotation = unit->animation_id >= ANIMATION_DEATH_FIRST
                             ? unit->animation_id - ANIMATION_DEATH_FIRST : template->facing_frame[unit->facing & 31];
                int row = unit->animation_frame;
                if (row >= templates->unit_frames[element]) {
                    row = templates->unit_frames[element] > 0 ? templates->unit_frames[element] - 1 : 0;
                }
                if (rotation >= templates->unit_rotations[element]) {
                    rotation = 0;
                }
                blit_sprite(buffer, &clip, sprites, index->unit[element][row][rotation], screen_x, screen_y, remap);
                int turret = template->turret_element;
                if (turret >= 0 && turret < MAX_GRAPHICS_ELEMENTS) {
                    int turret_rotation = template->facing_frame[unit->turret_facing & 31];
                    if (turret_rotation >= templates->unit_rotations[turret]) turret_rotation = 0;
                    blit_sprite(buffer, &clip, sprites, index->unit[turret][0][turret_rotation], screen_x, screen_y, remap);
                }
            }
        }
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
            int frames = templates->building_element_images[element];
            if (building->flags & BUILDING_BUILD_UP_ANIMATION) {
                int frame = building->build_up_counter / 3;
                if (frame < template->buildup_body_frame) {
                    blit_sprite(buffer, &clip, sprites, index->buildup_set[template->buildup_set][frame < ANIMATION_SET_FRAMES ? frame : 0],
                                screen_x, screen_y, remap);
                    continue;
                }
            }
            if (frames == 0 && damaged) {
                blit_sprite(buffer, &clip, sprites, index->building_damaged[element][0], screen_x, screen_y, remap);
            } else {
                blit_sprite(buffer, &clip, sprites, index->building_base[element], screen_x, screen_y, remap);
            }
            if (frames > 0) {
                int frame = building->frame;
                if (template->kind == BUILDING_KIND_SILO && side->spice_capacity > 0) {
                    frame = 3 * side->spice / side->spice_capacity;
                    if (frame > frames - 1) frame = frames - 1;
                }
                if (frame >= frames) frame = 0;
                int sprite = damaged ? index->building_damaged[element][frame] : index->building_frame[element][frame];
                blit_sprite(buffer, &clip, sprites, sprite, screen_x, screen_y, remap);
            }
            int turret = template->turret_element;
            if (turret >= 0 && turret < MAX_GRAPHICS_ELEMENTS) {
                int facing_frame = template->turret_facing_frame[building->turret_facing & 31];
                blit_sprite(buffer, &clip, sprites, index->building_frame[turret][facing_frame < BUILDING_FRAMES ? facing_frame : 0],
                            screen_x + template->exit_x, screen_y + template->exit_y, remap);
            }
            if ((building->flags & (BUILDING_FACTORY_BUSY | BUILDING_ONE_SHOT_ACTIVITY)) && (building->flags & BUILDING_HAS_ACTIVITY)) {
                int rate = template->activity_rate > 0 ? template->activity_rate : 1;
                int frame = building->activity_counter / rate;
                blit_sprite(buffer, &clip, sprites, index->activity_set[template->activity_set][frame < ANIMATION_SET_FRAMES ? frame : 0],
                            screen_x, screen_y, remap);
            }
        }
    }
}
