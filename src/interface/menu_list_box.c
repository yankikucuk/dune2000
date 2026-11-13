/* CListBox (list-box.md, list-box-input.md, list-box-draw.md): the
   scrolling list of the menu pages. It keeps growing arrays of entry
   texts, colours, data words and multi-select marks, two arrow buttons in
   its top and bottom right corners and a scroll thumb between them. The
   network lobby parts (player icons, suffixes, the host pages' row
   handling) are N/A: network play is deferred (ADR 0004). */
#include "interface/menu_widgets.h"

#include "core/text.h"
#include "interface/menu_commands.h"

#include <stdlib.h>
#include <string.h>

#define ARROW_SIZE 0x10              /* the arrow buttons and the scroll column (0x46ea4f) */
#define MINIMUM_THUMB 5              /* 0x46f37a */
#define SCROLL_BAR_HEIGHT 0x24       /* 0x470ce8: lower boxes get no scroll bar */
#define WRAP_MARGIN 0x14             /* AddWrappedEntry: the text width is w - 20 (0x46f403) */
#define BREAK_CHARACTER 0xac         /* a break that also ends the line */

/* ---- the entry arrays ---- */

/* SetfEntryArraySize (0x46ef10): every array resized to `size`, the
   common part kept; new texts and marks cleared. New data and colour
   slots are whatever the allocator gives in the original; here they are
   zero. Texts beyond a smaller size are not freed (they were moved). */
static bool set_array_size(MenuWidget *list, int size)
{
    if (list->capacity == size) return true;
    int keep = list->capacity < size ? list->capacity : size;
    char **entries = calloc((size_t)(size > 0 ? size : 1), sizeof *entries);
    MenuColour *colours = calloc((size_t)(size > 0 ? size : 1), sizeof *colours);
    uint32_t *data = calloc((size_t)(size > 0 ? size : 1), sizeof *data);
    uint8_t *marks = calloc((size_t)(size > 0 ? size : 1), sizeof *marks);
    if (entries == NULL || colours == NULL || data == NULL || marks == NULL) {
        free(entries);
        free(colours);
        free(data);
        free(marks);
        return false;
    }
    if (keep > 0) {
        memcpy(entries, list->entries, sizeof *entries * (size_t)keep);
        memcpy(colours, list->entry_colours, sizeof *colours * (size_t)keep);
        memcpy(data, list->entry_data, sizeof *data * (size_t)keep);
        memcpy(marks, list->entry_marks, sizeof *marks * (size_t)keep);
    }
    free(list->entries);
    free(list->entry_colours);
    free(list->entry_data);
    free(list->entry_marks);
    list->entries = entries;
    list->entry_colours = colours;
    list->entry_data = data;
    list->entry_marks = marks;
    list->capacity = size;
    return true;
}

void menu_list_free_entries(MenuWidget *list)
{
    for (int i = 0; i < list->capacity; i++) free(list->entries[i]);
    free(list->entries);
    free(list->entry_colours);
    free(list->entry_data);
    free(list->entry_marks);
    list->entries = NULL;
    list->entry_colours = NULL;
    list->entry_data = NULL;
    list->entry_marks = NULL;
    list->capacity = 0;
    list->entry_count = 0;
}

/* ---- the scroll window and the thumb ---- */

/* The column of the arrows and the track: x + w - 16 .. x + w. */
static int column_left(const MenuWidget *list)
{
    return list->x + list->width - ARROW_SIZE;
}

/* The track runs from below the top arrow's place to the bottom arrow's
   place (`upBottom_7b0`, `downTop_7b8`), whatever size the arrow pictures have. */
static int track_top(const MenuWidget *list)
{
    return list->y + ARROW_SIZE;
}

static int track_bottom(const MenuWidget *list)
{
    return list->y + list->height - ARROW_SIZE;
}

