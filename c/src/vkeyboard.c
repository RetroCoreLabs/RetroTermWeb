/*
 * vkeyboard.c - places of the keys on the screen keyboard, and pressing them.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Places: buildKeyLayouts in VirtualKeyboard.ts.
 */
#include "retroterm/rt_vkeyboard.h"

/* Keys with consecutive numbers in a row, STEP units apart. */
typedef struct
{
    char row;
    uint8_t first; /* column number of the first key */
    uint8_t count;
    int16_t x;
    int16_t y;
    int16_t width; /* of each key */
    int16_t height;
    bool compact;
} Run;

typedef struct
{
    char row;
    uint8_t column;
    RtKeyGlyph glyph;
} GlyphRow;

#define STEP 65 /* a key of 60 and the gap of 5 */
#define NAV_X 1074
#define FUNC_X 1314
#define RIGHT_X 975
#define ROWS(table) (sizeof(table) / sizeof((table)[0]))

// clang-format off
static const Run s_runs[] =
{
    {'G', 0,  1,  20,      0,   60,  60,  true},
    {'G', 1,  8,  150,     0,   60,  60,  true},
    {'G', 9,  6,  670,     0,   60,  60,  true},
    {'G', 47, 3,  NAV_X,   0,   60,  60,  true},
    {'G', 51, 4,  FUNC_X,  0,   60,  60,  true},
    {'F', 47, 3,  NAV_X,   60,  60,  60,  true},
    {'F', 51, 4,  FUNC_X,  60,  60,  60,  true},
    {'E', 0,  1,  20,      125, 105, 60,  false},
    {'E', 1,  12, 130,     125, 60,  60,  false},
    {'E', 13, 1,  910,     125, 60,  60,  true},
    {'E', 14, 1,  RIGHT_X, 125, 60,  60,  true},
    {'E', 47, 3,  NAV_X,   125, 60,  60,  true},
    {'E', 51, 4,  FUNC_X,  125, 60,  60,  true},
    {'D', 99, 1,  20,      190, 60,  60,  true},
    {'D', 0,  13, 85,      190, 60,  60,  false},
    {'D', 13, 1,  RIGHT_X, 190, 60,  60,  true},
    {'D', 47, 3,  NAV_X,   190, 60,  60,  true},
    {'D', 51, 4,  FUNC_X,  190, 60,  60,  false},
    {'C', 99, 1,  20,      255, 60,  60,  true},
    {'C', 0,  1,  85,      255, 105, 60,  false},
    {'C', 1,  12, 195,     255, 60,  60,  false},
    {'C', 13, 1,  RIGHT_X, 255, 60,  125, true},
    {'C', 47, 3,  NAV_X,   255, 60,  60,  true},
    {'C', 51, 4,  FUNC_X,  255, 60,  60,  false},
    {'B', 99, 1,  20,      320, 128, 60,  false},
    {'B', 0,  11, 153,     320, 60,  60,  false},
    {'B', 11, 1,  868,     320, 102, 60,  false},
    {'B', 47, 3,  NAV_X,   320, 60,  60,  true},
    {'B', 51, 3,  FUNC_X,  320, 60,  60,  false},
    {'B', 54, 1,  1509,    320, 60,  125, false},
    {'A', 5,  1,  215,     385, 300, 60,  false},
    {'A', 47, 3,  NAV_X,   385, 60,  60,  true},
    {'A', 51, 1,  FUNC_X,  385, 125, 60,  false},
    {'A', 53, 1,  1444,    385, 60,  60,  false},
};

static const GlyphRow s_glyphs[] =
{
    {'C', 48, RT_GLYPH_UP},          {'A', 48, RT_GLYPH_DOWN},
    {'B', 47, RT_GLYPH_LEFT},        {'B', 49, RT_GLYPH_RIGHT},
    {'C', 47, RT_GLYPH_DOUBLE_LEFT}, {'C', 49, RT_GLYPH_DOUBLE_RIGHT},
    {'A', 47, RT_GLYPH_TAB_LEFT},    {'A', 49, RT_GLYPH_TAB_RIGHT},
    {'C', 13, RT_GLYPH_RETURN},      {'E', 13, RT_GLYPH_NEW_PARAGRAPH},
};
// clang-format on

static int find_key(char row, int column)
{
    for (int i = 0; i < rt_keys_count(); i++)
    {
        const RtKeyInfo *info = rt_keys_info(i);
        if (info->row == row && info->column == column)
        {
            return i;
        }
    }
    return RT_KEYS_E_UNKNOWN;
}

static RtKeyGlyph find_glyph(char row, int column)
{
    for (size_t i = 0; i < ROWS(s_glyphs); i++)
    {
        if (s_glyphs[i].row == row && s_glyphs[i].column == column)
        {
            return s_glyphs[i].glyph;
        }
    }
    return RT_GLYPH_NONE;
}

