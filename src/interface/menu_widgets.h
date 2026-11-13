/* The widget classes the page code of menu.c hands its events and draws
   to: CListBox (menu_list_box.c, list-box.md, list-box-input.md,
   list-box-draw.md) and CValueBar (menu_value_bar.c, value-bar.md), and the
   drawing primitives of the render area that every class uses
   (10-render/shapes.md). Internal to the menu engine. */
#ifndef DUNE2000_INTERFACE_MENU_WIDGETS_H
#define DUNE2000_INTERFACE_MENU_WIDGETS_H

#include "interface/menu.h"

/* ---- drawing primitives (menu.c) ---- */

/* The shapes of 10-render/shapes.md in a colours.uib row's exact colour
   (menu_pen): every row is drawn, row 0 (Transparent) as black; the
   widgets that keep the screen under them test for row 0 themselves. */
/* DrawHLine 0x415570: `length` pixels to the right of (x, y). */
void menu_hline(MenuSystem *menu, Framebuffer *buffer, int x, int y, int length, MenuColour colour);
/* DrawBevelBox 0x415780: the box filled, then its left edge light, its
   bottom and right edges dark and its top edge light, in that order. */
void menu_bevel_box(MenuSystem *menu, Framebuffer *buffer, int x, int y, int width, int height, MenuColour fill,
                    MenuColour light, MenuColour dark);
/* DrawBevelBoxText 0x4156f0: the bevel box with a string centred in it. */
void menu_bevel_box_text(MenuSystem *menu, Framebuffer *buffer, int x, int y, int width, int height, MenuColour fill,
                         MenuColour light, MenuColour dark, const char *text, MenuColour text_colour);
/* DrawRectFrame 0x415260: the four edges in one colour. */
void menu_rect_frame(MenuSystem *menu, Framebuffer *buffer, int x, int y, int width, int height, MenuColour colour);
/* DrawString 0x415d20 in font 0 at (x, y). */
void menu_draw_string(MenuSystem *menu, Framebuffer *buffer, int x, int y, const char *text, MenuColour colour);
/* TextWidth 0x4160d0 in font 0. */
int menu_text_width(const MenuSystem *menu, const char *text);
/* The height of font 0 (+4 of its first glyph record, `fontHeight_779`). */
int menu_font_height(const MenuSystem *menu);
/* A picture blitted at (x, y), clipped to the rectangle (BlitClipTImage 0x4188a0). */
void menu_blit_clipped(Framebuffer *buffer, const UiImage *image, int x, int y, int left, int top, int right,
                       int bottom);
/* CUIObject::HitTest 0x46d3e0: the widget's rectangle, and in 8-bit
   colour a transparent pixel of `picture` is a miss. */
bool menu_hit_test(MenuSystem *menu, int x, int y, int width, int height, const UiImage *picture, int point_x,
                   int point_y);
/* The screen's colour depth (gBitDepth 0x4e6cd8): the menus run at 16
   bits, pages above a game at the game's depth. */
int menu_screen_depth(MenuSystem *menu);

/* ---- CListBox (menu_list_box.c) ---- */

/* The constructor's part after the base record (0x46e910): the empty
   slot, the arrow buttons and the thumb. The colours and pictures are
   already in the widget. */
void menu_list_construct(MenuSystem *menu, MenuWidget *list, const char *const picture_names[6]);
void menu_list_free_entries(MenuWidget *list);
/* The rows a list box shows (`rows_788` = h / font height, 0x46e9c9). */
int menu_list_rows(const MenuSystem *menu, const MenuWidget *list);
/* CListBox::OnMouseDown 0x46ffc0. */
void menu_list_mouse_down(MenuSystem *menu, MenuPage *page, MenuWidget *list, int x, int y, bool double_click);
/* CListBox::DragThumb 0x4705c0. */
void menu_list_drag_thumb(MenuSystem *menu, MenuWidget *list, int y);
/* CListBox::TrackArrowButtons 0x470830. */
void menu_list_track_arrows(MenuWidget *list, int x, int y);
/* CListBox::OnMouseUp 0x470880. */
void menu_list_mouse_up(MenuSystem *menu, MenuWidget *list, int x, int y);
/* CListBox::Draw 0x470ac0 (the single-player parts). */
void menu_list_draw(MenuSystem *menu, Framebuffer *buffer, MenuWidget *list);

/* ---- CValueBar (menu_value_bar.c) ---- */

/* The constructor's range and value (0x4745de..0x4746f8). */
void menu_value_bar_construct(MenuWidget *bar, uint32_t minimum, uint32_t maximum, uint32_t step, uint32_t value);
/* The value setter the code inlines everywhere (0x474605, 0x46ca43,
   0x4654a0, 0x41ef58): four unsigned clamps, and a changed value moves the
   thumb. */
void menu_value_bar_set(MenuWidget *bar, uint32_t value);
/* CValueBar::OnMouseDown 0x474a00. */
void menu_value_bar_mouse_down(MenuSystem *menu, MenuWidget *bar, int x, int y);
/* CValueBar::OnDrag 0x474d90. */
void menu_value_bar_drag(MenuWidget *bar, int x);
/* CValueBar::AutoRepeat 0x474810, with the pointer at (x, y). */
void menu_value_bar_auto_repeat(MenuSystem *menu, MenuWidget *bar, int x, int y);
/* The release part of CInterface::OnLButtonUp for a value bar (0x41f88d..0x41f948). */
void menu_value_bar_mouse_up(MenuSystem *menu, MenuPage *page, MenuWidget *bar);
/* CValueBar::Draw 0x474f70. */
void menu_value_bar_draw(MenuSystem *menu, Framebuffer *buffer, const MenuWidget *bar);

#endif
