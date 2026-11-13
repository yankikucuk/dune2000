#include "render/map_view.h"
#include "core/building.h"
#include "core/shroud.h"
#include "core/unit.h"
#include "render/image_blit.h"

#include <math.h>

#define LAST_SIDE (SIDE_COUNT - 1)        /* gSideCount_7942d0 is 8 */
#define HIGH_LAYER_FROM (20 << 16)        /* explosions and air units from 20 px up form the second layer */
#define SPECIAL_ID_EX_HARV 64             /* 0x6cec58: EX_HARV, the refinery docking frames */
#define DISPLAY_LIST_SIZE 1000            /* 0x4fcd40 */
#define DISPLAY_MARGIN 128                /* objects this far outside the view still join the list */
#define SKIRT_KEY_LIFT 32                 /* building template flag 0x200000 sorts one cell earlier */
#define CARGO_DROP (10 << 16)             /* the delivered unit hangs 10 px below the carryall */
#define CONTROL_GROUP_NONE_FROM 10        /* +0x28 values of 10 and up (0xff) mean no group */
#define CLASS_WALL BUILDING_KIND_WALL     /* 0xe */
#define CLASS_TURRET BUILDING_KIND_TURRET /* 0x10 */

static const ClipRect VIEW_CLIP = {0, VIEW_TOP, VIEW_WIDTH, VIEW_TOP + VIEW_HEIGHT};

static int floor_div(int value, int divisor)
{
    int quotient = value / divisor;
    if ((value % divisor != 0) && ((value < 0) != (divisor < 0))) {
        quotient--;
    }
    return quotient;
}

/* 16.16 to pixels, rounding toward zero (`cdq; and edx, 0xffff; add; sar 0x10`). */
static int pixels_of(int32_t value)
{
    return (value + (value < 0 ? 0xffff : 0)) >> 16;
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

/* A sprite of the index, or NULL for none. */
static const ResourceImage *sprite_at(const Resource *sprites, int sprite)
{
    if (sprite == SPRITE_NONE || sprite < 0 || (size_t)sprite >= sprites->count) return NULL;
    const ResourceImage *image = &sprites->images[sprite];
    return image->pixels != NULL ? image : NULL;
}

/* ---- terrain and shroud (map-tiles.md) ---- */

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
    return SPRITE_NONE;     /* 0x40b768: test eax, 0x10000; je 0x40b7dc - neither bit, no crater */
}

/* The visible cell window of both map passes (0x40b5b4 .. 0x40b661):
   the view origin split into the cell and the C remainder inside it,
   screen positions from -remainder in steps of 32. The original walks
   one column and one row past the view without a map test; those cells
   land outside the clip, so the port stops at the map edge. */
typedef struct CellWalk {
    int fraction_x, fraction_y;
    int first_x, first_y;
} CellWalk;

static CellWalk cell_walk(const MapView *view)
{
    CellWalk walk;
    walk.fraction_x = view->scroll_x - floor_div(view->scroll_x, TILE_SIZE) * TILE_SIZE;
    walk.fraction_y = view->scroll_y - floor_div(view->scroll_y, TILE_SIZE) * TILE_SIZE;
    walk.first_x = (view->scroll_x - walk.fraction_x) / TILE_SIZE;
    walk.first_y = (view->scroll_y - walk.fraction_y) / TILE_SIZE;
    return walk;
}

/* The crater over a cell just drawn (0x40b6cf .. 0x40b7d4): BlitClipTImage
   (no image offset) shifted by the jitter of the cell's diagonal; the
   original's second index is the diagonal + 16, the same entry mod 16.
   The 8-bit remap is the identity the pointer draw left (0x40b345). */
static void draw_crater(Framebuffer *buffer, const CraterSprites *craters, const MapCell *cell, int tile_x, int tile_y,
                        int x, int y, const ShadeTables *shade)
{
    const ResourceImage *image = sprite_at(craters->sprites, map_view_crater_sprite(craters->index, cell, tile_x, tile_y));
    if (image == NULL) return;
    int diagonal = (tile_x + tile_y) % 16;
    image_blit_keyed(buffer, &VIEW_CLIP, x + craters->jitter_x[diagonal], y + craters->jitter_y[diagonal], image, NULL, shade);
}

void map_view_draw_tiles(Framebuffer *buffer, const MapView *view, const Map *map,
                         const Resource *tileset, bool draw_shroud, const CraterSprites *craters)
{
    CellWalk walk = cell_walk(view);
    for (int y = -walk.fraction_y, tile_y = walk.first_y; y < VIEW_HEIGHT - walk.fraction_y + TILE_SIZE; y += TILE_SIZE, tile_y++) {
        for (int x = -walk.fraction_x, tile_x = walk.first_x; x < VIEW_WIDTH - walk.fraction_x + TILE_SIZE;
             x += TILE_SIZE, tile_x++) {
            if (!map_contains(map, tile_x, tile_y)) continue;
            const MapCell *cell = &map->cells[tile_y * map->width + tile_x];
            if (draw_shroud && (cell->shroud & 0xf) == 1) continue;
            if (cell->tile < tileset->count) image_blit_copy(buffer, &VIEW_CLIP, x, y + VIEW_TOP, &tileset->images[cell->tile]);
            if (craters != NULL) draw_crater(buffer, craters, cell, tile_x, tile_y, x, y + VIEW_TOP, craters->shade);
        }
    }
}

