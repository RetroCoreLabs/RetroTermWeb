/*
 * keymap.c - the ALT keys a user can change, and the text of a key list.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Moved here from the settings and the menu of ndterm (c/apps/common), so that ndterm, ndtermx
 * and sintranx share one copy.
 */
#include "retroterm/rt_keymap.h"

#include <stdio.h>
#include <string.h>

#include "keys_internal.h"

#define PUSH_KEYS 8 /* Alt+1 to Alt+8 and Alt+F1 to Alt+F8 of the library: PUSH keys 1 to 8 */

/* The keys of the PC whose ALT meaning a user can change: the list the settings of ndterm had
 * when it was moved here. */
// clang-format off
static const RtKeymapSlot k_slots[RT_KEYMAP_SLOTS] = {
    {'H', "H"}, {'S', "S"}, {'U', "U"}, {'P', "P"}, {'K', "K"}, {'V', "V"}, {'D', "D"},
    {'F', "F"}, {'M', "M"}, {'A', "A"}, {'L', "L"}, {'R', "R"}, {'E', "E"}, {'W', "W"},
    {'J', "J"}, {'I', "I"}, {'X', "X"}, {'B', "B"}, {'Q', "Q"}, {'T', "T"},
    {RT_HOST_BACKSPACE, "Backspace"}, {RT_HOST_DELETE, "Delete"},
    {RT_HOST_PAGEUP, "PageUp"}, {RT_HOST_PAGEDOWN, "PageDown"},
};

/* Keys of the PC that stand for a TDV key by rt_keys_find_host, with the names shown. */
static const struct
{
    int host;
    const char *name;
} k_pc_keys[] = {
    {RT_HOST_ESCAPE, "Esc"},       {RT_HOST_TAB, "Tab"},         {RT_HOST_RETURN, "Return"},
    {RT_HOST_BACKSPACE, "Backspace"}, {RT_HOST_INSERT, "Insert"}, {RT_HOST_DELETE, "Delete"},
    {RT_HOST_HOME, "Home"},        {RT_HOST_END, "End"},         {RT_HOST_PAGEUP, "PageUp"},
    {RT_HOST_PAGEDOWN, "PageDown"}, {RT_HOST_UP, "Up"},          {RT_HOST_DOWN, "Down"},
    {RT_HOST_LEFT, "Left"},        {RT_HOST_RIGHT, "Right"},     {RT_HOST_PRINT, "PrintScreen"},
    {RT_HOST_F1, "F1"},     {RT_HOST_F1 + 1, "F2"}, {RT_HOST_F1 + 2, "F3"}, {RT_HOST_F1 + 3, "F4"},
    {RT_HOST_F1 + 4, "F5"}, {RT_HOST_F1 + 5, "F6"}, {RT_HOST_F1 + 6, "F7"}, {RT_HOST_F1 + 7, "F8"},
};
// clang-format on

void rt_keymap_defaults(RtKeymap *map)
{
    if (map == NULL)
    {
        return;
    }
    for (int i = 0; i < RT_KEYMAP_SLOTS; i++)
    {
        map->alt[i] = RT_KEYMAP_DEFAULT;
    }
}

const RtKeymapSlot *rt_keymap_slots(int *count)
{
    if (count != NULL)
    {
        *count = RT_KEYMAP_SLOTS;
    }
    return k_slots;
}

static int slot_of_host(int host)
{
    for (int i = 0; i < RT_KEYMAP_SLOTS; i++)
    {
        if (k_slots[i].host == host)
        {
            return i;
        }
    }
    return -1;
}

static int slot_of_name(const char *name)
{
    for (int i = 0; i < RT_KEYMAP_SLOTS; i++)
    {
        if (rt_keys_same_name(k_slots[i].name, name))
        {
            return i;
        }
    }
    return -1;
}

int rt_keymap_alt(const RtKeymap *map, int host, bool shift)
{
    const int slot = (!shift && (map != NULL)) ? slot_of_host(host) : -1;
    const int key = (slot >= 0) ? map->alt[slot] : RT_KEYMAP_DEFAULT;

    if (key != RT_KEYMAP_DEFAULT)
    {
        return key;
    }
    const int library = rt_keys_find_alt(host, shift);

    return (library >= 0) ? library : RT_KEYMAP_NONE;
}

