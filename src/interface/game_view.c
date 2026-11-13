#include "interface/game_view.h"
#include "core/building.h"
#include "core/unit.h"
#include "render/image_blit.h"
#include "render/map_view.h"

#include <stdlib.h>

#define SELECTION_CLASS_COUNT 6
#define DRAG_BOX_RIGHT (VIEW_WIDTH - 1)          /* 0x40b519: the clip ends one pixel short of the view */
#define CONTROL_GROUP_COUNT 10
#define SABOTEUR_BLOBS 5
#define HARVESTER_BLOBS 7

/* Box heights per selection class (0x4ddff0). */
static const int SELECTION_HEIGHT[SELECTION_CLASS_COUNT] = {19, 24, 32, 64, 96, 32};

static const ClipRect VIEW_CLIP = {0, VIEW_TOP, VIEW_WIDTH, VIEW_TOP + VIEW_HEIGHT};

/* ---- small drawing helpers ---- */

static const ResourceImage *sprite_image(const Framebuffer *buffer, const GameData *data, int sprite)
{
    static const ResourceImage EMPTY = {0};
    const Resource *sprites = game_data_sprites(data, buffer->true_colour);
    if (sprite == SPRITE_NONE || (size_t)sprite >= sprites->count) return &EMPTY;
    return &sprites->images[sprite];
}

/* What the selection marks draw with: the shown palette for the line
   colours, the 8-bit tables and the remap of the node's side, which the
   display list walk set (0x410c0b). */
typedef struct MarkPen {
    const Palette *palette;
    const ShadeTables *shade;
    const uint8_t *remap;
} MarkPen;

/* A sprite at its plain top-left corner: the selection pass blits through
   BlitClipTImage (0x4188a0) with transparent and shadow set, which ignores
   the image offsets. */
static void blit_plain(Framebuffer *buffer, const ClipRect *clip, const GameData *data, const MarkPen *pen, int sprite, int x,
                       int y)
{
    const ResourceImage *image = sprite_image(buffer, data, sprite);
    if (image->pixels == NULL) return;
    image_blit_keyed(buffer, clip, x, y, image, pen->remap, pen->shade);
}

/* A colour of the interface in both depths: the 8-bit palette entry the
   original picked by nearest colour (0x432d01 ..), and the exact 16-bit
   colour it built from 8-bit channels (0x432b97 .., 0x4174f0). */
typedef struct LineColour {
    uint8_t index;
    uint16_t rgb;
} LineColour;

static LineColour line_colour(const Palette *palette, int red, int green, int blue)
{
    /* BuildInterfaceColours (0x432aa0) matches against gPalette_794170, the
       game palette with the house colours in 128..255 */
    LineColour colour = {palette_nearest_index(palette, red >> 2, green >> 2, blue >> 2), rgb15(red, green, blue)};
    return colour;
}

static void put_pixel(Framebuffer *buffer, const ClipRect *clip, int x, int y, LineColour colour)
{
    if (x < clip->left || x >= clip->right || y < clip->top || y >= clip->bottom) return;
    if (buffer->true_colour) buffer->rgb[y * SCREEN_WIDTH + x] = colour.rgb;
    else buffer->pixels[y * SCREEN_WIDTH + x] = colour.index;
}

/* DrawLineClipTImage (0x418a20) for the horizontal and vertical lines it is
   used for here: both ends included. */
static void draw_line(Framebuffer *buffer, const ClipRect *clip, int x0, int y0, int x1, int y1, LineColour colour)
{
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) put_pixel(buffer, clip, x, y, colour);
    }
}

/* ---- the selection marks (BlitVehicles 0x411523 .. 0x411c56) ---- */

/* The box of a record: the bar image of the class at (left, top), the
   four corners 4 pixels below it (the right ones aligned to the bar's
   right edge, the bottom ones `height` lower, both measured with the
   top-right corner's size), and the health line: two rows from left + 1,
   (bar width - 3) * hp / max hp long as a byte, red below a third, yellow
   below half, green otherwise. */