void map_view_draw_shroud(Framebuffer *buffer, const MapView *view, const Map *map,
                          const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade)
{
    CellWalk walk = cell_walk(view);
    for (int y = -walk.fraction_y, tile_y = walk.first_y; y < VIEW_HEIGHT - walk.fraction_y + TILE_SIZE; y += TILE_SIZE, tile_y++) {
        for (int x = -walk.fraction_x, tile_x = walk.first_x; x < VIEW_WIDTH - walk.fraction_x + TILE_SIZE;
             x += TILE_SIZE, tile_x++) {
            if (!map_contains(map, tile_x, tile_y)) continue;
            const MapCell *cell = &map->cells[tile_y * map->width + tile_x];
            unsigned shape = cell->shroud & 0xf;
            if (shape == 0) continue;
            /* the image table is indexed by the whole byte: shape + 16 * parity */
            const ResourceImage *image = sprite_at(sprites, index->shroud[cell->shroud & 0x3f]);
            if (image == NULL) continue;
            if (shape == 1) image_blit_clear_area(buffer, &VIEW_CLIP, x, y + VIEW_TOP, image);
            else image_blit_shade(buffer, &VIEW_CLIP, x, y + VIEW_TOP, image, shade);
        }
    }
}

/* ---- side colours ---- */

/* What a draw of side `s` sets up: the 8-bit remap gRemap_79416c
   (0x6d1e90 + colour * 256) and the 16-bit ramp copied into each image's
   palette before it is drawn (gHouseColourRamps_77f788 + colour * 32). */
typedef struct SideColours {
    const uint8_t *remap;
    const uint16_t *ramp;
} SideColours;

static SideColours side_colours(const World *world, const ShadeTables *shade, int s)
{
    int colour = world->sides[s].colour & 7;
    SideColours colours = {shade->house[colour], world->data->house_colours[colour]};
    return colours;
}

const uint8_t *map_view_last_side_remap(const World *world, const ShadeTables *shade)
{
    return shade->house[world->sides[LAST_SIDE].colour & 7];
}

/* ---- units: image choice (units.md, object-overlays.md) ---- */

/* The body frame of a ground unit (0x410980 .. 0x410ae4): the template's
   frame for the facing, or the death sequence - 9; the harvester (class 1)
   with a non-zero animation frame shows EX_HARV instead. Port-only: frames
   and rotations past the loaded counts fall back to the last / first. */
static const ResourceImage *unit_body(const World *world, const Resource *sprites, const SpriteIndex *index, const Unit *unit)
{
    const Templates *templates = &world->data->templates;
    const UnitTemplate *template = &templates->units[unit->template_index];
    if (template->special_kind == KIND_HARVESTER && unit->animation_frame != 0) {
        int harvest = templates->special_ids[SPECIAL_ID_EX_HARV];
        if (harvest >= MAX_EXPLOSION_TEMPLATES || unit->animation_frame >= EXPLOSION_FRAMES) return NULL;
        return sprite_at(sprites, index->explosion[harvest][unit->animation_frame]);
    }
    int element = template->body_element;
    if (element < 0 || element >= MAX_GRAPHICS_ELEMENTS) return NULL;
    int rotation = template->facing_frame[unit->facing & 31];
    if (unit->animation_id >= ANIMATION_DEATH_FIRST) rotation = unit->animation_id - ANIMATION_DEATH_FIRST;
    int row = unit->animation_frame;
    if (row >= UNIT_ANIMATION_ROWS) row = UNIT_ANIMATION_ROWS - 1;
    if (rotation < 0 || rotation >= UNIT_ROTATIONS) rotation = 0;
    return sprite_at(sprites, index->unit[element][row][rotation]);
}

/* The turret image (0x410b6b): frame 0 of the turret group, rotation by
   the template's facing table at the turret facing. */
static const ResourceImage *unit_turret(const World *world, const Resource *sprites, const SpriteIndex *index, const Unit *unit)
{
    const UnitTemplate *template = &world->data->templates.units[unit->template_index];
    int turret = template->turret_element;
    if (turret < 0 || turret >= MAX_GRAPHICS_ELEMENTS) return NULL;
    int rotation = template->facing_frame[unit->turret_facing & 31];
    if (rotation >= UNIT_ROTATIONS) return NULL;
    return sprite_at(sprites, index->unit[turret][0][rotation]);
}

/* The image of the air pass (0x411e5a / 0x41210f): only the facing frame
   and the animation frame, no death sequence or harvester frames. */
static const ResourceImage *air_image(const World *world, const Resource *sprites, const SpriteIndex *index, int template_index,
                                      const Unit *unit)
{
    const UnitTemplate *template = &world->data->templates.units[template_index];
    int element = template->body_element;
    if (element < 0 || element >= MAX_GRAPHICS_ELEMENTS) return NULL;
    int rotation = template->facing_frame[unit->facing & 31];
    int row = unit->animation_frame;
    if (row >= UNIT_ANIMATION_ROWS || rotation >= UNIT_ROTATIONS) return NULL;
    return sprite_at(sprites, index->unit[element][row][rotation]);
}

/* The stealth shimmer of a unit: gStealthImages_77f890[(slot + ticks) & 15]. */
static const ResourceImage *shimmer_of(const World *world, const Resource *sprites, const SpriteIndex *index, uint16_t slot)
{
    return sprite_at(sprites, index->stealth[(slot + world->ticks) & 15]);
}

/* ---- the infantry on vehicle cells (0x4126d0) ---- */

