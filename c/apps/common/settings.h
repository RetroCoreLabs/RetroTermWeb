/*
 * settings.h - what a user chooses in the menu and keeps for the next start: the terminal
 * model, the keyboard language and the ALT keys.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Kept in a text file of lines "name = value"; # starts a comment:
 *
 *   model = tdv2200            tdv2200 or vt100
 *   language = no              a code of rt_keys_language_code
 *   alt.H = HJELP              ALT and H sends HJELP; any name rt_keys_find_name knows, or a
 *   alt.Q = none               key number such as G53; "none": ALT and Q sends no TDV key
 *   last = localhost 2323      the address of the last connect, as words of the command line
 *   host = nd100 | nd100 2323 | tdv2200 | no
 *                              a host of the menu's list: name, address, model, language
 *
 * Only ALT keys that differ from the table of the library (rt_keys_find_alt) are written. The
 * command line wins over the file. The file is read and written here; where it lives is given
 * by settings_path.
 */
#ifndef SETTINGS_H
#define SETTINGS_H

#include <stdbool.h>
#include <stddef.h>

#include "retroterm/rt_keys.h"

#define SETTINGS_ALT_DEFAULT (-2) /**< the key of the library's table */
#define SETTINGS_ALT_NONE    (-1) /**< no TDV key */
#define SETTINGS_ALT_SLOTS   24   /**< keys of the host that can be given an ALT meaning */
#define SETTINGS_LAST_MAX    120u /**< longest last address, without the NUL */
#define SETTINGS_HOSTS_MAX   16   /**< hosts in the list */
#define SETTINGS_NAME_MAX    24u  /**< longest name of a host, without the NUL */

/** A host of the list: where it is and how its terminal is set. */
typedef struct
{
    char name[SETTINGS_NAME_MAX + 1u];
    char address[SETTINGS_LAST_MAX + 1u]; /**< words of the command line: "nd100 2323" */
    RtModel model;
    RtLanguage language;
} SettingsHost;

/** One key of the host that ALT can be held with. */
typedef struct
{
    int host;         /**< RT_HOST_ code, or the upper case ASCII code of a letter or digit */
    const char *name; /**< as in the file and the menu: "H", "5", "F1", "Backspace" */
} SettingsAltSlot;

/** The settings. */
typedef struct
{
    RtModel model;
    RtLanguage language;
    int alt[SETTINGS_ALT_SLOTS]; /**< by slot: SETTINGS_ALT_DEFAULT, SETTINGS_ALT_NONE or a key */
    char last[SETTINGS_LAST_MAX + 1u]; /**< address of the last connect; empty: none yet */
    SettingsHost hosts[SETTINGS_HOSTS_MAX];
    int host_count;
} AppSettings;

/**
 * @brief The settings of a first start: TDV 2200, US keyboard, the library's ALT keys, no last
 *        address.
 * @param settings Set.
 */
void settings_defaults(AppSettings *settings);

/**
 * @brief The keys of the host that ALT can be held with, in the order of the menu.
 * @param count Set to their number, SETTINGS_ALT_SLOTS.
 * @return The table.
 */
const SettingsAltSlot *settings_alt_slots(int *count);

/**
 * @brief The TDV key that ALT and a key of the host sends. The settings change ALT without
 *        SHIFT only; ALT and SHIFT always have the meaning of the library (F1 to F8: PUSH keys
 *        9 to 16, as in the C# emulator).
 * @param settings The settings.
 * @param host     RT_HOST_ code, or the upper case ASCII code of a letter or digit.
 * @param shift    SHIFT is held.
 * @return The key, or SETTINGS_ALT_NONE.
 */
int settings_alt_key(const AppSettings *settings, int host, bool shift);

/**
 * @brief Take into the saved settings what changed in the settings in use, except the model and
 *        the language: a host of the list sets those only while connected to it (Ronny,
 *        4 December 2026), and they change in the file only by the first page of the menu.
 * @param in_use The settings in use.
 * @param saved  The settings of the file; all but model and language are made those in use.
 */
void settings_keep(const AppSettings *in_use, AppSettings *saved);

/**
 * @brief Read the settings file. A file that does not exist leaves the settings as they are;
 *        a line that can not be read is skipped and named in error.
 * @param settings Changed by the lines of the file.
 * @param path     The file.
 * @param error    Gets the first line that could not be read; may be NULL.
 * @param cap      Room in error.
 * @return 0, or -1 when a line could not be read or for a NULL pointer.
 */
int settings_load(AppSettings *settings, const char *path, char *error, size_t cap);

/**
 * @brief Write the settings file, and the folder it is in when that is missing.
 * @param settings The settings.
 * @param path     The file.
 * @return 0 or -1.
 */
int settings_save(const AppSettings *settings, const char *path);

/**
 * @brief Where the settings file of a program is: $XDG_CONFIG_HOME/PROGRAM/PROGRAM.ini, or
 *        $HOME/.config/PROGRAM/PROGRAM.ini.
 * @param program The program name.
 * @param path    Gets the path.
 * @param cap     Room in path.
 * @return 0, or -1 when neither variable is set or the path does not fit.
 */
int settings_path(const char *program, char *path, size_t cap);

#endif