static void draw_box(Framebuffer *buffer, const GameData *data, const MarkPen *pen, int left, int top, int class, int hp,
                     int max_hp)
{
    const SpriteIndex *index = &data->sprite_index;
    const ResourceImage *bar = sprite_image(buffer, data, index->health_bar[class]);
    const ResourceImage *top_right = sprite_image(buffer, data, index->selection_corner[1]);
    int right = left - top_right->width + bar->width;
    int bottom = top - top_right->height + SELECTION_HEIGHT[class] + 4;
    blit_plain(buffer, &VIEW_CLIP, data, pen, index->health_bar[class], left, top);
    blit_plain(buffer, &VIEW_CLIP, data, pen, index->selection_corner[0], left, top + 4);
    blit_plain(buffer, &VIEW_CLIP, data, pen, index->selection_corner[1], right, top + 4);
    blit_plain(buffer, &VIEW_CLIP, data, pen, index->selection_corner[2], left, bottom);
    blit_plain(buffer, &VIEW_CLIP, data, pen, index->selection_corner[3], right, bottom);
    if (max_hp == 0) return;    /* the original divides by zero here; no template has 0 hit points */
    int length = (uint8_t)((bar->width - 3) * hp / max_hp);
    /* 0x411924: 16-bit (200, 0, 0) / (220, 220, 0) / (0, 200, 0), 8-bit the
       nearest palette entries (0x50ee2c / 0x50ee30 / 0x50ee24) */
    LineColour colour = hp < max_hp / 3 ? line_colour(pen->palette, 200, 0, 0)
                      : hp < max_hp / 2 ? line_colour(pen->palette, 220, 220, 0) : line_colour(pen->palette, 0, 200, 0);
    draw_line(buffer, &VIEW_CLIP, left + 1, top + 1, left + 1 + length, top + 1, colour);
    draw_line(buffer, &VIEW_CLIP, left + 1, top + 2, left + 1 + length, top + 2, colour);
}

/* A row of blobs 3 pixels apart from x + 3: `full` full ones, then empty
   ones up to `total` (0x41182d .. 0x4118c0, 0x411a73 .. 0x411b13). */
static void draw_blob_row(Framebuffer *buffer, const GameData *data, const MarkPen *pen, int x, int y, int full, int total)
{
    const SpriteIndex *index = &data->sprite_index;
    for (int blob = 0; blob < total; blob++) {
        x += 3;
        blit_plain(buffer, &VIEW_CLIP, data, pen, blob < full ? index->blob[1] : index->blob[0], x, y);
    }
}

/* An own building's marks: the primary digit (num1), the refinery (16) or
   silo (8) fill of blobs, and the upgrade marker (0x77ab98) once its type
   was upgraded (side +0x24544[type id], 0x4118c2). */
static void draw_own_building_marks(Framebuffer *buffer, const World *world, const GameData *data, const MarkPen *pen,
                                    const Side *side, const Building *building, int left, int top, int class)
{
    const SpriteIndex *index = &data->sprite_index;
    const BuildingTemplate *template = &data->templates.buildings[building->template_index];
    const ResourceImage *top_right = sprite_image(buffer, data, index->selection_corner[1]);
    if (building->flags & BUILDING_PRIMARY) {
        blit_plain(buffer, &VIEW_CLIP, data, pen, index->digit[1], left + 2, top - top_right->height + SELECTION_HEIGHT[class] - 4);
    }
    /* 0x4117a8: n = spice * 16 / capacity (refinery) or * 8 (silo), at most
       15 / 7; a capacity of 0 would divide by zero in the original and
       cannot occur while the side owns the building */
    int total = template->kind == BUILDING_KIND_REFINERY ? 16 : template->kind == BUILDING_KIND_SILO ? 8 : 0;
    if (total > 0 && side->spice_capacity > 0) {
        int full = (int)((uint32_t)side->spice * (uint32_t)total / (uint32_t)side->spice_capacity);
        if (full > total - 1) full = total - 1;
        draw_blob_row(buffer, data, pen, left - 1, top + SELECTION_HEIGHT[class] - 1, full, total - 1);
    }
    if (side->upgrade_level[template->type_id] != 0) {
        blit_plain(buffer, &VIEW_CLIP, data, pen, index->marker[0], left + 2, top + 6);
    }
    (void)world;
}

/* An own unit's marks: the harvester's seven cargo blobs below the box,
   the saboteur's stealth meter as a column of five blobs up the left edge
   (+0x29 >> 5 full), the control group digit, and the "waiting for a
   carryall" marker (0x77aba0) in state 18. */
