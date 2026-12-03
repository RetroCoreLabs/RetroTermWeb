/*
 * keymenu.h - the menu that Ctrl+] opens in rt_shell: TDV keys by name, break, quit.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * A window of the operating system may keep ALT keys for itself, and has no keys named HJELP
 * or SLUTT. In the menu a name is typed on the status line and Return sends that key:
 *
 *   HJELP, help, slutt, push1, rollup ...   any name rt_keys_find_name knows
 *   shift NAME, ctrl NAME                   the key pressed with SHIFT or CTRL
 *   break                                   the break of the BREAK key
 *   quit                                    close the connection and end the program
 *
 * ESC or an empty line closes the menu. No operating system: the program gives the key events
 * and carries out the action that comes back.
 */
#ifndef KEYMENU_H
#define KEYMENU_H

#include <stdbool.h>

#include "keys_in.h"

#define KEYMENU_LINE_MAX 40u /**< longest typed line, without the NUL */

/** What the program does after an event. */
typedef enum
{
    KEYMENU_NONE,  /**< nothing; the menu is still open */
    KEYMENU_CLOSE, /**< the menu closed without an action */
    KEYMENU_PRESS, /**< press key with mods; the menu closed */
    KEYMENU_BREAK, /**< send a break; the menu closed */
    KEYMENU_QUIT   /**< end the program */
} KeymenuAction;

/** The menu. Zero it before the first use. */
typedef struct
{
    bool open;
    char line[KEYMENU_LINE_MAX + 1u];
    char message[KEYMENU_LINE_MAX + 1u]; /**< "unknown key: X" after a name that is not one */
    int key;                             /**< of KEYMENU_PRESS */
    unsigned mods;                       /**< of KEYMENU_PRESS */
} Keymenu;

/**
 * @brief Open the menu with an empty line.
 * @param menu The menu.
 */
void keymenu_open(Keymenu *menu);

/**
 * @brief Take one key event while the menu is open.
 * @param menu  The menu.
 * @param event The event.
 * @return What to do; with KEYMENU_PRESS the key is in menu->key and menu->mods.
 */
KeymenuAction keymenu_event(Keymenu *menu, const KeyEvent *event);

/**
 * @brief The text for the status line while the menu is open.
 * @param menu The menu.
 * @param text Gets the text, ended with NUL.
 * @param cap  Room in text.
 */
void keymenu_prompt(const Keymenu *menu, char *text, size_t cap);

#endif
