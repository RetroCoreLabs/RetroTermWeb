/*
 * keys_tdv.c - bytes of the TDV 2200 keys.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "keys_internal.h"

#include <string.h>

/* Keys with a local effect when CTRL is held, 2200/9 8. */
typedef struct
{
    const char *grid;
    RtKeyLocal local;
} LocalRow;

// clang-format off
static const LocalRow s_ctrl_local[] =
{
    {"G51", RT_LOCAL_STOP_PRINT}, {"G52", RT_LOCAL_START_PRINT}, {"G53", RT_LOCAL_MENU},
    {"G54", RT_LOCAL_BREAK},      {"F54", RT_LOCAL_CLEAR},
};
// clang-format on

RtKeyLocal rt_keys_local(int key, unsigned mods)
{
    const RtKeyInfo *info = rt_keys_info(key);
    if (info == NULL)
    {
        return RT_LOCAL_NONE;
    }
    if ((info->flags & RT_KEY_MODIFIER) != 0u)
    {
        return info->row == 'D' ? RT_LOCAL_CTRL : RT_LOCAL_SHIFT;
    }
    if ((info->flags & RT_KEY_LOCK) != 0u)
    {
        return info->row == 'E' ? RT_LOCAL_CAPS : RT_LOCAL_LOCK;
    }
    if (strcmp(info->grid, "G14") == 0)
    {
        return RT_LOCAL_ONLINE;
    }
    if ((mods & RT_MOD_CTRL) == 0u)
    {
        return RT_LOCAL_NONE;
    }
    for (size_t i = 0; i < sizeof s_ctrl_local / sizeof s_ctrl_local[0]; i++)
    {
        if (strcmp(info->grid, s_ctrl_local[i].grid) == 0)
        {
            return s_ctrl_local[i].local;
        }
    }
    return RT_LOCAL_NONE;
}

int rt_keys_push_number(int key, unsigned mods)
{
    const RtKeyInfo *info = rt_keys_info(key);
    if (info == NULL || (info->flags & RT_KEY_PUSH) == 0u)
    {
        return RT_KEYS_E_UNKNOWN;
    }
    return info->column + ((mods & RT_MOD_SHIFT) != 0u ? 8 : 0);
}

/* The code of a function key; NULL when it has none. */
static const char *function_code(const RtKeyDef *def, unsigned mods, const RtKeyModes *modes)
{
    if (!modes->extended)
    {
        return def->simple != NULL || (def->info.flags & RT_KEY_FIXED) == 0u ? def->simple
                                                                              : def->ext_normal;
    }
    if (modes->app_keypad && def->pad_function != NULL)
    {
        return def->pad_function;
    }
    if ((def->info.flags & RT_KEY_FIXED) != 0u)
    {
        return def->ext_normal;
    }
    if ((mods & RT_MOD_CTRL) != 0u && def->ext_ctrl != NULL)
    {
        return def->ext_ctrl;
    }
    if ((mods & RT_MOD_SHIFT) != 0u && def->ext_shift != NULL)
    {
        return def->ext_shift;
    }
    return def->ext_normal;
}

int rt_keys_tdv_code(int key, unsigned mods, const RtKeyModes *modes, uint8_t *out, size_t cap)
{
    if (modes == NULL || out == NULL)
    {
        return RT_KEYS_E_ARGUMENT;
    }
    if (rt_keys_info(key) == NULL)
    {
        return RT_KEYS_E_UNKNOWN;
    }
    const RtKeyDef *def = &rt_key_defs[key];
    const unsigned flags = def->info.flags;
    const bool pad_function = modes->extended && modes->app_keypad && def->pad_function != NULL;

    if (rt_keys_local(key, mods) != RT_LOCAL_NONE)
    {
        return RT_KEYS_E_LOCAL;
    }
    if ((flags & RT_KEY_TYPEWRITER) != 0u || ((flags & RT_KEY_PAD) != 0u && !pad_function))
    {
        return RT_KEYS_E_TEXT;
    }
    /* 2200/9 4.5 and 9.3: LOCK disables the function keys, also those of the numeric pad. */
    if ((mods & RT_MOD_LOCK) != 0u && ((flags & RT_KEY_FIXED) == 0u || pad_function))
    {
        return RT_KEYS_E_LOCKED;
    }
    if ((flags & RT_KEY_PUSH) != 0u)
    {
        return RT_KEYS_E_PUSH;
    }
    return rt_keys_put(function_code(def, mods, modes), out, cap);
}

