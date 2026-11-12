/* dune2000.cfg (spec 11.8): the options the original keeps between runs.
   LoadConfig (0x460d90) reads it from the CUIManager constructor and
   SaveConfig (0x461110) writes it from the destructor (0x459b00) at exit.
   The file is the raw fields one after the other, 334 bytes, little
   endian; a short file leaves the remaining fields at their defaults. */
#ifndef DUNE2000_INTERFACE_CONFIG_H
#define DUNE2000_INTERFACE_CONFIG_H

#include "data/uib.h"
#include "interface/menu.h"

#include <stdbool.h>
#include <stdint.h>

#define CONFIG_FILE_SIZE 334
#define CONFIG_STRING_LENGTH 100

typedef struct GameConfig {
    uint8_t first_run;              /* byte 0x4e1c58: 1 plays MVE_INTRO1 at start-up, 0 MVE_INTRO3 */
    uint8_t unit_count;             /* byte 0x4ddcb8: gNetUnitCount */
    uint8_t tech_level;             /* byte 0x4ddcbc: gNetTechLevel */
    uint16_t starting_credits;      /* word 0x4ddcc0: gNetStartingCredits */
    uint8_t opponents;              /* byte 0x4ddcc4: gNetAIPlayers */
    uint8_t crates;                 /* byte 0x6b2374: gNetCrates */
    uint8_t worms;                  /* byte 0x6b2378: gNetWorms */
    char player_name[CONFIG_STRING_LENGTH];     /* 0x6b1f88: gNetPlayerName */
    uint8_t player_side;            /* byte 0x6b2380: gNetPlayerSide */
    uint8_t player_colour;          /* byte 0x6b2384: gNetPlayerColour */
    char network_text1[CONFIG_STRING_LENGTH];   /* 0x7900a0: a network string, kept as read */
    char network_text2[CONFIG_STRING_LENGTH];   /* 0x790430: a network string, kept as read */
    uint8_t network_byte;           /* byte 0x4e3088: a network option, kept as read */
    int32_t scroll_size;            /* dword 0x4e6cf0: gScrollSize */
    uint16_t game_speed;            /* word 0x4ddcd0: gLimitedModelPct */
    int32_t bits_per_pixel;         /* dword 0x4e6cdc: gGameBitsPerPixel, 8 or 16 */
    int32_t sfx_volume;             /* dword 0x4e0150: gSFXVolume */
    int32_t music_volume;           /* dword 0x4e0154: gCDVolume */
    uint8_t network_tail[5];        /* 0x4e498c, 0x4e4990, 0x7936d0, 0x7936d4, 0x7936c0: kept as read */
} GameConfig;

/* The values before any file is read: the .data initial values and the
   ones the CUIManager constructor sets (0x45971c..0x459789). */
void config_defaults(GameConfig *config);
/* The player's name before dune2000.cfg is read: the CUIManager
   constructor copies the text of key NONAME (text.uib's "NoName",
   "NONAME" in the English data; the lookup 0x475f90 ignores case) into
   gNetPlayerName (0x45993d..0x4599b4), and LoadConfig replaces it only
   when the file exists. Without that text the name stays empty. */
void config_default_player_name(GameConfig *config, const UibTable *text);
/* Read and check the file like LoadConfig: every field is read in turn,
   then out-of-range values are reset (0x460f98..0x461073). False when
   the file cannot be opened (the defaults stay). */
bool config_read(const char *path, GameConfig *config);
bool config_write(const char *path, const GameConfig *config);
/* The checks of LoadConfig, exposed for the tests. */
void config_check(GameConfig *config);

/* Copy the options into the menu variables, and back before saving. */
void config_to_menu(const GameConfig *config, MenuSystem *menu);
void config_from_menu(GameConfig *config, MenuSystem *menu);

#endif