/* The thumb update the code writes out in five places and as sub_462d90:
   the size is the visible share of the track (signed), at least 5; the
   position the last visible entry's share (unsigned). The end test
   compares the relative position with the absolute track end (a faithful
   quirk, list-box.md). */
static void place_thumb(MenuWidget *list)
{
    uint32_t count = (uint16_t)list->entry_count;
    if (count == 0) return;
    int down_top = track_bottom(list);
    int track = down_top - track_top(list);
    uint32_t rows = (uint16_t)list->rows;
    uint32_t size = (uint32_t)((int32_t)(track * (int32_t)rows) / (int32_t)count);
    if (size > (uint32_t)track) size = (uint32_t)track;
    else if (size < MINIMUM_THUMB) size = MINIMUM_THUMB;
    uint32_t position = (uint32_t)((list->last - (int)rows + 1) * track) / count;
    if (position + size > (uint32_t)down_top) position = (uint32_t)down_top - size;
    list->thumb_top = (int)(position + (uint32_t)track_top(list));
    list->thumb_bottom = list->thumb_top + (int)size;
}

/* The last visible entry from the first (0x46f31b and its copies). */
static void set_last(MenuWidget *list)
{
    uint16_t count = (uint16_t)list->entry_count, rows = (uint16_t)list->rows;
    list->last = count > rows ? list->top + rows - 1 : (uint16_t)(count - 1);
}

/* The first visible entry clamped into 0 .. count - rows with 16-bit
   arithmetic, as every scrolling path writes it (0x4700cd, 0x4708bb ...). */
static int clamp_first(const MenuWidget *list, int16_t first)
{
    int room = (int)(uint16_t)list->entry_count - (int)(uint16_t)list->rows;
    if (first < 0) first = 0;
    else if ((int)first > room) first = (int16_t)(list->entry_count - list->rows);
    if (first < 0) first = 0;
    return first;
}

/* A new first entry, its last one and the thumb; nothing when the first
   entry does not change. */
static bool scroll_to(MenuWidget *list, int first)
{
    if ((uint16_t)list->top == (uint16_t)first) return false;
    list->top = (uint16_t)first;
    set_last(list);
    place_thumb(list);
    return true;
}

void menu_list_scroll_to(MenuWidget *list, int first)
{
    scroll_to(list, first);
}

/* After the count changed: scrollable when the entries do not fit. */
static void update_window(MenuWidget *list)
{
    uint16_t count = (uint16_t)list->entry_count, rows = (uint16_t)list->rows;
    list->scrollable = count > rows;
    list->last = count > rows ? list->top + rows - 1 : (uint16_t)(count - 1);
}

/* The first entry pulled back when the window runs past the end
   (DelEntry 0x46f9c3, DropOldestEntries 0x46fc5c). */
static void keep_window_inside(MenuWidget *list)
{
    if ((int)(uint16_t)list->rows + list->top > (int)(uint16_t)list->entry_count) {
        scroll_to(list, clamp_first(list, (int16_t)(list->entry_count - list->rows)));
    }
}

/* ---- construction ---- */

int menu_list_rows(const MenuSystem *menu, const MenuWidget *list)
{
    (void)menu;
    return list->rows;
}

int menu_list_visible_rows(const MenuSystem *menu, const MenuWidget *list)
{
    return menu_list_rows(menu, list);
}

