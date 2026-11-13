/* Menu page scripts (spec 11.2.1, 11.2.2): the shipped `.uil` files are
   binary line lists (u32 count, then u16 length + NUL-terminated bytes);
   the development text form is accepted too. The parser keeps every
   block as its keyword, name, the fixed attribute lines of the keyword
   and the command lines that follow. Widgets are built from the blocks
   by the menu engine (interface/menu.c). */
#ifndef DUNE2000_DATA_UI_SCRIPT_H
#define DUNE2000_DATA_UI_SCRIPT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Widget keywords in the match order of LoadScript (0x421210): prefixes are
   tested in this order, so TEXTBOX_L_UL precedes TEXTBOX_L. */
typedef enum UiKeyword {
    UI_KEYWORD_BACKGROUND, UI_KEYWORD_TOGGLEBUTTON, UI_KEYWORD_BUTTON, UI_KEYWORD_GROUPBOX,
    UI_KEYWORD_LISTBOX_MULTI, UI_KEYWORD_LISTBOXEMPTYSLOT, UI_KEYWORD_LISTBOX_CROPPED, UI_KEYWORD_LISTBOX,
    UI_KEYWORD_CHECKBOX, UI_KEYWORD_MULTISTATEBOX, UI_KEYWORD_EDITBOXFOCUS, UI_KEYWORD_EDITBOX,
    UI_KEYWORD_TEXTBOX_L_UL, UI_KEYWORD_TEXTBOX_R_UL, UI_KEYWORD_TEXTBOX_UL, UI_KEYWORD_TEXTBOX_L,
    UI_KEYWORD_TEXTBOX_R, UI_KEYWORD_TEXTBOX_C, UI_KEYWORD_TEXTBOX, UI_KEYWORD_VALUEBAR_NOVAL, UI_KEYWORD_VALUEBAR,
    UI_KEYWORD_ANIMATION, UI_KEYWORD_MOVIE, UI_KEYWORD_COUNT
} UiKeyword;

#define UI_SCRIPT_LINE_LENGTH 128
#define UI_SCRIPT_MAX_ATTRIBUTES 18
#define UI_SCRIPT_MAX_COMMANDS 10     /* a widget's stored commands: "No free slot for another command" */
#define UI_SCRIPT_MAX_LINES 40        /* the lines kept between a record's fixed lines and its end line */

typedef struct UiBlock {
    UiKeyword keyword;
    char name[64];
    int attribute_count;
    char attributes[UI_SCRIPT_MAX_ATTRIBUTES][UI_SCRIPT_LINE_LENGTH];   /* the fixed lines as written, comments included */
    int command_count;
    char commands[UI_SCRIPT_MAX_LINES][UI_SCRIPT_LINE_LENGTH];         /* every line up to the end line */
} UiBlock;

typedef struct UiScript {
    UiBlock *blocks;
    int count;
} UiScript;

/* The name of a keyword as written in the scripts. */
const char *ui_keyword_name(UiKeyword keyword);

/* GetToken (0x475da0): word `n` of a line, words ending at a blank (space
   or tab); word 0 of a line that starts with a blank is empty. */
void ui_token(const char *line, int n, char *out, size_t out_size);
/* GetIntToken (0x475d50): atoi of word `n` after the leading blanks. */
int ui_int_token(const char *line, int n);

/* Parse a binary or text script. Lines that belong to no block are skipped,
   like the original parser does. */
bool ui_script_parse(const uint8_t *bytes, size_t size, UiScript *out);
/* Load "<data>/UI_DATA/<file>" with the last character of the name made 'l' (".uid" -> ".uil"), ignoring case. */
bool ui_script_load(const char *data_directory, const char *registry_file, UiScript *out);
void ui_script_free(UiScript *script);

#endif