int rt_keymap_take(RtKeymap *map, const char *name, const char *value)
{
    if ((map == NULL) || (name == NULL) || (value == NULL))
    {
        return RT_KEYS_E_ARGUMENT;
    }
    const int slot = rt_keys_starts_with(name, "alt.") ? slot_of_name(&name[4]) : -1;

    if (slot < 0)
    {
        return RT_KEYS_E_UNKNOWN;
    }
    if (rt_keys_same_name(value, "none"))
    {
        map->alt[slot] = RT_KEYMAP_NONE;
        return 0;
    }
    const int by_name = rt_keys_find_name(value);
    const int key = (by_name >= 0) ? by_name : rt_keys_find_grid(value);

    if (key < 0)
    {
        return RT_KEYS_E_ARGUMENT;
    }
    map->alt[slot] = key;
    return 0;
}

size_t rt_keymap_line(const RtKeymap *map, int slot, char *out, size_t cap)
{
    if ((out == NULL) || (cap == 0u))
    {
        return 0u;
    }
    out[0] = '\0';
    if ((map == NULL) || (slot < 0) || (slot >= RT_KEYMAP_SLOTS))
    {
        return 0u;
    }
    const RtKeyInfo *info = rt_keys_info(map->alt[slot]);
    int length = 0;

    if (map->alt[slot] == RT_KEYMAP_NONE)
    {
        length = snprintf(out, cap, "alt.%s = none", k_slots[slot].name);
    }
    else if (info != NULL)
    {
        length = snprintf(out, cap, "alt.%s = %s", k_slots[slot].name, info->grid);
    }
    else
    {
        /* the library's key: not written */
    }
    return (length > 0) ? strlen(out) : 0u;
}

/* Add a name to a list of names separated by blanks; a name that does not fit is left out. */
static void add_name(char *out, size_t cap, const char *name)
{
    const size_t used = strlen(out);
    const size_t need = strlen(name) + ((used > 0u) ? 1u : 0u);

    if ((used + need) < cap)
    {
        (void)snprintf(&out[used], cap - used, "%s%s", (used > 0u) ? " " : "", name);
    }
}

size_t rt_keymap_sent_by(const RtKeymap *map, int key, char *out, size_t cap)
{
    char name[32];

    if ((out == NULL) || (cap == 0u))
    {
        return 0u;
    }
    out[0] = '\0';
    for (size_t i = 0u; i < (sizeof k_pc_keys / sizeof k_pc_keys[0]); i++)
    {
        if (rt_keys_find_host(k_pc_keys[i].host) == key)
        {
            add_name(out, cap, k_pc_keys[i].name);
        }
    }
    for (int i = 0; i < RT_KEYMAP_SLOTS; i++)
    {
        if (rt_keymap_alt(map, k_slots[i].host, false) == key)
        {
            (void)snprintf(name, sizeof name, "Alt+%s", k_slots[i].name);
            add_name(out, cap, name);
        }
    }
    for (int i = 0; i < PUSH_KEYS; i++)
    {
        if (rt_keys_find_alt('1' + i, false) == key)
        {
            (void)snprintf(name, sizeof name, "Alt+%d Alt+F%d", i + 1, i + 1);
            add_name(out, cap, name);
        }
    }
    return strlen(out);
}

size_t rt_keymap_title(int key, RtLanguage language, char *out, size_t cap)
{
    const RtKeyInfo *info = rt_keys_info(key);
    RtKeyLabel label = {0};

    if ((out == NULL) || (cap == 0u))
    {
        return 0u;
    }
    if (info == NULL)
    {
        (void)snprintf(out, cap, "-");
        return strlen(out);
    }
    const bool labelled = (rt_keys_label(key, language, &label) == 1) && (label.primary != NULL) &&
                          (strcmp(label.primary, info->name) != 0);

    (void)snprintf(out, cap, "%-4s %s%s%s%s", info->grid, info->name, labelled ? " (" : "",
                   labelled ? label.primary : "", labelled ? ")" : "");
    return strlen(out);
}