static void draw_own_unit_marks(Framebuffer *buffer, const GameData *data, const MarkPen *pen, const Unit *unit, int left, int top,
                                int class)
{
    const SpriteIndex *index = &data->sprite_index;
    int kind = data->templates.units[unit->template_index].special_kind;
    int digit_offset = 6;
    if (kind == KIND_HARVESTER) {
        draw_blob_row(buffer, data, pen, left - 1, top + SELECTION_HEIGHT[class] - 1, unit->cargo, unit->cargo < HARVESTER_BLOBS ? HARVESTER_BLOBS : unit->cargo);
        digit_offset = 10;
    } else if (kind == KIND_SABOTEUR) {
        int full = unit->cargo >> 5;
        int total = full < SABOTEUR_BLOBS ? SABOTEUR_BLOBS : full;
        int y = top + SELECTION_HEIGHT[class] + 1;
        for (int blob = 0; blob < total; blob++) {
            y -= 3;
            blit_plain(buffer, &VIEW_CLIP, data, pen, blob < full ? index->blob[1] : index->blob[0], left, y);
        }
        digit_offset = 10;
    }
    if (unit->group < CONTROL_GROUP_COUNT) {
        blit_plain(buffer, &VIEW_CLIP, data, pen, index->digit[unit->group], left + 2, top - digit_offset + SELECTION_HEIGHT[class]);
    }
    if (unit->state == UNIT_STATE_WAIT_CARRYALL) blit_plain(buffer, &VIEW_CLIP, data, pen, index->marker[2], left + 2, top + 6);
}

static int selection_class_of(int class)
{
    return class >= 0 && class < SELECTION_CLASS_COUNT ? class : 0;
}

void game_view_draw_selection(Framebuffer *buffer, const World *world, const GameData *data, const Palette *palette,
                              const ShadeTables *shade, const DisplayRecordInfo *record)
{
    const Side *side = &world->sides[record->side];
    const GameObject *object = side_object_const(side, record->index);
    const SpriteIndex *index = &data->sprite_index;
    bool own = record->side == world->local_side;
    const MarkPen marks = {palette, shade, shade->house[side->colour & 7]};
    const MarkPen *pen = &marks;
    if (record->kind == OBJECT_BUILDING) {
        const Building *building = &object->as.building;
        const BuildingTemplate *template = &data->templates.buildings[building->template_index];
        int class = selection_class_of(template->selection_class);
        /* the bar at the record's x and the top of image A (the base image
           without one), 6 pixels higher for silos, 12 with a turret
           (0x41152e .. 0x4115aa) */
        int image_a = record->image_a;
        if (image_a == SPRITE_NONE && template->element >= 0 && template->element < MAX_GRAPHICS_ELEMENTS) {
            image_a = index->building_base[template->element];
        }
        int top = record->y - sprite_image(buffer, data, image_a)->hot_spot_y;
        if (template->kind == BUILDING_KIND_SILO) top -= 6;
        if (template->turret_element != -1) top -= 12;
        draw_box(buffer, data, pen, record->x, top, class, building->hit_points, template->hit_points);
        if (own) draw_own_building_marks(buffer, world, data, pen, side, building, record->x, top, class);
        return;
    }
    const Unit *unit = &object->as.unit;
    const UnitTemplate *template = &data->templates.units[unit->template_index];
    int class = selection_class_of(template->selection_class);
    /* units: the bar centred on the record, 5/8 of the box height above it,
       8 pixels more for infantry (0x4115ac .. 0x4115fb) */
    int left = record->x - sprite_image(buffer, data, index->health_bar[class])->width / 2;
    int top = record->y - SELECTION_HEIGHT[class] * 5 / 8 - (template->infantry ? 8 : 0);
    draw_box(buffer, data, pen, left, top, class, unit->hit_points, template->hit_points);
    if (own) draw_own_unit_marks(buffer, data, pen, unit, left, top, class);
}

/* ---- the display list hook ---- */

typedef struct RecordHookContext {
    Framebuffer *buffer;
    World *world;
    const GameData *data;
    const Palette *palette;
    const ShadeTables *shade;
} RecordHookContext;