int rt_vkeyboard_count(void)
{
    int count = 0;
    for (size_t i = 0; i < ROWS(s_runs); i++)
    {
        count += s_runs[i].count;
    }
    return count;
}

int rt_vkeyboard_key(int index, RtVKey *vkey)
{
    if (index < 0 || vkey == NULL)
    {
        return RT_KEYS_E_ARGUMENT;
    }
    for (size_t i = 0; i < ROWS(s_runs); i++)
    {
        const Run *run = &s_runs[i];
        if (index < run->count)
        {
            const int column = run->first + index;
            vkey->key = find_key(run->row, column);
            vkey->x = run->x + (index * STEP);
            vkey->y = run->y;
            vkey->width = run->width;
            vkey->height = run->height;
            vkey->glyph = find_glyph(run->row, column);
            vkey->compact = run->compact;
            return 1;
        }
        index -= run->count;
    }
    return RT_KEYS_E_ARGUMENT;
}

void rt_vkeyboard_size(bool compact, int *width, int *height)
{
    RtVKey vkey;
    int right = 0;
    int bottom = 0;
    for (int i = 0; rt_vkeyboard_key(i, &vkey) > 0; i++)
    {
        if (compact && !vkey.compact)
        {
            continue;
        }
        right = vkey.x + vkey.width > right ? vkey.x + vkey.width : right;
        bottom = vkey.y + vkey.height > bottom ? vkey.y + vkey.height : bottom;
    }
    *width = right + 10;
    *height = bottom + 10;
}

int rt_vkeyboard_at(int x, int y, bool compact)
{
    RtVKey vkey;
    for (int i = 0; rt_vkeyboard_key(i, &vkey) > 0; i++)
    {
        if ((vkey.compact || !compact) && x >= vkey.x && x < vkey.x + vkey.width && y >= vkey.y &&
            y < vkey.y + vkey.height)
        {
            return i;
        }
    }
    return RT_KEYS_E_UNKNOWN;
}

unsigned rt_vkeyboard_mods(const RtVKeyboard *keyboard)
{
    return (keyboard->shift ? (unsigned)RT_MOD_SHIFT : 0u) |
           (keyboard->ctrl ? (unsigned)RT_MOD_CTRL : 0u) |
           (keyboard->caps ? (unsigned)RT_MOD_CAPS : 0u) |
           (keyboard->lock ? (unsigned)RT_MOD_LOCK : 0u);
}

/* The state that SHIFT, CTRL, CAPS or LOCK changes; NULL for other keys. */
static bool *state_of(RtVKeyboard *keyboard, int key)
{
    switch (rt_keys_local(key, 0u))
    {
    case RT_LOCAL_SHIFT:
        return &keyboard->shift;
    case RT_LOCAL_CTRL:
        return &keyboard->ctrl;
    case RT_LOCAL_CAPS:
        return &keyboard->caps;
    case RT_LOCAL_LOCK:
        return &keyboard->lock;
    default:
        return NULL;
    }
}

int rt_vkeyboard_press(RtVKeyboard *keyboard, int index, unsigned mods, const RtKeyModes *modes,
                       uint8_t *out, size_t cap)
{
    RtVKey vkey;
    if (keyboard == NULL || modes == NULL || out == NULL || rt_vkeyboard_key(index, &vkey) < 0)
    {
        return RT_KEYS_E_ARGUMENT;
    }
    bool *state = state_of(keyboard, vkey.key);
    if (state != NULL)
    {
        *state = !*state;
        return RT_KEYS_E_LOCAL;
    }
    RtKeyModes own = *modes;
    own.language = keyboard->language;
    mods |= rt_vkeyboard_mods(keyboard);
    keyboard->shift = false;
    keyboard->ctrl = false;
    return rt_keys_tdv_press(vkey.key, mods, &own, out, cap);
}

bool rt_vkeyboard_has_lamp(int index)
{
    RtVKey vkey;
    return rt_vkeyboard_key(index, &vkey) > 0 &&
           (rt_keys_info(vkey.key)->flags & RT_KEY_LOCK) != 0u;
}

bool rt_vkeyboard_is_on(const RtVKeyboard *keyboard, int index)
{
    RtVKey vkey;
    if (keyboard == NULL || rt_vkeyboard_key(index, &vkey) < 0)
    {
        return false;
    }
    switch (rt_keys_local(vkey.key, 0u))
    {
    case RT_LOCAL_SHIFT:
        return keyboard->shift;
    case RT_LOCAL_CTRL:
        return keyboard->ctrl;
    case RT_LOCAL_CAPS:
        return keyboard->caps;
    case RT_LOCAL_LOCK:
        return keyboard->lock;
    default:
        return false;
    }
}