static void draw_infantry_on_vehicle(Framebuffer *buffer, const MapView *view, const World *world, const Resource *sprites,
                                     const SpriteIndex *index, const ShadeTables *shade, int s, uint16_t i,
                                     const SideColours *colours, DisplayRecordHook hook, void *context)
{
    const Unit *unit = &side_object_const(&world->sides[s], i)->as.unit;
    const UnitTemplate *template = &world->data->templates.units[unit->template_index];
    if (!(unit->flags & UNIT_UNDER_VEHICLE) || !template->infantry || (unit->flags & UNIT_NOT_DRAWN)) return;
    const ResourceImage *image = unit_body(world, sprites, index, unit);
    int x = pixels_of(unit->x) - view->scroll_x;
    int y = pixels_of(unit->y) - pixels_of(unit->altitude) + VIEW_TOP - view->scroll_y;
    if (image != NULL) {
        image_blit_set_house_ramp(image, colours->ramp);
        int left = x - image->hot_spot_x, top = y - image->hot_spot_y;
        if (unit->flash_countdown & 2) {
            image_blit_grey(buffer, &VIEW_CLIP, left, top, image, true, shade);
        } else if (!(unit->flags & UNIT_HIDDEN) && unit->cloak_timer == 0) {
            image_blit_keyed(buffer, &VIEW_CLIP, left, top, image, colours->remap, shade);
        } else {
            if (s == world->local_side) {
                image_blit_subtract(buffer, &VIEW_CLIP, left, top, image, shimmer_of(world, sprites, index, i), shade);
            }
            if (unit->cloak_timer != 0) {
                /* faithful: the fade images run the other way round than in
                   BlitVehicles (0x412911 .. 0x412986) */
                int step = unit->cloak_timer >> 1;
                int fade = (unit->flags & UNIT_HIDDEN) ? step : 11 - step;
                if (fade >= 0 && fade < 12) {
                    image_blit_masked(buffer, &VIEW_CLIP, left, top, image, sprite_at(sprites, index->unstealth[fade]),
                                      colours->remap, shade);
                }
            }
        }
    }
    if (hook != NULL && unit->selected) {
        DisplayRecordInfo info = {OBJECT_UNIT, s, i, x, y, SPRITE_NONE, false};
        hook(context, &info);
    }
}

/* ---- buildings (buildings-bullets-explosions.md, units.md) ---- */

static bool below_half(const Building *building, const BuildingTemplate *template)
{
    return (uint32_t)building->hit_points < ((uint32_t)template->hit_points >> 1);
}

static bool has_main_picture(const SpriteIndex *index, int element)
{
    return index->building_frame[element][0] != SPRITE_NONE;
}

/* The active animation overlay (0x4108a7 / 0x40f740): its frame divides
   the ticks by +0x85 of the template whose index is the animation row
   (faithful quirk). NULL when it is not shown. */
static const ResourceImage *activity_overlay(const World *world, const Resource *sprites, const SpriteIndex *index,
                                             const Building *building, const BuildingTemplate *template)
{
    const Templates *templates = &world->data->templates;
    if (!(building->flags & (BUILDING_FACTORY_BUSY | BUILDING_ONE_SHOT_ACTIVITY))) return NULL;
    if (!(building->flags & BUILDING_HAS_ACTIVITY)) return NULL;
    if (below_half(building, template) || (building->flags & (BUILDING_BUILD_UP_ANIMATION | BUILDING_SELL_ANIMATION))) return NULL;
    int row = template->activity_set;
    int rate = row < templates->building_count ? templates->buildings[row].activity_rate : 0;
    if (rate == 0) return NULL;   /* a divide by zero in the original; no shipped row has rate 0 */
    int frame = building->activity_counter / rate;
    if (frame >= ANIMATION_SET_FRAMES) return NULL;
    return sprite_at(sprites, index->activity_set[row][frame]);
}

/* BlitBuildingFoundation (0x40f540) for one building. */
static void draw_foundation(Framebuffer *buffer, const MapView *view, const World *world, const Resource *sprites,
                            const SpriteIndex *index, const ShadeTables *shade, const SideColours *colours,
                            const Building *building)
{
    const BuildingTemplate *template = &world->data->templates.buildings[building->template_index];
    int element = template->element;
    if ((building->flags & BUILDING_CAPTURE_MARK) || element < 0 || element >= MAX_GRAPHICS_ELEMENTS) return;
    bool busy = (building->flags & (BUILDING_BUILD_UP_ANIMATION | BUILDING_SELL_ANIMATION)) != 0;
    bool flat = !has_main_picture(index, element);
    const ResourceImage *image = flat && below_half(building, template) && !busy
                               ? sprite_at(sprites, index->building_damaged[element][0])
                               : sprite_at(sprites, index->building_base[element]);
    if (image == NULL) return;
    image_blit_set_house_ramp(image, colours->ramp);
    if (busy && building->build_up_counter / 3 < template->buildup_body_frame) return;
    int x = pixels_of(building->x) - view->scroll_x;
    int y = pixels_of(building->y) + VIEW_TOP - view->scroll_y;
    if (building->flash_countdown & 2) {
        image_blit_grey(buffer, &VIEW_CLIP, x - image->hot_spot_x, y - image->hot_spot_y, image, true, shade);
    } else {
        image_blit_keyed(buffer, &VIEW_CLIP, x - image->hot_spot_x, y - image->hot_spot_y, image, colours->remap, shade);
    }
    if (!flat) return;
    const ResourceImage *overlay = activity_overlay(world, sprites, index, building, template);
    if (overlay != NULL) {
        image_blit_keyed(buffer, &VIEW_CLIP, x - overlay->hot_spot_x, y - overlay->hot_spot_y, overlay, colours->remap, shade);
    }
}

/* ---- the display list (AddToDisplayList 0x412260, BlitVehicles 0x410600) ---- */

