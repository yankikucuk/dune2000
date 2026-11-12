#include "interface/interface_save.h"

void interface_save_state(const Interface *interface, SaveHeader *header)
{
    header->scroll_x = interface->view.scroll_x;
    header->scroll_y = interface->view.scroll_y;
    SavedInterface *saved = &header->interface;
    saved->sidebar_page = interface->sidebar_page;                    /* 0x50efa0 */
    saved->cursor_mode = interface->cursor_mode;                      /* 0x50efa8 */
    saved->place_type = interface->place_type;
    saved->map_toggle = interface->map_toggle;                        /* 0x50efac */
    saved->placement_valid = interface->placement_valid;              /* 0x50efad */
    saved->building_scroll = interface->building_scroll;              /* 0x50efb0 */
    saved->unit_scroll = interface->unit_scroll;                      /* 0x50efb4 */
    saved->building_scroll_drawn = interface->building_scroll_drawn;  /* 0x50efb8 */
    saved->unit_scroll_drawn = interface->unit_scroll_drawn;          /* 0x50efbc */
    saved->drag_x = interface->drag_x;                                /* 0x50efc0 */
    saved->drag_y = interface->drag_y;                                /* 0x50efc4 */
    saved->dragging = interface->dragging;                            /* 0x50efc8 */
    saved->unused = 0;
}

void interface_restore_state(Interface *interface, const SaveHeader *header)
{
    interface->view.scroll_x = header->scroll_x;
    interface->view.scroll_y = header->scroll_y;
    const SavedInterface *saved = &header->interface;
    interface->sidebar_page = saved->sidebar_page;
    interface->cursor_mode = saved->cursor_mode;
    interface->place_type = saved->place_type;
    interface->map_toggle = saved->map_toggle != 0;
    interface->placement_valid = saved->placement_valid != 0;
    interface->building_scroll = saved->building_scroll;
    interface->unit_scroll = saved->unit_scroll;
    interface->building_scroll_drawn = saved->building_scroll_drawn;
    interface->unit_scroll_drawn = saved->unit_scroll_drawn;
    interface->drag_x = saved->drag_x;
    interface->drag_y = saved->drag_y;
    interface->dragging = saved->dragging != 0;
    interface->radar_fade_next = 1;    /* 0x429bc2 */
    interface->radar_fade_step = -1;   /* nothing drawn yet this frame */
}
