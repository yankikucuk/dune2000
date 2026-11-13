/* The world passes of a frame (engine-spec-v2 10-render: map-tiles.md,
   buildings-bullets-explosions.md, units.md, object-overlays.md,
   world-frame.md, particles.md): terrain and craters, the infantry on
   vehicle cells, building foundations, particles, crates and the sorted
   display list of buildings and ground units, explosions and air units,
   bullets and the shroud. game_view.c calls them in the order of the world
   hub DrawWorld (0x410480). */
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

/* The crater overlays of the tile pass (0x40b6cf .. 0x40b7d4): the DATA
   sprites and the per-diagonal jitter tables (0x4fc9e0 / 0x4fb930). */
typedef struct CraterSprites {
    const Resource *sprites;
    const SpriteIndex *index;
    const int8_t *jitter_x;     /* 16 entries, -12 .. -1 */
    const int8_t *jitter_y;
    const ShadeTables *shade;   /* HALF for the shadow pixels on the 8-bit frame */
} CraterSprites;

/* DrawTerrain (0x40b5b0): the tile of every visible cell (BlitTImageCopy
   0x41a420) and its crater (BlitClipTImage 0x4188a0) right after it. Cells
   whose shroud nibble is 1 are skipped while `draw_shroud` is set
   (g_4d9ce4, constant 1 in the game). */
void map_view_draw_tiles(Framebuffer *buffer, const MapView *view, const Map *map,
                         const Resource *tileset, bool draw_shroud, const CraterSprites *craters);

/* The crater of a cell (0x40b6cf): none (SPRITE_NONE) while the wear byte
   is 16 or less; otherwise variant `(wear >> 4) + 16 * ((x + y) & 1)` of
   the rock set on build-on cells (0x8000), else of the sand set on sand
   cells (0x10000), else none. */
int map_view_crater_sprite(const SpriteIndex *index, const MapCell *cell, int tile_x, int tile_y);

/* The colour word EmitSandDust (0x445b04 .. 0x445b84) stores in a
   particle (+0x14) from the tile pixel under the worm: on an 8-bit tile
   image the pixel's palette index through row 2 of the darken block
   (gDarkenTables_78e090 + 0x200); on a 16-bit (5-5-5) tile image the
   pixel scaled by 0.85 per channel (ScalePixel16 0x4458d0, the 5-5-5 branch
   of a 5-5-5 display). The port keeps the tile and the pixel and resolves
   the colour with this function when it draws, which is the same value as
   long as the tile set does not change. Returns false when the particle's
   tile or pixel is not in `tiles`. */
bool map_view_particle_colour(const Particle *particle, const Resource *tiles, const ShadeTables *shade,
                              uint16_t *colour);

/* One node of the display list after it was drawn, for the selection
   marks drawn in the same pass (0x411418 ..; 0x412992 for the infantry on
   vehicle cells). */
typedef struct DisplayRecordInfo {
    ObjectKind kind;            /* OBJECT_BUILDING or OBJECT_UNIT */
    int side;
    uint16_t index;
    int x, y;                   /* node position on the screen: units lifted by their height */
    int image_a;                /* buildings: the body as drawn (the damaged picture included), SPRITE_NONE without one */
    bool counts_flash;          /* false for the infantry pass 0x4126d0, which never counts the flash down */
} DisplayRecordInfo;

/* Called for every node right after its images are drawn. */
typedef void (*DisplayRecordHook)(void *context, const DisplayRecordInfo *record);

/* DrawShroud (0x40b850): fully hidden cells (shape 1) are cleared to 0
   (ClearBlitArea 0x4196a0), shapes 2..15 darken the frame through their
   edge image (BlitShade 0x4191f0). */
void map_view_draw_shroud(Framebuffer *buffer, const MapView *view, const Map *map,
                          const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade);

/* The ground layer of the world hub (0x410504 .. 0x41051f and BlitVehicles
   0x410600 up to its explosions): the infantry standing on vehicle cells
   (0x4126d0), the building foundations (0x40f540), the particles
   (0x4457d0), the crates (0x410639) and the display list of buildings and
   ground units (AddToDisplayList 0x412260). `tiles` is the tile set shown,
   for the particle colours. `hook` (or NULL) runs after each node of the
   list and after each selected infantry unit of the first pass. */
void map_view_draw_ground(Framebuffer *buffer, const MapView *view, const World *world,
                          const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade,
                          const Resource *tiles, DisplayRecordHook hook, void *context);

/* BlitAirUnits (0x411da0) for one height layer: layer 0 first draws every
   side's air-unit shadows, carried units and carryall cargo, then the air
   units below 20 pixels; layer 1 the air units from 20 pixels up. Air
   units carry their control group digit. */
void map_view_draw_air_units(Framebuffer *buffer, const MapView *view, const World *world,
                             const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade, int layer);

/* BlitExplosions (0x40fad0): the explosions below 20 px of height
   (high_layer false) or from 20 px up, with their draw flags. */
void map_view_draw_explosions(Framebuffer *buffer, const MapView *view, const World *world,
                              const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade, bool high_layer);

/* BlitBullets (0x40f850): the sonic lens fill, the ground shadow, then the
   bullet at its height. */
void map_view_draw_bullets(Framebuffer *buffer, const MapView *view, const World *world,
                           const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade);

/* The 8-bit remap the blitters read after the world passes: the last side
   colour stored by BlitAirUnits (side 7), which BlitBullets, the crates of
   BlitVehicles and the mission banner keep using (they set none). */
const uint8_t *map_view_last_side_remap(const World *world, const ShadeTables *shade);

#endif