typedef struct DisplayNode {
    uint8_t kind;               /* OBJECT_BUILDING or OBJECT_UNIT */
    uint8_t side;
    uint16_t index;
    int x, y;                   /* +0x00, +0x04: screen position */
    const ResourceImage *body;  /* +0x10 */
    const ResourceImage *turret;/* +0x14 */
    const ResourceImage *overlay;/* +0x18 */
    bool additive;              /* +0x30 & 4: the overlay through BlitTImageAdd */
    int key;                    /* +0x2c */
    int next;                   /* +0x1c, -1 at the tail */
} DisplayNode;

typedef struct DisplayList {
    DisplayNode nodes[DISPLAY_LIST_SIZE];
    int count;
    int head;
} DisplayList;

/* AddToDisplayList: objects within 128 px of the view go in before the
   first node whose key is greater or equal, so of equal keys the one added
   last is drawn first. A full list is the fatal 'Sort list too large' in
   the original; the port drops the object. */
static void display_add(DisplayList *list, const DisplayNode *node)
{
    if (node->x - DISPLAY_MARGIN >= VIEW_CLIP.right || node->x + DISPLAY_MARGIN <= VIEW_CLIP.left) return;
    if (node->y - DISPLAY_MARGIN >= VIEW_CLIP.bottom || node->y + DISPLAY_MARGIN <= VIEW_CLIP.top) return;
    if (list->count >= DISPLAY_LIST_SIZE) return;
    int slot = list->count++;
    list->nodes[slot] = *node;
    int previous = -1, current = list->head;
    while (current >= 0 && list->nodes[current].key < node->key) {
        previous = current;
        current = list->nodes[current].next;
    }
    list->nodes[slot].next = current;
    if (previous < 0) list->head = slot;
    else list->nodes[previous].next = slot;
}

/* The collection of one building (0x4106c6 .. 0x410918). */
static void collect_building(DisplayList *list, const MapView *view, const World *world, const Resource *sprites,
                             const SpriteIndex *index, int s, uint16_t i)
{
    const Side *side = &world->sides[s];
    const Building *building = &side_object_const(side, i)->as.building;
    const BuildingTemplate *template = &world->data->templates.buildings[building->template_index];
    int element = template->element;
    if ((building->flags & BUILDING_CAPTURE_MARK) || template->kind == BUILDING_KIND_CONCRETE) return;
    bool pictures = element >= 0 && element < MAX_GRAPHICS_ELEMENTS;    /* port: a template without pictures joins without images */
    /* +0x39 is the frame (always 0: only CreateBuilding writes it), walls
       and turrets take +0x20, silos their fill level */
    int frame = template->kind == CLASS_WALL || template->kind == CLASS_TURRET ? building->frame : 0;
    if (template->kind == BUILDING_KIND_SILO) {
        frame = 0;
        if (side->spice_capacity != 0) {
            uint32_t level = (uint32_t)side->spice * 4500u / (uint32_t)side->spice_capacity / 1500u;
            uint32_t last = pictures ? (uint32_t)world->data->templates.building_element_images[element] - 1u : 0u;
            frame = (int)(level < last ? level : last);
        }
    }
    DisplayNode node = {OBJECT_BUILDING, (uint8_t)s, i, 0, 0, NULL, NULL, NULL, false, 0, -1};
    node.body = pictures && frame < BUILDING_FRAMES ? sprite_at(sprites, index->building_frame[element][frame]) : NULL;
    node.x = pixels_of(building->x) - view->scroll_x;
    node.y = pixels_of(building->y) + VIEW_TOP - view->scroll_y;
    int turret = template->turret_element;
    if (turret >= 0 && turret < MAX_GRAPHICS_ELEMENTS) {
        int turret_frame = template->turret_facing_frame[building->turret_facing & 31];
        node.turret = turret_frame < BUILDING_FRAMES ? sprite_at(sprites, index->building_frame[turret][turret_frame]) : NULL;
    }
    if (building->flags & (BUILDING_BUILD_UP_ANIMATION | BUILDING_SELL_ANIMATION)) {
        int step = building->build_up_counter / 3;
        node.overlay = step < ANIMATION_SET_FRAMES ? sprite_at(sprites, index->buildup_set[template->buildup_set][step]) : NULL;
        if (node.body == NULL || step < template->buildup_body_frame) {
            node.body = node.overlay;
            node.overlay = NULL;
            node.turret = NULL;
        }
    } else {
        node.overlay = activity_overlay(world, sprites, index, building, template);
        node.additive = node.overlay != NULL && (template->initial_flags & BUILDING_DRAW_MODE) != 0;
    }
    node.key = (template->initial_flags & BUILDING_HAS_SKIRT) ? node.y - SKIRT_KEY_LIFT : node.y;
    display_add(list, &node);
}

/* The collection of one ground unit (0x410980 .. 0x410bcc). */
static void collect_unit(DisplayList *list, const MapView *view, const World *world, const Resource *sprites,
                         const SpriteIndex *index, int s, uint16_t i)
{
    const Unit *unit = &side_object_const(&world->sides[s], i)->as.unit;
    if (unit->flags & UNIT_UNDER_VEHICLE) return;
    if (unit->flags & (UNIT_AIR | UNIT_CARRIED | UNIT_NOT_DRAWN)) return;
    DisplayNode node = {OBJECT_UNIT, (uint8_t)s, i, 0, 0, NULL, NULL, NULL, false, 0, -1};
    node.body = unit_body(world, sprites, index, unit);
    node.turret = unit_turret(world, sprites, index, unit);
    node.x = pixels_of(unit->x) - view->scroll_x;
    node.y = pixels_of(unit->y) - pixels_of(unit->altitude) + VIEW_TOP - view->scroll_y;
    node.key = node.y;
    display_add(list, &node);
}