/* The one character of a label; 0 when the label is not exactly one character. Labels that stand
 * for a typed character are ASCII or two byte UTF-8. */
static uint32_t label_char(const char *text)
{
    if (text == NULL || text[0] == '\0')
    {
        return 0u;
    }
    const uint8_t first = (uint8_t)text[0];
    if (first < 0x80u)
    {
        return text[1] == '\0' ? first : 0u;
    }
    if ((first & 0xE0u) == 0xC0u && text[1] != '\0' && text[2] == '\0')
    {
        return ((uint32_t)(first & 0x1Fu) << 6u) | ((uint8_t)text[1] & 0x3Fu);
    }
    return 0u;
}

/* A letter key has the capital as primary label and the small letter as shifted label. */
static bool is_letter(uint32_t primary, uint32_t shifted)
{
    return shifted == primary + 0x20u &&
           ((primary >= 'A' && primary <= 'Z') || (primary >= 0xC0u && primary <= 0xDEu));
}

int rt_keys_tdv_press(int key, unsigned mods, const RtKeyModes *modes, uint8_t *out, size_t cap)
{
    const int length = rt_keys_tdv_code(key, mods, modes, out, cap);
    RtKeyLabel label;

    if (length != RT_KEYS_E_TEXT)
    {
        return length;
    }
    if (rt_keys_label(key, modes->language, &label) < 0)
    {
        return RT_KEYS_E_ARGUMENT;
    }
    const char *text = rt_key_defs[key].text;
    const uint32_t primary = label_char(text != NULL ? text : label.primary);
    const uint32_t shifted = label_char(label.shifted);
    /* 2200/9 4.1: LOCK locks the keyboard in upper case, CAPS the alphabetic keys only. */
    bool shift = (mods & (RT_MOD_SHIFT | RT_MOD_LOCK)) != 0u;
    uint32_t typed;

    if (is_letter(primary, shifted))
    {
        /* CAPS and SHIFT together give the small letter, as in TS. */
        if ((mods & RT_MOD_CAPS) != 0u && (mods & RT_MOD_LOCK) == 0u)
        {
            shift = !shift;
        }
        typed = shift ? primary : shifted;
    }
    else
    {
        typed = (shift && shifted != 0u) ? shifted : primary;
    }
    if (typed == 0u)
    {
        return RT_KEYS_E_NO_CODE;
    }
    return rt_keys_char(typed, mods, modes->language, out, cap);
}

int rt_keys_tdv_host(int host, unsigned mods, const RtKeyModes *modes, uint8_t *out, size_t cap)
{
    if (modes == NULL || out == NULL)
    {
        return RT_KEYS_E_ARGUMENT;
    }
    int key;
    if ((mods & RT_MOD_ALT) != 0u)
    {
        key = rt_keys_find_alt(host, (mods & RT_MOD_SHIFT) != 0u);
        mods &= ~(unsigned)RT_MOD_CTRL;
    }
    else
    {
        key = rt_keys_find_host(host);
    }
    if (key < 0)
    {
        /* A PC has a Backspace key, a TDV 2200 has not; it sends BS, as in TS. */
        return host == RT_HOST_BACKSPACE ? rt_keys_put("\b", out, cap) : RT_KEYS_E_UNKNOWN;
    }
    return rt_keys_tdv_code(key, mods, modes, out, cap);
}
