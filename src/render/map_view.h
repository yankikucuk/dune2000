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

/* Draw the visible tiles of the map into the view rectangle. Hidden cells
   (shroud low nibble 1) are skipped when draw_shroud is set, as the original does. */
void map_view_draw_tiles(Framebuffer *buffer, const MapView *view, const Map *map,
                         const Resource *tileset, bool draw_shroud);

/* Draw the shroud edges over the view (spec 6.10): a cell with shape 2..15
   receives the Shroud2 tile of its variant row and shape column through
   the darkening shade blit; fully hidden cells were skipped by the tile
   pass and stay black. */
void map_view_draw_shroud(Framebuffer *buffer, const MapView *view, const Map *map,
                          const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade);

/* Draw the buildings (foundations 0x40f540 and the display list of 4.8):
   base image, animation frame or damaged frame, build-up frames. */
void map_view_draw_buildings(Framebuffer *buffer, const MapView *view, const World *world,
                             const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade);

/* Draw the ground and air units of every side (BlitVehicles 0x410600):
   body sprite by element, animation row and facing frame, then the turret. */
void map_view_draw_units(Framebuffer *buffer, const MapView *view, const World *world,
                         const Resource *sprites, const SpriteIndex *index, const ShadeTables *shade);

#endif
