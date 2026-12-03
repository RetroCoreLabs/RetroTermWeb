/*
 * keymenu.c - the menu that Ctrl+] opens in rt_shell.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "keymenu.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "retroterm/rt_keys.h"

void keymenu_open(Keymenu *menu)
{
    if (menu != NULL)
    {
        memset(menu, 0, sizeof *menu);
        menu->open = true;
    }
}

/* Take "shift " and "ctrl " off the front of the line; gives the rest. */
static const char *take_mods(const char *line, unsigned *mods)
{
    static const struct
    {
        const char *word;
        unsigned mod;
    } k_mods[] = {{"shift ", RT_MOD_SHIFT}, {"ctrl ", RT_MOD_CTRL}};
    bool found = true;

    while (found)
    {
        found = false;
        for (size_t i = 0u; i < (sizeof k_mods / sizeof k_mods[0]); i++)
        {
            const size_t length = strlen(k_mods[i].word);

            if (strncasecmp(line, k_mods[i].word, length) == 0)
            {
                *mods |= k_mods[i].mod;
                line += length;
                found = true;
            }
        }
    }
    return line;
}

/* Return was pressed: carry out the line. */
static KeymenuAction finish(Keymenu *menu)
{
    unsigned mods = 0u;
    const char *name = take_mods(menu->line, &mods);

    if (menu->line[0] == '\0')
    {
        menu->open = false;
        return KEYMENU_CLOSE;
    }
    if (strcasecmp(menu->line, "quit") == 0)
    {
        menu->open = false;
        return KEYMENU_QUIT;
    }
    if (strcasecmp(menu->line, "break") == 0)
    {
        menu->open = false;
        return KEYMENU_BREAK;
    }
    const int key = rt_keys_find_name(name);

    if (key < 0)
    {
        (void)snprintf(menu->message, sizeof menu->message, "unknown key: %.24s", name);
        menu->line[0] = '\0';
        return KEYMENU_NONE;
    }
    menu->key = key;
    menu->mods = mods;
    menu->open = false;
    return KEYMENU_PRESS;
}

KeymenuAction keymenu_event(Keymenu *menu, const KeyEvent *event)
{
    if ((menu == NULL) || (event == NULL) || !menu->open)
    {
        return KEYMENU_CLOSE;
    }
    const size_t length = strlen(menu->line);

    if ((event->kind == KEY_EVENT_MENU) ||
        ((event->kind == KEY_EVENT_KEY) && (event->host == RT_HOST_ESCAPE)))
    {
        menu->open = false;
        return KEYMENU_CLOSE;
    }
    if ((event->kind == KEY_EVENT_KEY) && (event->host == RT_HOST_RETURN))
    {
        return finish(menu);
    }
    if ((event->kind == KEY_EVENT_KEY) && (event->host == RT_HOST_BACKSPACE) && (length > 0u))
    {
        menu->line[length - 1u] = '\0';
        return KEYMENU_NONE;
    }
    /* Names are ASCII; anything else is not taken. */
    if ((event->kind == KEY_EVENT_TEXT) && (event->codepoint >= 0x20u) &&
        (event->codepoint < 0x7Fu) && (length < KEYMENU_LINE_MAX))
    {
        menu->line[length] = (char)event->codepoint;
        menu->line[length + 1u] = '\0';
        menu->message[0] = '\0';
    }
    return KEYMENU_NONE;
}

void keymenu_prompt(const Keymenu *menu, char *text, size_t cap)
{
    if ((menu == NULL) || (text == NULL) || (cap == 0u))
    {
        return;
    }
    (void)snprintf(text, cap,
                   "Key (HJELP, slutt, shift push1 ...), break, quit; Esc: back. %s%s> %s",
                   menu->message, (menu->message[0] != '\0') ? " " : "", menu->line);
}