void menu_list_construct(MenuSystem *menu, MenuWidget *list, const char *const picture_names[6])
{
    /* 0x46e9c9: rows = h / height of font 0 (idiv) */
    int font_height = menu_font_height(menu);
    list->rows = (uint16_t)(font_height > 0 ? list->height / font_height : 0);
    list->entry_count = 0;
    if (list->empty_slot) {
        /* 0x46ea0f: one NULL entry, the empty slot */
        list->entry_count = 1;
        set_array_size(list, 1);
    }
    list->top = 0;
    list->scrollable = false;
    list->dragging = false;
    list->selected = 0;
    list->thumb_top = track_top(list);
    list->thumb_bottom = track_bottom(list);
    /* 0x46ec2a, 0x46ed78: the arrow buttons; a picture sets its size */
    for (int a = 0; a < 2; a++) {
        MenuListArrow *arrow = &list->arrows[a];
        arrow->x = column_left(list);
        arrow->y = a == 0 ? list->y : track_bottom(list);
        arrow->width = ARROW_SIZE;
        arrow->height = ARROW_SIZE;
        arrow->image[0] = list->image[2 + 2 * a];
        arrow->image[1] = list->image[3 + 2 * a];
        for (int i = 0; i < 2; i++) {
            if (arrow->image[i] == NULL) continue;
            arrow->width = arrow->image[i]->width;
            arrow->height = arrow->image[i]->height;
        }
        const char *up = picture_names[2 + 2 * a], *down = picture_names[3 + 2 * a];
        arrow->distinct_pictures = up != NULL && down != NULL && text_compare_nocase(up, down) != 0;
    }
}

/* ---- the entry methods ---- */

/* CListBox::SetCurrentRow (0x46fed0). The handicap and double-click
   commands it runs through the manager are network commands. */
void menu_list_set_current_row(MenuSystem *menu, MenuPage *page, MenuWidget *list, int row, bool double_click)
{
    row = (uint16_t)row;
    list->current_row = row;
    if (double_click) {
        list->selected = row;
        return;
    }
    if (list->multi_select) {
        if (row != 0) {
            list->entry_marks[row - 1] = list->entry_marks[row - 1] == 0;
            return;
        }
        for (int i = 0; i < (uint16_t)list->entry_count; i++) list->entry_marks[i] = 0;
        return;
    }
    if ((uint16_t)list->selected == row) return;
    list->selected = row;
    menu_command_value_changed(menu, page, list);        /* RunSpecialCommands 0x46bfa0 */
    menu_command_refresh_page(menu, menu_top(menu), false);   /* RefreshPageValues(0) */
}

/* DropOldestEntries (0x46fbc0): a cropped list drops its first entry
   while it holds as many entries as rows; the slot cleared is
   entries[rows - 1] (a faithful quirk). */
static void drop_oldest(MenuSystem *menu, MenuPage *page, MenuWidget *list)
{
    if ((uint16_t)list->rows > (uint16_t)list->entry_count) return;
    do {
        free(list->entries[0]);
        for (int i = 1; i < (uint16_t)list->entry_count; i++) {
            list->entries[i - 1] = list->entries[i];
            list->entry_colours[i - 1] = list->entry_colours[i];
            list->entry_data[i - 1] = list->entry_data[i];
            list->entry_marks[i - 1] = list->entry_marks[i];
        }
        if (list->rows - 1 < list->capacity) list->entries[list->rows - 1] = NULL;
        list->entry_count--;
        keep_window_inside(list);
        update_window(list);
    } while ((uint16_t)list->rows <= (uint16_t)list->entry_count);
    menu_list_set_current_row(menu, page, list, 0, false);
    place_thumb(list);
}

void menu_list_add_entry(MenuSystem *menu, MenuPage *page, MenuWidget *list, const char *text, MenuColour colour,
                         uint32_t data)
{
    if (list->cropped) drop_oldest(menu, page, list);
    if (list->capacity <= list->entry_count && !set_array_size(list, list->entry_count + 1)) return;
    int index = list->entry_count;
    free(list->entries[index]);
    list->entries[index] = strdup(text);
    /* colour 0 (here MENU_COLOUR_TRANSPARENT) is the list's font colour */
    list->entry_colours[index] = colour != MENU_COLOUR_TRANSPARENT ? colour : list->colour[1];
    list->entry_data[index] = data;
    list->entry_marks[index] = 0;
    list->entry_count++;
    update_window(list);
    place_thumb(list);
}

void menu_list_add(MenuSystem *menu, MenuPage *page, MenuWidget *list, const char *text, MenuColour colour)
{
    menu_list_add_entry(menu, page, list, text, colour, 0);
}