/* The body or turret of a unit node (0x410d74 .. 0x410f6b, turret
   0x411044 .. 0x41127b). `x`, `y` are where the plain image goes; the
   foreign shimmer of a turret uses `cloak_x`, `cloak_y` (faithful quirk:
   the body image's offsets and no recoil) and the fade overlay `mask_x`,
   `mask_y` (the image's own offsets, no recoil). */
typedef struct UnitPart {
    const ResourceImage *image;
    int x, y;
    int cloak_x, cloak_y;
    int mask_x, mask_y;
} UnitPart;

static void draw_unit_part(Framebuffer *buffer, const World *world, const Resource *sprites, const SpriteIndex *index,
                           const ShadeTables *shade, const SideColours *colours, const DisplayNode *node, const UnitPart *part)
{
    const Unit *unit = &side_object_const(&world->sides[node->side], node->index)->as.unit;
    const ResourceImage *image = part->image;
    if (unit->flash_countdown & 2) {
        image_blit_grey(buffer, &VIEW_CLIP, part->x, part->y, image, true, shade);
        return;
    }
    bool hidden = (unit->flags & UNIT_HIDDEN) != 0;
    if (!hidden && unit->cloak_timer == 0) {
        image_blit_keyed(buffer, &VIEW_CLIP, part->x, part->y, image, colours->remap, shade);
        return;
    }
    const ResourceImage *shimmer = shimmer_of(world, sprites, index, node->index);
    int step = unit->cloak_timer >> 1;
    if (node->side == world->local_side) {
        image_blit_subtract(buffer, &VIEW_CLIP, part->x, part->y, image, shimmer, shade);
    } else if (unit->cloak_timer != 0) {
        uint8_t threshold = (uint8_t)(hidden ? 11 - step : step);
        image_blit_cloak(buffer, &VIEW_CLIP, part->cloak_x, part->cloak_y, image, shimmer, threshold, shade);
    }
    if (unit->cloak_timer == 0) return;
    int fade = hidden ? 11 - step : step;
    if (fade < 0 || fade >= 12) return;
    image_blit_masked(buffer, &VIEW_CLIP, part->mask_x, part->mask_y, image, sprite_at(sprites, index->unstealth[fade]),
                      colours->remap, shade);
}

/* One building node: body, turret, overlay and the repair spanner
   (0x410c8e .. 0x41151f). Returns the body as drawn (the damaged picture
   included), which the selection marks measure. */
static const ResourceImage *draw_building_node(Framebuffer *buffer, const World *world, const Resource *sprites,
                                               const SpriteIndex *index, const ShadeTables *shade,
                                               const SideColours *colours, const DisplayNode *node)
{
    const Building *building = &side_object_const(&world->sides[node->side], node->index)->as.building;
    const BuildingTemplate *template = &world->data->templates.buildings[building->template_index];
    bool flash = (building->flash_countdown & 2) != 0;
    const ResourceImage *body = node->body;
    if (body != NULL) {
        if (below_half(building, template) && !(building->flags & (BUILDING_BUILD_UP_ANIMATION | BUILDING_SELL_ANIMATION))) {
            /* faithful quirk: the damaged column is +0x20, not the frame drawn */
            const ResourceImage *damaged = building->frame < BUILDING_FRAMES
                                         ? sprite_at(sprites, index->building_damaged[template->element][building->frame]) : NULL;
            if (damaged != NULL) body = damaged;
        }
        image_blit_set_house_ramp(body, colours->ramp);
        int x = node->x - body->hot_spot_x, y = node->y - body->hot_spot_y;
        if (node->turret != NULL) {
            x += template->exit_x;
            y += template->exit_y;
        }
        if (flash) image_blit_grey(buffer, &VIEW_CLIP, x, y, body, true, shade);
        else image_blit_keyed(buffer, &VIEW_CLIP, x, y, body, colours->remap, shade);
        if (node->turret != NULL) {
            const ResourceImage *turret = node->turret;
            image_blit_set_house_ramp(turret, colours->ramp);
            int tx = template->exit_x - turret->hot_spot_x + node->x, ty = template->exit_y - turret->hot_spot_y + node->y;
            if (flash) image_blit_grey(buffer, &VIEW_CLIP, tx, ty, turret, true, shade);
            else image_blit_keyed(buffer, &VIEW_CLIP, tx, ty, turret, colours->remap, shade);
        }
        if (node->overlay != NULL) {
            const ResourceImage *overlay = node->overlay;
            image_blit_set_house_ramp(overlay, colours->ramp);
            int ox = node->x - overlay->hot_spot_x, oy = node->y - overlay->hot_spot_y;
            if (flash) image_blit_grey(buffer, &VIEW_CLIP, ox, oy, overlay, true, shade);
            else if (node->additive) image_blit_add(buffer, &VIEW_CLIP, ox, oy, overlay, shade);
            else image_blit_keyed(buffer, &VIEW_CLIP, ox, oy, overlay, colours->remap, shade);
        }
    }
    if ((building->flags & BUILDING_REPAIR_ON) && (((uint8_t)node->index + world->ticks) & 0x20)) {
        bool pictures = template->element >= 0 && template->element < MAX_GRAPHICS_ELEMENTS;
        const ResourceImage *centre = body != NULL ? body : pictures ? sprite_at(sprites, index->building_base[template->element]) : NULL;
        const ResourceImage *mark = sprite_at(sprites, index->spanner);
        if (centre != NULL && mark != NULL) {
            image_blit_keyed(buffer, &VIEW_CLIP, centre->width / 2 - centre->hot_spot_x - mark->width / 2 + node->x,
                             centre->height / 2 - centre->hot_spot_y + node->y - mark->height / 2, mark, colours->remap, shade);
        }
    }
    return body;
}

