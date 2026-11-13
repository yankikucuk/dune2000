/* The named UI variables of the page scripts: one table per value kind
   (S1, S2, S4 signed 1/2/4 bytes, U1, U2, U4 unsigned, BF a 0/1 byte,
   String a text), entries of 0x44 bytes in .rdata from 0x4c64c8
   (ui-variables.md), plus the 24 enum constants at 0x4c7888.

   A command names its variable and the kind is fixed by the command
   (SetValueU1To looks only in the U1 table), so a name the kind's table
   does not hold does nothing. A write goes through the entry's callback
   when it has one, and the callback replaces the store; otherwise the
   value is stored with the kind's width. The values live in the menu's
   name-keyed registry (menu_get_int / menu_set_int), which keeps every
   variable at its own storage width. */
#ifndef DUNE2000_INTERFACE_MENU_VARIABLES_H
#define DUNE2000_INTERFACE_MENU_VARIABLES_H

#include "interface/menu.h"

#include <stdbool.h>
#include <stdint.h>

typedef enum MenuVariableKind {
    MENU_VARIABLE_S1, MENU_VARIABLE_S2, MENU_VARIABLE_S4,
    MENU_VARIABLE_U1, MENU_VARIABLE_U2, MENU_VARIABLE_U4,
    MENU_VARIABLE_BF, MENU_VARIABLE_STRING
} MenuVariableKind;

/* The entries of a kind's table (1, 4, 3, 11, 5, 4, 23, 23). */
int menu_variable_count(MenuVariableKind kind);
/* The name of entry `index` of a kind's table. */
const char *menu_variable_name(MenuVariableKind kind, int index);
/* The index of `name` in the kind's table (exact strcmp like the
   handlers' inlined compare), -1 when the table has no such entry. */
int menu_variable_find(MenuVariableKind kind, const char *name);
/* A value as the named variable's global holds it: cut to the width of
   the widest table that holds the name and sign-extended for the signed
   kinds; a name no table holds keeps all 32 bits. */
int32_t menu_variable_normalise(const char *name, int32_t value);

/* Entry `index` of a numeric kind read with the kind's width and sign
   (the getters 0x467620.. and the lookups 0x476170..). */
int32_t menu_variable_read(MenuSystem *menu, MenuVariableKind kind, int index);
/* Write a numeric entry: its callback with the full 32-bit value when it
   has one, else the low bytes of the kind's width (the setters
   0x465a40..0x4671f0). */
void menu_variable_write(MenuSystem *menu, MenuVariableKind kind, int index, int32_t value);
/* The text of string entry `index`; never NULL. */
const char *menu_variable_read_string(MenuSystem *menu, int index);
/* Write string entry `index` through its callback or by copying. */
void menu_variable_write_string(MenuSystem *menu, int index, const char *text);

/* The index of an enum constant name (0x4c7888, 24 entries), -1 when unknown. */
int menu_enum_find(const char *name);
/* The value of enum constant `index`. */
uint32_t menu_enum_value(int index);

/* RefreshCratesText (0x47b4f0) and RefreshWormsText (0x47b680): the first
   loaded set-up page's "crates" / "worms" text box shows the option. */
void menu_refresh_crates_text(MenuSystem *menu);
void menu_refresh_worms_text(MenuSystem *menu);

#endif