/* The first `length` bytes of `text`. */
static void copy_prefix(char *out, size_t out_size, const char *text, size_t length)
{
    if (length >= out_size) length = out_size - 1;
    memcpy(out, text, length);
    out[length] = 0;
}

/* One line of AddWrappedEntry: blanks and break characters trimmed at
   both ends (an empty line reads p[-1], a faithful quirk the port does
   not repeat). */
static void add_trimmed_line(MenuSystem *menu, MenuPage *page, MenuWidget *list, char *line, MenuColour colour,
                             uint32_t data)
{
    while (*line == ' ' || (unsigned char)*line == BREAK_CHARACTER) line++;
    size_t length = strlen(line);
    while (length > 0 && (line[length - 1] == ' ' || (unsigned char)line[length - 1] == BREAK_CHARACTER)) line[--length] = 0;
    menu_list_add_entry(menu, page, list, line, colour, data);
}

void menu_list_add_wrapped(MenuSystem *menu, MenuPage *page, MenuWidget *list, const char *text, MenuColour colour)
{
    char line[5000];
    if (list->cropped) drop_oldest(menu, page, list);
    uint32_t maximum = (uint32_t)(list->width - WRAP_MARGIN);
    if ((uint32_t)menu_text_width(menu, text) < maximum) {
        menu_list_add_entry(menu, page, list, text, colour, 0);
        return;
    }
    const char *cursor = text;
    size_t fit = 0, scan = 0;
    bool finished = false;
    while (!finished) {
        cursor += fit;
        fit = 0;
        scan = 0;
        bool emitted = false;
        if (strchr(cursor, ' ') == NULL && (uint32_t)menu_text_width(menu, cursor) >= maximum) {
            /* 0x46f490: one word too wide, cut a character at a time */
            size_t length = strlen(cursor);
            copy_prefix(line, sizeof line, cursor, length);
            while (length > 0) {
                if ((uint32_t)menu_text_width(menu, line) < maximum) break;
                line[--length] = 0;
            }
            menu_list_add_entry(menu, page, list, line, colour, 0);
            cursor += length;
            if (length == 0) return;     /* not even one character fits: the original loops for ever */
            continue;
        }
        while (!emitted) {
            /* 0x46f54e: scan to the next space, break character or the end */
            if ((unsigned char)cursor[scan] != BREAK_CHARACTER) {
                while (cursor[scan] != ' ' && cursor[scan] != 0) {
                    char next = cursor[scan + 1];
                    scan++;
                    if ((unsigned char)next == BREAK_CHARACTER) break;
                }
            }
            if (cursor[scan] == ' ') {
                scan++;
                if (fit == 0) {
                    /* the line's first word: shortened until it fits */
                    copy_prefix(line, sizeof line, cursor, scan);
                    while ((uint32_t)menu_text_width(menu, line) > maximum && scan > 0) {
                        scan--;
                        line[strlen(line) - 1] = 0;
                    }
                }
            } else if ((unsigned char)cursor[scan] == BREAK_CHARACTER) {
                scan++;
                emitted = true;
                copy_prefix(line, sizeof line, cursor, scan);
                if ((uint32_t)menu_text_width(menu, line) < maximum) fit = scan;
                else scan = fit;
            }
            copy_prefix(line, sizeof line, cursor, scan);
            if (!emitted && (uint32_t)menu_text_width(menu, line) < maximum && fit != scan) {
                fit = scan;          /* still fits: scan on */
                continue;
            }
            if (fit == scan && !emitted) finished = true;
            emitted = true;
            copy_prefix(line, sizeof line, cursor, fit);
            add_trimmed_line(menu, page, list, line, colour, 0);
        }
    }
}