/* One unit node: body then turret (0x410d74 .. 0x41127b). */
static void draw_unit_node(Framebuffer *buffer, const World *world, const Resource *sprites, const SpriteIndex *index,
                           const ShadeTables *shade, const SideColours *colours, const DisplayNode *node)
{
    const Unit *unit = &side_object_const(&world->sides[node->side], node->index)->as.unit;
    const ResourceImage *body = node->body;
    if (body == NULL) return;   /* 'BaseImage is NULL' ends the original */
    image_blit_set_house_ramp(body, colours->ramp);
    int x = node->x - body->hot_spot_x, y = node->y - body->hot_spot_y;
    UnitPart part = {body, x, y, x, y, x, y};
    draw_unit_part(buffer, world, sprites, index, shade, colours, node, &part);
    const ResourceImage *turret = node->turret;
    if (turret == NULL) return;
    image_blit_set_house_ramp(turret, colours->ramp);
    int tx = node->x - turret->hot_spot_x, ty = node->y - turret->hot_spot_y;
    UnitPart turret_part = {turret, tx, ty, x, y, tx, ty};
    if (unit->ticks_since_shot < 1) {
        /* the recoil of a shot (0x41106d): the trig tables at radius 64 */
        int row = unit->turret_facing & 31;
        turret_part.x += -pixels_of(world->trig.sine[row][64]);
        turret_part.y += pixels_of(world->trig.cosine[row][64]);
    }
    draw_unit_part(buffer, world, sprites, index, shade, colours, node, &turret_part);
}

bool map_view_particle_colour(const Particle *particle, const Resource *tiles, const ShadeTables *shade,
                              uint16_t *colour)
{
    if (particle->tile >= tiles->count) return false;
    const ResourceImage *tile = &tiles->images[particle->tile];
    if (tile->pixels == NULL || particle->tile_x >= tile->width || particle->tile_y >= tile->height) return false;
    int source = particle->tile_y * tile->width + particle->tile_x;
    if (tile->depth == 16) {
        uint16_t pixel = (uint16_t)(tile->pixels[source * 2] | (tile->pixels[source * 2 + 1] << 8));
        /* ScalePixel16 (0x4458d0), 5-5-5: fild, fmul by the float 0.85, ftol */
        const float factor = 0.85f;
        int red = (int)((double)((pixel >> 10) & 0x1f) * (double)factor);
        int green = (int)((double)((pixel >> 5) & 0x1f) * (double)factor);
        int blue = (int)((double)(pixel & 0x1f) * (double)factor);
        *colour = (uint16_t)((((red << 5) | green) << 5) | blue);
    } else {
        *colour = shade->darken[2][tile->pixels[source]];    /* movzx of row 2: the high byte is 0 */
    }
    return true;
}

/* The sand particles (0x4457d0): one pixel each, rounded to the nearest
   pixel (fistp), inside the view but never in column 0 or the first map
   row, and not on a fully hidden cell. The colour is the word the emitter
   stored (map_view_particle_colour); on an 8-bit frame its low byte is
   the palette index (0x4458a8). */
static void draw_particles(Framebuffer *buffer, const MapView *view, const World *world, const Resource *tiles,
                           const ShadeTables *shade)
{
    const ParticleList *list = &world->particles;
    if (list->count == 0) return;
    for (int i = 0; i < PARTICLE_COUNT; i++) {
        const Particle *particle = &list->items[i];
        if (!particle->active) continue;
        int map_x = (int)lrintf(particle->x), map_y = (int)lrintf(particle->y);
        int x = map_x - view->scroll_x;
        unsigned y = (unsigned)(map_y + VIEW_TOP - view->scroll_y);
        if (x <= 0 || x >= VIEW_WIDTH) continue;
        if (y <= (unsigned)VIEW_TOP || y >= (unsigned)(VIEW_TOP + VIEW_HEIGHT)) continue;
        int cell_x = map_x >> 5, cell_y = map_y >> 5;
        if (map_contains(&world->map, cell_x, cell_y) && shroud_is_hidden(&world->map.cells[cell_y * world->map.width + cell_x])) {
            continue;
        }
        uint16_t colour;
        if (!map_view_particle_colour(particle, tiles, shade, &colour)) continue;
        int offset = (int)y * SCREEN_WIDTH + x;
        bool from_eight_bit_tile = tiles->images[particle->tile].depth != 16;
        if (!buffer->true_colour) buffer->pixels[offset] = (uint8_t)colour;
        else if (from_eight_bit_tile) buffer->rgb[offset] = buffer->lut[colour];   /* port: 8-bit tiles in a 16-bit frame */
        else buffer->rgb[offset] = colour;
    }
}

/* BlitVehicles' first loop (0x410639 .. 0x410694): every crate record in
   use shows Crate.bmp cell `+4` at its cell, without image offset, through
   the remap the foundation pass left (side 7's). */
static void draw_crates(Framebuffer *buffer, const MapView *view, const World *world, const Resource *sprites,
                        const SpriteIndex *index, const ShadeTables *shade)
{
    const uint8_t *remap = map_view_last_side_remap(world, shade);
    for (int i = 0; i < SPECIAL_COUNT; i++) {
        const SpecialEntry *entry = &world->specials.entries[i];
        if (entry->active != 1 || entry->puff_count >= 8) continue;
        const ResourceImage *image = sprite_at(sprites, index->crate[entry->puff_count]);
        if (image == NULL) continue;
        image_blit_keyed(buffer, &VIEW_CLIP, entry->x * TILE_SIZE - view->scroll_x, entry->y * TILE_SIZE + VIEW_TOP - view->scroll_y,
                         image, remap, shade);
    }
}

