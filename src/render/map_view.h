/* The map view: tile pass of the renderer (spec 4.8, 0x40b5b0). */
#ifndef DUNE2000_RENDER_MAP_VIEW_H
#define DUNE2000_RENDER_MAP_VIEW_H

#include "core/map.h"
#include "data/resource.h"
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

#endif