void menu_list_delete_selected(MenuSystem *menu, MenuPage *page, MenuWidget *list)
{
    int selected = (uint16_t)list->selected;
    if (selected == 0) return;
    free(list->entries[selected - 1]);
    list->entries[selected - 1] = NULL;
    /* 0x46f94e: the loop reads one entry past the last one; the port stops
       inside the arrays */
    for (int i = selected - 1; i < (uint16_t)list->entry_count; i++) {
        bool inside = i + 1 < list->capacity;
        list->entries[i] = inside ? list->entries[i + 1] : NULL;
        list->entry_colours[i] = inside ? list->entry_colours[i + 1] : 0;
        list->entry_data[i] = inside ? list->entry_data[i + 1] : 0;
        list->entry_marks[i] = inside ? list->entry_marks[i + 1] : 0;
    }
    list->entry_count--;
    if (list->capacity != 0) set_array_size(list, list->capacity - 1);
    keep_window_inside(list);
    update_window(list);
    if ((uint16_t)list->selected > (uint16_t)list->entry_count) {
        menu_list_set_current_row(menu, page, list, list->entry_count, false);
    }
    place_thumb(list);
}

void menu_list_clear(MenuWidget *list)
{
    /* ClearEntries (0x46fe60): the arrays, the selection, the marks and
       the thumb stay */
    for (int i = 0; i < list->capacity; i++) {
        free(list->entries[i]);
        list->entries[i] = NULL;
    }
    list->entry_count = 0;
    list->top = 0;
    list->last = 0xffff;
}

/* ---- input ---- */

static bool arrow_hit(MenuSystem *menu, const MenuListArrow *arrow, int x, int y)
{
    return menu_hit_test(menu, arrow->x, arrow->y, arrow->width, arrow->height, arrow->image[0], x, y);
}

static bool point_in(int x, int y, int left, int top, int right, int bottom)
{
    return x >= left && x < right && y >= top && y < bottom;
}

void menu_list_mouse_down(MenuSystem *menu, MenuPage *page, MenuWidget *list, int x, int y, bool double_click)
{
    if (list->cropped) return;
    if (list->scrollable) {
        for (int a = 0; a < 2; a++) {
            MenuListArrow *arrow = &list->arrows[a];
            if (arrow_hit(menu, arrow, x, y) && !arrow->armed) arrow->pressed = arrow->armed = true;
        }
        int right = list->x + list->width;
        if (point_in(x, y, column_left(list), track_top(list), right, track_bottom(list))) {
            if (point_in(x, y, column_left(list), list->thumb_top, right, list->thumb_bottom)) {
                /* 0x4700a7: grab the thumb */
                list->dragging = true;
                list->drag_offset = menu->mouse_y - list->thumb_top;
            } else if (y < list->thumb_top) {
                scroll_to(list, clamp_first(list, (int16_t)(list->top - list->rows)));      /* page up */
            } else if (y > list->thumb_bottom) {
                scroll_to(list, clamp_first(list, (int16_t)(list->top + list->rows)));      /* page down */
            }
        }
    }
    /* 0x4701ee: the network host and client pages' playerList rows are N/A */
    int row_top = list->y, row_bottom = list->y + menu_font_height(menu);
    int row_right = list->x + list->width - ARROW_SIZE;
    int entry = (uint16_t)list->top;
    int row = 0;
    if (entry >= (uint16_t)list->entry_count) return;
    for (;;) {
        if (point_in(x, y, list->x, row_top, row_right, row_bottom)) break;
        row_top += menu_font_height(menu);
        row_bottom += menu_font_height(menu);
        row++;
        if (row == (uint16_t)list->rows) return;
        entry++;
        if (entry >= (uint16_t)list->entry_count) return;
    }
    /* 0x470572: the top visible row of an empty-slot list selects nothing,
       even when the list is scrolled (a faithful quirk) */
    if (list->empty_slot && row == 0) {
        menu_list_set_current_row(menu, page, list, 0, false);
        return;
    }
    menu_list_set_current_row(menu, page, list, entry + 1, double_click);
}