void map_view_draw_ground(Framebuffer *buffer, const MapView *view, const World *world,
                          const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade,
                          const Resource *tiles, DisplayRecordHook hook, void *context)
{
    /* 0x4126d0 first: the infantry on vehicle cells, so vehicles cover them */
    for (int s = 0; s < SIDE_COUNT; s++) {
        const SideColours colours = side_colours(world, shade, s);
        const Side *side = &world->sides[s];
        for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(side, i)->next) {
            draw_infantry_on_vehicle(buffer, view, world, sprites, index, shade, s, i, &colours, hook, context);
        }
    }
    /* 0x40f540: the foundations and the flat buildings */
    for (int s = 0; s < SIDE_COUNT; s++) {
        const SideColours colours = side_colours(world, shade, s);
        const Side *side = &world->sides[s];
        for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(side, i)->next) {
            draw_foundation(buffer, view, world, sprites, index, shade, &colours, &side_object_const(side, i)->as.building);
        }
    }
    draw_particles(buffer, view, world, tiles, shade);
    draw_crates(buffer, view, world, sprites, index, shade);
    /* the display list: per side its buildings, then its ground units */
    static DisplayList list;
    list.count = 0;
    list.head = -1;
    for (int s = 0; s < SIDE_COUNT; s++) {
        const Side *side = &world->sides[s];
        for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(side, i)->next) {
            collect_building(&list, view, world, sprites, index, s, i);
        }
        for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(side, i)->next) {
            collect_unit(&list, view, world, sprites, index, s, i);
        }
    }
    for (int n = list.head; n >= 0; n = list.nodes[n].next) {
        const DisplayNode *node = &list.nodes[n];
        const SideColours colours = side_colours(world, shade, node->side);
        DisplayRecordInfo info = {(ObjectKind)node->kind, node->side, node->index, node->x, node->y, SPRITE_NONE, true};
        if (node->kind == OBJECT_BUILDING) {
            const ResourceImage *body = draw_building_node(buffer, world, sprites, index, shade, &colours, node);
            info.image_a = body != NULL ? (int)(body - sprites->images) : SPRITE_NONE;
        } else {
            draw_unit_node(buffer, world, sprites, index, shade, &colours, node);
        }
        if (hook != NULL) hook(context, &info);
    }
}

/* ---- air units (BlitAirUnits 0x411da0) ---- */

static bool in_layer(int32_t height, int layer)
{
    return layer != 0 ? height >= HIGH_LAYER_FROM : height < HIGH_LAYER_FROM;
}

/* Pass 1 for one unit (0x411e32 .. 0x41204f): the shadow of an air unit
   at the ground, any other carried or flying unit (the Death Hand)
   plainly at its height, then the cargo of a carryall. */
static void draw_air_pass_one(Framebuffer *buffer, const MapView *view, const World *world, const Resource *sprites,
                              const SpriteIndex *index, const ShadeTables *shade, const SideColours *colours, int s,
                              const Unit *unit)
{
    if (!(unit->flags & (UNIT_AIR | UNIT_CARRIED)) || (unit->flags & UNIT_NOT_DRAWN)) return;
    const ResourceImage *image = air_image(world, sprites, index, unit->template_index, unit);
    if (image == NULL) return;
    image_blit_set_house_ramp(image, colours->ramp);
    int x = pixels_of(unit->x) - image->hot_spot_x - view->scroll_x;
    int y = pixels_of(unit->y) - image->hot_spot_y + VIEW_TOP - view->scroll_y;
    int height = pixels_of(unit->altitude) & 0xff;
    if ((unit->flags & UNIT_AIR) && !(unit->flags & UNIT_DEATH_HAND_FLIGHT)) {
        image_blit_shadow(buffer, &VIEW_CLIP, x, y, image, shade);
    } else {
        image_blit_keyed(buffer, &VIEW_CLIP, x, y - height, image, colours->remap, shade);
    }
    if (!(unit->flags & UNIT_SINGLE_DELIVERY) || unit->ticks_stationary >= DELIVERY_SLOTS) return;
    int cargo = world->sides[s].deliveries[unit->ticks_stationary].units[0];
    if (cargo >= world->data->templates.unit_count) return;
    const ResourceImage *cargo_image = air_image(world, sprites, index, cargo, unit);
    if (cargo_image == NULL) return;
    int cargo_height = pixels_of(unit->altitude - CARGO_DROP) & 0xff;
    image_blit_keyed(buffer, &VIEW_CLIP, pixels_of(unit->x) - cargo_image->hot_spot_x - view->scroll_x,
                     pixels_of(unit->y) - cargo_height - cargo_image->hot_spot_y + VIEW_TOP - view->scroll_y, cargo_image,
                     colours->remap, shade);
}

/* Pass 2 for one unit (0x4120cc .. 0x41222b): an air unit of the layer and
   its control group digit at the ground, two pixels in. */