/* After a record is drawn (0x411523 .. 0x411d58): a selected record gets its
   box (a selected building also counts its flash down here); then every
   building and ground unit of the list counts its flash down once more.
   The infantry pass (0x412992 ..) draws the box of a selected unit and
   counts nothing. */
static void after_record(void *context, const DisplayRecordInfo *record)
{
    RecordHookContext *hook = context;
    GameObject *object = side_object(&hook->world->sides[record->side], record->index);
    if (record->kind == OBJECT_BUILDING) {
        Building *building = &object->as.building;
        if (building->selected) {
            if (building->flash_countdown > 0) building->flash_countdown--;
            game_view_draw_selection(hook->buffer, hook->world, hook->data, hook->palette, hook->shade, record);
        }
        if (building->flash_countdown > 0) building->flash_countdown--;
        return;
    }
    Unit *unit = &object->as.unit;
    if (unit->selected) game_view_draw_selection(hook->buffer, hook->world, hook->data, hook->palette, hook->shade, record);
    if (record->counts_flash && unit->flash_countdown > 0) unit->flash_countdown--;
}

/* ---- the rest of the view hub ---- */

/* The placement marks of mode 1 (0x40fda0 / 0x4100b0): each cell of the
   footprint shows its own fitness: green on bare ground, the concrete
   mark on own slab, red where it cannot go (0x410039). */
static void draw_placement(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                           const ShadeTables *shade)
{
    if (interface->cursor_mode != CURSOR_MODE_PLACE || interface->place_type < 0) return;
    const Side *side = &world->sides[interface->local_side];
    int template_index = building_house_version(world, side, interface->place_type);
    if (template_index < 0) return;
    const BuildingTemplate *template = &data->templates.buildings[template_index];
    if (interface->hover_y < VIEW_TOP) return;
    int tile_x = (interface->hover_x + interface->view.scroll_x) / TILE_SIZE;
    int tile_y = (interface->hover_y - VIEW_TOP + interface->view.scroll_y) / TILE_SIZE;
    if (tile_y <= 1) tile_y = 1;    /* 0x40fe5e: row 0 is never part of a footprint */
    uint32_t mask = building_placement_mask(template);
    bool valid;
    uint16_t ok = interface_placement_cells(world, interface->local_side, template_index, tile_x, tile_y, &valid);
    const Resource *sprites = game_data_sprites(data, buffer->true_colour);
    for (int bit = 0; bit < 16; bit++) {
        if (!((mask >> bit) & 1u)) continue;
        int cx = tile_x + bit % 4, cy = tile_y + bit / 4;
        /* a concrete cell off the map is not drawn (0x4103ad), a building's is red */
        if (template->kind == BUILDING_KIND_CONCRETE && !map_contains(&world->map, cx, cy)) continue;
        int sprite = data->sprite_index.placement_blocked;
        if ((ok >> bit) & 1u) {
            const MapCell *cell = &world->map.cells[cy * world->map.width + cx];
            sprite = (cell->flags & CELL_CONCRETE) ? data->sprite_index.placement_concrete : data->sprite_index.placement_ok;
        }
        if (sprite == SPRITE_NONE || (size_t)sprite >= sprites->count) continue;
        /* BlitClipTImage at the cell corner, no image offset; the remap is the
           identity the pointer draw left */
        image_blit_keyed(buffer, &VIEW_CLIP, cx * TILE_SIZE - interface->view.scroll_x, cy * TILE_SIZE - interface->view.scroll_y + VIEW_TOP,
                         &sprites->images[sprite], NULL, shade);
    }
}

/* The move markers (0x40fa00): each shown marker's EX_PUFF frame through
   the shade blit (BlitTImageShade 0x419220: the sprite's pixels are
   darkening levels) at its map pixel minus the hot spot. The frame step
   is interface_advance_move_markers. */
static void draw_move_markers(Framebuffer *buffer, const Interface *interface, const World *world, const GameData *data,
                              const ShadeTables *shade)
{
    int frames = interface_move_marker_frames(interface, world);
    for (int i = 0; i < MOVE_MARKER_COUNT; i++) {
        const MoveMarker *marker = &interface->move_markers[i];
        if (marker->frame >= frames || marker->frame >= EXPLOSION_FRAMES) continue;
        const ResourceImage *image = sprite_image(buffer, data, data->sprite_index.explosion[interface->puff_type][marker->frame]);
        if (image->pixels == NULL) continue;
        image_blit_shade(buffer, &VIEW_CLIP, marker->x - image->hot_spot_x - interface->view.scroll_x,
                         marker->y - image->hot_spot_y + VIEW_TOP - interface->view.scroll_y, image, shade);
    }
}