void menu_list_drag_thumb(MenuSystem *menu, MenuWidget *list, int y)
{
    (void)menu;
    int size = list->thumb_bottom - list->thumb_top;
    int top_edge = track_top(list);
    int length = track_bottom(list) - top_edge;
    int top = y - list->drag_offset;
    if (top <= top_edge) {
        /* 0x4705ef: to the start (count < rows gives count - rows, then 0) */
        int16_t first = 0;
        if ((int)(uint16_t)list->entry_count - (int)(uint16_t)list->rows < 0) first = (int16_t)(list->entry_count - list->rows);
        if (first < 0) first = 0;
        scroll_to(list, first);
        return;
    }
    if (top >= top_edge + length - size) {
        /* 0x4706e3: to the end */
        int16_t first = (int16_t)(list->entry_count - list->rows);
        if (first < 0) first = 0;
        scroll_to(list, first);
        return;
    }
    /* 0x470776: the thumb follows the pointer and sets the first entry */
    list->thumb_top = top;
    list->thumb_bottom = top + size;
    int range = (int)(uint16_t)list->entry_count - (int)(uint16_t)list->rows;
    int value = length - size != 0 ? (top - top_edge) * range / (length - size) : 0;
    if (value < 0) value = 0;
    int16_t first = (int16_t)value;
    if (first < 0) first = 0;
    else if ((int)first > range) first = (int16_t)(list->entry_count - list->rows);
    if (first < 0) first = 0;
    if ((uint16_t)list->top == (uint16_t)first) return;
    list->top = (uint16_t)first;
    set_last(list);
}

void menu_list_track_arrows(MenuWidget *list, int x, int y)
{
    /* CButton::TrackMouse (0x46da60) on each armed arrow */
    for (int a = 0; a < 2; a++) {
        MenuListArrow *arrow = &list->arrows[a];
        if (arrow->armed) arrow->pressed = point_in(x, y, arrow->x, arrow->y, arrow->x + arrow->width, arrow->y + arrow->height);
    }
}

void menu_list_mouse_up(MenuSystem *menu, MenuWidget *list, int x, int y)
{
    /* the up arrow scrolls back one entry, the down arrow on one; the
       arrows have no commands (RunCommands runs on an empty list) */
    for (int a = 0; a < 2; a++) {
        MenuListArrow *arrow = &list->arrows[a];
        if (!arrow->armed) continue;
        if (arrow_hit(menu, arrow, x, y)) scroll_to(list, clamp_first(list, (int16_t)(list->top + (a == 0 ? -1 : 1))));
        /* CButton::SetPressed(0) (0x46da20) */
        arrow->armed = false;
        arrow->pressed = false;
    }
}

/* ---- drawing ---- */

/* CButton::Draw (0x46dae0) of an arrow: its picture or a bevel box, the
   caption of text 0 in the list's font colour. */