static void draw_air_pass_two(Framebuffer *buffer, const MapView *view, const World *world, const Resource *sprites,
                              const SpriteIndex *index, const ShadeTables *shade, const SideColours *colours,
                              const Unit *unit, int layer)
{
    if (!(unit->flags & UNIT_AIR) || (unit->flags & UNIT_NOT_DRAWN) || !in_layer(unit->altitude, layer)) return;
    const ResourceImage *image = air_image(world, sprites, index, unit->template_index, unit);
    if (image == NULL) return;
    image_blit_set_house_ramp(image, colours->ramp);
    int x = pixels_of(unit->x) - image->hot_spot_x - view->scroll_x;
    int y = pixels_of(unit->y) - image->hot_spot_y + VIEW_TOP - view->scroll_y;
    int height = pixels_of(unit->altitude) & 0xff;
    image_blit_keyed(buffer, &VIEW_CLIP, x, y - height, image, colours->remap, shade);
    if (unit->group >= CONTROL_GROUP_NONE_FROM) return;
    image_blit_keyed(buffer, &VIEW_CLIP, x + 2, y, sprite_at(sprites, index->digit[unit->group]), colours->remap, shade);
}

void map_view_draw_air_units(Framebuffer *buffer, const MapView *view, const World *world,
                             const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade, int layer)
{
    if (layer == 0) {
        for (int s = 0; s < SIDE_COUNT; s++) {
            const SideColours colours = side_colours(world, shade, s);
            const Side *side = &world->sides[s];
            for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(side, i)->next) {
                draw_air_pass_one(buffer, view, world, sprites, index, shade, &colours, s, &side_object_const(side, i)->as.unit);
            }
        }
    }
    for (int s = 0; s < SIDE_COUNT; s++) {
        const SideColours colours = side_colours(world, shade, s);
        const Side *side = &world->sides[s];
        for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(side, i)->next) {
            draw_air_pass_two(buffer, view, world, sprites, index, shade, &colours, &side_object_const(side, i)->as.unit, layer);
        }
    }
}

/* ---- explosions and bullets (buildings-bullets-explosions.md) ---- */

void map_view_draw_explosions(Framebuffer *buffer, const MapView *view, const World *world,
                              const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade, bool high_layer)
{
    for (int s = 0; s < SIDE_COUNT; s++) {
        const Side *side = &world->sides[s];
        const SideColours colours = side_colours(world, shade, s);
        for (uint16_t i = side_first(side, OBJECT_EXPLOSION); i != NO_OBJECT; i = side_object_const(side, i)->next) {
            const Explosion *explosion = &side_object_const(side, i)->as.explosion;
            if (!in_layer(explosion->height, high_layer ? 1 : 0)) continue;
            if (explosion->type >= MAX_EXPLOSION_TEMPLATES || explosion->frame >= EXPLOSION_FRAMES) continue;
            const ResourceImage *image = sprite_at(sprites, index->explosion[explosion->type][explosion->frame]);
            if (image == NULL) continue;
            int x = pixels_of(explosion->x) - image->hot_spot_x - view->scroll_x;
            int y = pixels_of(explosion->y) - pixels_of(explosion->height) - image->hot_spot_y + VIEW_TOP - view->scroll_y;
            uint32_t flags = explosion->flags;
            if (flags & 0x08) image_blit_set_house_ramp(image, colours.ramp);
            if (flags & 0x820) continue;     /* start delay (0x20) or a dark blink step (0x800) */
            if (flags & 0x02) image_blit_shade(buffer, &VIEW_CLIP, x, y, image, shade);
            else if (flags & 0x04) image_blit_brighten(buffer, &VIEW_CLIP, x, y, image, shade);
            else if (flags & 0x10) image_blit_blend(buffer, &VIEW_CLIP, x, y, image, colours.remap, shade);
            else if (flags & 0x40) image_blit_tint(buffer, &VIEW_CLIP, x, y, image, shade);
            else if (flags & 0x80) image_blit_lighten(buffer, &VIEW_CLIP, x, y, image, shade);
            else if (flags & 0x200) image_blit_add(buffer, &VIEW_CLIP, x, y, image, shade);
            else image_blit_keyed(buffer, &VIEW_CLIP, x, y, image, colours.remap, shade);
        }
    }
}

void map_view_draw_bullets(Framebuffer *buffer, const MapView *view, const World *world,
                           const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade)
{
    const Templates *templates = &world->data->templates;
    const uint8_t *remap = map_view_last_side_remap(world, shade);
    for (int s = 0; s < SIDE_COUNT; s++) {
        const Side *side = &world->sides[s];
        for (uint16_t i = side_first(side, OBJECT_BULLET); i != NO_OBJECT; i = side_object_const(side, i)->next) {
            const Bullet *bullet = &side_object_const(side, i)->as.bullet;
            if (bullet->start_delay != 0 || bullet->type >= templates->bullet_count) continue;
            int row = (int8_t)templates->bullets[bullet->type].element;
            if (row < 0 || row >= MAX_BULLET_TEMPLATES || bullet->frame >= BULLET_FRAMES) continue;
            const ResourceImage *image = sprite_at(sprites, index->bullet[row][bullet->frame]);
            if (image == NULL) continue;
            int x = pixels_of(bullet->x) - image->hot_spot_x - view->scroll_x;
            int y = pixels_of(bullet->y) - image->hot_spot_y + VIEW_TOP - view->scroll_y;
            int height = pixels_of(bullet->height);
            if (bullet->flags & 0x800) image_blit_fill_lens(x, y - height, image, buffer);   /* the sonic wave */
            if (bullet->flags & 0x02) image_blit_shadow(buffer, &VIEW_CLIP, x, y, image, shade);
            if (bullet->flags & 0x200) image_blit_add(buffer, &VIEW_CLIP, x, y - height, image, shade);
            else image_blit_keyed(buffer, &VIEW_CLIP, x, y - height, image, remap, shade);
        }
    }
}