/* The mission banner (0x41054b .. 0x4105f1): "failed" when the mission is
   lost, else "accomplished" when won, centred in the view and clipped to
   the view's size from the screen's top left corner, as the original's
   clip rectangle is. */
static void draw_banner(Framebuffer *buffer, const World *world, const HudAssets *assets)
{
    if (!world->lost && !world->won) return;
    const ResourceImage *banner = &assets->ui->singles[world->lost ? UI_SINGLE_BANNER_FAILED : UI_SINGLE_BANNER_ACCOMPLISHED];
    if (banner->pixels == NULL) return;
    const ClipRect clip = {0, 0, VIEW_WIDTH, VIEW_HEIGHT};
    framebuffer_blit_image(buffer, &clip, banner, (VIEW_WIDTH - banner->width) / 2, (VIEW_HEIGHT - banner->height) / 2 + VIEW_TOP,
                           NULL);
}

/* The drag rectangle (DrawSelectionBox 0x40b4e0), while the drag is on and
   the left button held: from the anchor, taken back to the screen with the
   current scroll, to the pointer (DrawRectClipTImage 0x418e40: top, bottom,
   left, right, ends included), in (198, 181, 165) in 16-bit and its
   nearest palette entry in 8-bit (0x50ee28 / 0x50f12c), clipped to x
   0..478 and y 21..399. */
static void draw_drag_box(Framebuffer *buffer, const Interface *interface, const Palette *palette)
{
    if (!interface->dragging || !interface->left_held) return;
    const ClipRect clip = {0, VIEW_TOP + 1, DRAG_BOX_RIGHT, VIEW_TOP + VIEW_HEIGHT};
    int x0 = interface->drag_x - interface->view.scroll_x, y0 = interface->drag_y + VIEW_TOP - interface->view.scroll_y;
    int x1 = interface->hover_x, y1 = interface->hover_y;
    LineColour colour = line_colour(palette, 198, 181, 165);
    draw_line(buffer, &clip, x0, y0, x1, y0, colour);
    draw_line(buffer, &clip, x0, y1, x1, y1, colour);
    draw_line(buffer, &clip, x0, y0, x0, y1, colour);
    draw_line(buffer, &clip, x1, y0, x1, y1, colour);
}

void game_view_draw(Framebuffer *buffer, Interface *interface, World *world, const GameData *data,
                    const ShadeTables *shade, const Resource *tiles, const HudAssets *assets)
{
    const MapView *view = &interface->view;
    const Resource *sprites = game_data_sprites(data, buffer->true_colour);
    const SpriteIndex *index = &data->sprite_index;
    const CraterSprites craters = {sprites, index, world->crater_jitter_x, world->crater_jitter_y, shade};
    map_view_draw_tiles(buffer, view, &world->map, tiles, true, &craters);
    /* the view hub (0x410480) */
    draw_placement(buffer, interface, world, data, shade);
    RecordHookContext context = {buffer, world, data, assets->palette != NULL ? assets->palette : &data->palette, shade};
    map_view_draw_ground(buffer, view, world, sprites, index, shade, tiles, after_record, &context);
    /* the end of BlitVehicles (0x411d66): low explosions, the air pass,
       high explosions, the air pass's high layer */
    map_view_draw_explosions(buffer, view, world, sprites, index, shade, false);
    map_view_draw_air_units(buffer, view, world, sprites, index, shade, 0);
    map_view_draw_explosions(buffer, view, world, sprites, index, shade, true);
    map_view_draw_air_units(buffer, view, world, sprites, index, shade, 1);
    map_view_draw_bullets(buffer, view, world, sprites, index, shade);
    draw_move_markers(buffer, interface, world, data, shade);
    map_view_draw_shroud(buffer, view, &world->map, sprites, index, shade);
    draw_banner(buffer, world, assets);
    draw_drag_box(buffer, interface, context.palette);
}
