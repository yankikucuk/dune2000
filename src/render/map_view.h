/* The map view: tile pass of the renderer (spec 4.8, 0x40b5b0). */
#ifndef DUNE2000_RENDER_MAP_VIEW_H
#define DUNE2000_RENDER_MAP_VIEW_H

#include "core/map.h"
#include "core/world.h"
#include "data/resource.h"
#include "data/sprites.h"
#include "render/shade.h"
#include "render/framebuffer.h"

typedef struct MapView {
    int scroll_x;   /* pixels */
    int scroll_y;
} MapView;

/* Clamp the scroll position so the view stays inside the map. */
void map_view_clamp(MapView *view, const Map *map);

/* The crater overlays of the tile pass (spec 4.8, 0x40b6cf .. 0x40b7d4):
   the DATA sprites and the per-start jitter tables (0x4fc9e0 / 0x4fb930). */
typedef struct CraterSprites {
    const Resource *sprites;
    const SpriteIndex *index;
    const int8_t *jitter_x;     /* 16 entries, -12 .. -1 */
    const int8_t *jitter_y;
} CraterSprites;

/* Draw the visible tiles of the map into the view rectangle. Hidden cells
   (shroud low nibble 1) are skipped when draw_shroud is set, as the original does.
   With `craters`, each drawn cell whose wear byte exceeds 16 gets its
   crater right after its tile (see map_view_crater_sprite). */
void map_view_draw_tiles(Framebuffer *buffer, const MapView *view, const Map *map,
                         const Resource *tileset, bool draw_shroud, const CraterSprites *craters);

/* The crater of a cell (0x40b6cf): none (SPRITE_NONE) while the wear byte
   is 16 or less; otherwise variant `(wear >> 4) + 16 * ((x + y) & 1)` of
   the rock set on build-on cells (0x8000), else of the sand set on sand
   cells (0x10000), else none. */
int map_view_crater_sprite(const SpriteIndex *index, const MapCell *cell, int tile_x, int tile_y);

/* One record of the display list after it was drawn, for the selection
   marks drawn in the same pass (0x411523 ..). */
typedef struct DisplayRecordInfo {
    ObjectKind kind;            /* OBJECT_BUILDING or OBJECT_UNIT */
    int side;
    uint16_t index;
    int x, y;                   /* record position on the screen: units minus their altitude */
    int image_a;                /* buildings: image A (body frame or build-up frame), SPRITE_NONE without one */
} DisplayRecordInfo;

/* Called for every record of the display list right after it is drawn. */
typedef void (*DisplayRecordHook)(void *context, const DisplayRecordInfo *record);

/* Draw the shroud over the view (0x40b850): fully hidden cells (shape 1)
   get an opaque copy of their Shroud2 cell, shapes 2..15 the edge cell
   through the darkening shade blit. */
void map_view_draw_shroud(Framebuffer *buffer, const MapView *view, const Map *map,
                          const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade);

/* The ground layer of the view hub (0x410480 .. 0x41051f and the display
   list of BlitVehicles): infantry under vehicles (0x4126d0), the building
   foundations (0x40f540), the sand specks (0x4457d0), then the buildings
   and ground units sorted together by their screen y (AddToDisplayList
   0x412260). `tiles` is the tileset shown, for the specks' colours.
   BlitVehicles first draws the active map specials (crates and spice
   blooms, 0x410639 .. 0x410694). Buildings marked as replaced by a
   capture (0x100000) stay out of the list (0x4106cd). `hook` (or NULL)
   runs after each record. */
void map_view_draw_ground(Framebuffer *buffer, const MapView *view, const World *world,
                          const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade,
                          const Resource *tiles, DisplayRecordHook hook, void *context);

/* Draw one unit layer of every side (BlitVehicles 0x410600, air pass
   0x411da0): 0 the ground units, 1 the aircraft shadows, carried units and
   aircraft below 20 px, 2 the aircraft from 20 px up. Body sprite by
   element, animation row and facing frame, then the turret (recoiled in
   the tick of a shot); cloaked and flashing units take their draw modes;
   harvesters at a refinery show the EX_HARV frame. Aircraft bodies are
   drawn plainly (0x4121f4: no flash, no stealth) with the unit's control
   group digit at the top left of the image at ground level, selected or
   not (0x4121f9). */
void map_view_draw_units(Framebuffer *buffer, const MapView *view, const World *world,
                         const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade, int layer);

/* Draw the explosions (0x40fad0) below 20 px of height (high_layer false,
   before the aircraft) or from 20 px up (after them), with their draw flags. */
void map_view_draw_explosions(Framebuffer *buffer, const MapView *view, const World *world,
                              const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade, bool high_layer);

/* Draw the bullets in flight (0x40f850): ground shadow, then the sprite at its height. */
void map_view_draw_bullets(Framebuffer *buffer, const MapView *view, const World *world,
                           const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade);

#endif
