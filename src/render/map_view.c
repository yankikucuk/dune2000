#include "render/map_view.h"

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
            if (image->pixels == NULL || image->depth != 8) {
                continue;
            }
            framebuffer_blit_opaque(buffer, &clip, x, y + VIEW_TOP, image->pixels, image->width, image->height);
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
            if (shape < 2) {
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
            framebuffer_blit_shade(buffer, &clip, x, y + VIEW_TOP, image->pixels, image->width, image->height, shade->darken);
        }
    }
}