static void draw_arrow(MenuSystem *menu, Framebuffer *buffer, const MenuWidget *list, const MenuListArrow *arrow)
{
    const char *caption = menu_text(menu, 0);
    int text_width = menu_text_width(menu, caption);
    int free_height = arrow->height - menu_font_height(menu);
    const UiImage *picture = arrow->pressed ? arrow->image[1] : arrow->image[0];
    if (picture != NULL) {
        menu_blit_clipped(buffer, picture, arrow->x, arrow->y, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
        /* a button without commands keeps its caption in place when pressed */
        menu_draw_string(menu, buffer, arrow->x + (arrow->width - text_width) / 2, arrow->y + free_height / 2, caption,
                         list->colour[1]);
    } else if (arrow->pressed) {
        menu_bevel_box_text(menu, buffer, arrow->x, arrow->y, arrow->width, arrow->height, list->colour[7], list->colour[5],
                            list->colour[4], caption, list->colour[1]);
    } else {
        menu_bevel_box_text(menu, buffer, arrow->x, arrow->y, arrow->width, arrow->height, list->colour[6], list->colour[4],
                            list->colour[5], caption, list->colour[1]);
    }
}

void menu_list_draw(MenuSystem *menu, Framebuffer *buffer, MenuWidget *list)
{
    /* colours: 0 back, 1 font, 2 frame, 3 highlight, 4..7 the arrows' hi, lo, up, down */
    MenuColour back = list->colour[0], font = list->colour[1], frame = list->colour[2], highlight = list->colour[3];
    /* 0x470c25: the region picture is the box's background; a transparent
       box (back colour 0) restores the screen it saved, which a full
       redraw leaves as it is; either way the rows are not cleared */
    bool has_back = list->image[0] != NULL || back == MENU_COLOUR_TRANSPARENT;
    if (list->image[0] != NULL) menu_blit_image(buffer, &(ClipRect){0, 0, SCREEN_WIDTH, SCREEN_HEIGHT}, list->image[0], list->x, list->y, true);
    else if (!has_back) menu_bevel_box(menu, buffer, list->x, list->y, list->width, list->height, back, highlight, highlight);
    bool show_scroll = list->height >= SCROLL_BAR_HEIGHT && !list->cropped;
    int font_height = menu_font_height(menu);
    int left = list->x, top = list->y, right = list->x + list->width;
    if (show_scroll) right -= ARROW_SIZE;
    int rows = 0;
    int index = (uint16_t)list->top;
    if (list->empty_slot) {
        /* 0x470d2b: entry 0 is the empty slot, shown on the top row */
        index++;
        if (!has_back) {
            if (list->selected == 0) menu_bevel_box(menu, buffer, left, top, right - left, font_height, highlight, back, back);
            else if (!list->no_highlight) menu_bevel_box(menu, buffer, left, top, right - left, font_height, back, back, back);
        }
        menu_draw_string(menu, buffer, left + 5, top, menu_text(menu, menu_text_id(menu, "EmptySlot")), font);
        rows = 1;
        top += font_height;
    }
    while (index < (uint16_t)list->entry_count) {
        if (list->multi_select) {
            if (list->entry_marks[index] != 0 && !list->no_highlight) {
                menu_bevel_box(menu, buffer, left, top, right - left, font_height, highlight, back, back);
            }
        } else if ((uint16_t)list->selected == index + 1 && !list->no_highlight) {
            menu_bevel_box(menu, buffer, left, top, right - left, font_height, highlight, back, back);
        } else if (!has_back) {
            menu_bevel_box(menu, buffer, left, top, right - left, font_height, back, back, back);
        }
        if (list->entries[index] != NULL) {
            menu_draw_string(menu, buffer, left + 2, top, list->entries[index], list->entry_colours[index]);
        }
        top += font_height;
        rows++;
        if ((uint16_t)rows == (uint16_t)list->rows) break;
        index++;
    }
    /* 0x472cea: the scroll bar */
    if (show_scroll) {
        int column = column_left(list), column_right = list->x + list->width;
        menu_rect_frame(menu, buffer, column, track_top(list), ARROW_SIZE, track_bottom(list) - track_top(list), frame);
        int thumb_top = list->scrollable ? list->thumb_top : track_top(list);
        int thumb_bottom = list->scrollable ? list->thumb_bottom : track_bottom(list);
        if (list->image[1] != NULL) {
            menu_blit_clipped(buffer, list->image[1], column, thumb_top, column, thumb_top, column_right, thumb_bottom);
        } else {
            menu_bevel_box_text(menu, buffer, column, thumb_top, column_right - column, thumb_bottom - thumb_top, font,
                                highlight, highlight, "", highlight);
        }
        draw_arrow(menu, buffer, list, &list->arrows[1]);
        draw_arrow(menu, buffer, list, &list->arrows[0]);
    }
    menu_rect_frame(menu, buffer, list->x, list->y, list->width, list->height, frame);
}
