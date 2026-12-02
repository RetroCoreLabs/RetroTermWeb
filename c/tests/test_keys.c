/*
 * test_keys.c - the keyboards against the answers of the TypeScript code and against the manuals.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Every answer of the TypeScript code is compared. Where the C code answers differently on
 * purpose, the exact C answer is written here with its source; nothing is skipped.
 */
#include "keys_expected.h"
#include "retroterm/rt_vkeyboard.h"

#include <stdio.h>
#include <string.h>

#define ROWS(table) ((int)(sizeof(table) / sizeof((table)[0])))

static int g_checks;
static int g_failures;

/* What a call is expected to give: bytes in hex, or an error when code is NULL. */
typedef struct
{
    const char *code;
    int error;
} Want;

static Want want_code(const char *code)
{
    const Want want = {code, 0};
    return want;
}

static Want want_error(int error)
{
    const Want want = {NULL, error};
    return want;
}

static void check(bool ok, const char *what, const char *detail, int a, int b)
{
    g_checks++;
    if (!ok)
    {
        g_failures++;
        printf("FAIL %s %s (%d, %d)\n", what, detail, a, b);
    }
}

static void to_hex(const uint8_t *data, int length, char *text)
{
    text[0] = '\0';
    for (int i = 0; i < length; i++)
    {
        (void)snprintf(text + ((size_t)i * 2u), 3u, "%02x", data[i]); /* text holds 2 * 8 + 1 */
    }
}

/* Check one answer and tell if it is the same as the TypeScript one. */
static bool check_answer(int length, const uint8_t *out, Want want, const char *ts,
                         const char *what, const char *detail, int a, int b)
{
    char text[(2 * RT_KEYS_MAX) + 1];
    const bool is_code = length > 0 && length <= RT_KEYS_MAX;

    to_hex(out, is_code ? length : 0, text);
    if (want.code != NULL)
    {
        check(is_code && strcmp(text, want.code) == 0, what, detail, a, b);
    }
    else
    {
        check(length == want.error, what, detail, a, b);
    }
    return is_code ? (ts != NULL && strcmp(ts, text) == 0) : ts == NULL;
}

static const GridCase *grid_case(const char *grid)
{
    for (int i = 0; i < ROWS(s_grid_cases); i++)
    {
        if (strcmp(s_grid_cases[i].grid, grid) == 0)
        {
            return &s_grid_cases[i];
        }
    }
    return NULL;
}

static bool is_one_of(const char *grid, const char *const *list, int count)
{
    for (int i = 0; i < count; i++)
    {
        if (strcmp(grid, list[i]) == 0)
        {
            return true;
        }
    }
    return false;
}

/* 2200/9 8: these keys with CTRL act in the terminal. */
static bool is_ctrl_local(const char *grid)
{
    static const char *const keys[] = {"G51", "G52", "G53", "G54", "F54"};
    return is_one_of(grid, keys, ROWS(keys));
}

/* Codes that differ from the TypeScript registry, with Extended Control Mode off.
 * 2200/9 7.2; B48: 2215 6.3.1 and 2200/9 9.1. */
static const char *simple_code(const char *grid)
{
    static const NameCase codes[] = {{"G47", "04"}, {"G48", "10"}, {"G49", "19"}, {"G51", "16"},
                                     {"E47", "1a"}, {"E48", "12"}, {"E49", "13"}, {"B48", "1d"}};
    for (int i = 0; i < ROWS(codes); i++)
    {
        if (strcmp(codes[i].name, grid) == 0)
        {
            return codes[i].grid;
        }
    }
    return NULL;
}

/* bits: 1 shift, 2 ctrl, 4 pad function, 8 extended. */
static Want want_grid(const GridCase *row, int bits)
{
    const bool extended = (bits & 8) != 0;
    const bool white = row->color == 0;

    if ((row->flags & 3) != 0 || strcmp(row->grid, "G14") == 0 ||
        ((bits & 2) != 0 && is_ctrl_local(row->grid)))
    {
        return want_error(RT_KEYS_E_LOCAL);
    }
    if (!extended && simple_code(row->grid) != NULL)
    {
        return want_code(simple_code(row->grid));
    }
    if (strcmp(row->grid, "B54") == 0 && (bits & 12) == 12)
    {
        return want_code("1b5b38315f"); /* 2200/9 9.2 */
    }
    if (row->codes[bits] != NULL)
    {
        return want_code(row->codes[bits]);
    }
    if ((row->flags & 4) != 0)
    {
        return want_error(RT_KEYS_E_PUSH);
    }
    return want_error(white ? RT_KEYS_E_TEXT : RT_KEYS_E_NOTHING);
}

static RtKeyModes modes_of(bool extended, bool pad, int language)
{
    const RtKeyModes modes = {
        .extended = extended, .app_keypad = pad, .language = (RtLanguage)language};
    return modes;
}

static void test_grid(void)
{
    int differ = 0;
    uint8_t out[RT_KEYS_MAX];

    check(rt_keys_count() == ROWS(s_grid_cases), "grid", "count", rt_keys_count(), 0);
    for (int i = 0; i < ROWS(s_grid_cases); i++)
    {
        const GridCase *row = &s_grid_cases[i];
        const int key = rt_keys_find_grid(row->grid);
        const RtKeyInfo *info = rt_keys_info(key);
        check(info != NULL, "grid", row->grid, key, 0);
        if (info == NULL)
        {
            continue;
        }
        const bool g11 = strcmp(row->grid, "G11") == 0;
        check(strcmp(info->name, g11 ? "AVSN" : row->name) == 0, "grid name", row->grid, 0, 0);
        check((int)info->color == row->color, "grid color", row->grid, 0, 0);
        check((info->flags & 31) == row->flags, "grid flags", row->grid, 0, 0);
        for (int bits = 0; bits < 16; bits++)
        {
            const RtKeyModes modes = modes_of((bits & 8) != 0, (bits & 4) != 0, 0);
            const int length =
                rt_keys_tdv_code(key, (unsigned)bits & 3u, &modes, out, sizeof out);
            if (!check_answer(length, out, want_grid(row, bits), row->codes[bits], "grid",
                              row->grid, bits, length))
            {
                differ++;
            }
        }
    }
    /* Mode off: 8 keys of simple_code x 8 = 64, less 4 of G51 with CTRL, which give no bytes in
     * either. Mode on: 5 local keys with CTRL x 4 = 20. Pad in Function mode: B54 x 4. */
    printf("grid: %d keys, %d answers differ from TypeScript\n", ROWS(s_grid_cases), differ);
    check(differ == 84, "grid", "number of differences", differ, 84);
}

static const char *alt_target(int vk, bool shift)
{
    for (int i = 0; i < ROWS(s_alt_cases); i++)
    {
        if (s_alt_cases[i].vk == vk)
        {
            return shift ? s_alt_cases[i].shifted : s_alt_cases[i].plain;
        }
    }
    return NULL;
}

static Want want_tdv_host(int vk, int mods, int modes)
{
    const bool alt = (mods & 4) != 0;
    const char *grid = alt ? alt_target(vk, (mods & 1) != 0) : s_vk_grid[vk];

    if (vk == 32 && !alt)
    {
        return want_error(RT_KEYS_E_TEXT); /* the space bar; TS takes D54 */
    }
    if (vk == 226 && !alt)
    {
        return want_error(RT_KEYS_E_TEXT); /* B0; TS has no key for it */
    }
    if (vk == 191 && !alt)
    {
        return want_error(RT_KEYS_E_UNKNOWN); /* TS takes B9 for the key with slash */
    }
    if (grid == NULL)
    {
        return vk == 8 ? want_code("08") : want_error(RT_KEYS_E_UNKNOWN);
    }
    return want_grid(grid_case(grid), (mods & 1) | (alt ? 0 : (mods & 2)) |
                                          ((modes & 2) != 0 ? 4 : 0) |
                                          ((modes & 1) != 0 ? 8 : 0));
}

static void test_tdv_host(void)
{
    int next = 0;
    int cases = 0;
    int differ_alt = 0;
    int differ = 0;
    uint8_t out[RT_KEYS_MAX];

    for (int n = 0; n < 256 * 64; n++)
    {
        const int vk = n / 64;
        const int mods = (n / 4) % 16;
        const int bits = n % 4;
        const HostCase *row = &s_tdv_cases[next < ROWS(s_tdv_cases) ? next : 0];
        const char *ts = NULL;
        if (row->vk == vk && row->mods == mods && row->modes == bits)
        {
            ts = row->code;
            next++;
        }
        const RtKeyModes modes = modes_of((bits & 1) != 0, (bits & 2) != 0, 0);
        const int length = rt_keys_tdv_host(vk, (unsigned)mods, &modes, out, sizeof out);
        const Want want = want_tdv_host(vk, mods, bits);
        if (!check_answer(length, out, want, ts, "tdv host", "", vk, (mods * 4) + bits))
        {
            /* With ALT the TypeScript mapper sends the extended code in both modes. */
            *(((mods & 4) != 0 && (bits & 1) == 0) ? &differ_alt : &differ) += 1;
        }
        cases++;
    }
    check(next == ROWS(s_tdv_cases), "tdv host", "all TypeScript answers used", next, 0);
    printf("tdv host: %d cases, %d TypeScript answers, differences %d + %d with ALT\n", cases,
           next, differ, differ_alt);
    /* VK 46 mode off 16; VK 44, 35 and 115 with CTRL, mode on, 8 each; VK 32 pad in Function mode
     * 8; VK 36 mode off with a modifier 14. With ALT, mode off: 21 keys x 8. */
    check(differ == 62, "tdv host", "number of differences", differ, 62);
    check(differ_alt == 168, "tdv host", "number of differences with ALT", differ_alt, 168);
}

static void test_vt_host(void)
{
    int next = 0;
    int differ = 0;
    uint8_t out[RT_KEYS_MAX];

    for (int n = 0; n < 256 * 32; n++)
    {
        const int vk = n / 32;
        const int mods = (n / 2) % 16;
        const HostCase *row = &s_vt_cases[next < ROWS(s_vt_cases) ? next : 0];
        const RtKeyModes modes = {.app_cursor = (n % 2) != 0, .language = RT_LANG_USASCII};
        const char *ts = NULL;
        if (row->vk == vk && row->mods == mods && row->modes == n % 2)
        {
            ts = row->code;
            next++;
        }
        const int length = rt_keys_vt100_host(vk, (unsigned)mods, &modes, out, sizeof out);
        Want want = ts != NULL ? want_code(ts) : want_error(length);
        if (vk == RT_HOST_LINEFEED)
        {
            want = want_code("0a"); /* LINE FEED is a key of the VT100; not in TS */
        }
        check(ts != NULL || vk == RT_HOST_LINEFEED || length == RT_KEYS_E_UNKNOWN ||
                  length == RT_KEYS_E_TEXT,
              "vt host", "error", vk, length);
        differ += check_answer(length, out, want, ts, "vt host", "", vk, mods) ? 0 : 1;
    }
    check(next == ROWS(s_vt_cases), "vt host", "all TypeScript answers used", next, 0);
    printf("vt100 host: %d cases, %d TypeScript answers, %d differ\n", 256 * 32, next, differ);
    check(differ == 32, "vt host", "number of differences", differ, 32);
}

static void test_lookups(void)
{
    /* Host codes of the B row and of D54: KB 2026-09-27, the PC key with the same label. */
    static const struct
    {
        int vk;
        const char *grid;
    } moved[] = {{32, "A5"},  {90, "B1"},  {88, "B2"},  {67, "B3"},   {86, "B4"},  {66, "B5"},
                 {78, "B6"},  {77, "B7"},  {188, "B8"}, {190, "B9"},  {191, NULL}, {226, "B0"}};

    for (int vk = 0; vk < 256; vk++)
    {
        const char *grid = s_vk_grid[vk];
        for (int i = 0; i < ROWS(moved); i++)
        {
            grid = moved[i].vk == vk ? moved[i].grid : grid;
        }
        const RtKeyInfo *info = rt_keys_info(rt_keys_find_host(vk));
        check(grid == NULL ? info == NULL : info != NULL && strcmp(info->grid, grid) == 0,
              "find host", "", vk, 0);
    }
    for (int i = 0; i < ROWS(s_name_cases); i++)
    {
        const RtKeyInfo *info = rt_keys_info(rt_keys_find_name(s_name_cases[i].name));
        check(info != NULL && strcmp(info->grid, s_name_cases[i].grid) == 0, "find name",
              s_name_cases[i].name, 0, 0);
    }
    for (int vk = 0; vk < 512; vk++)
    {
        const char *grid = alt_target(vk / 2, (vk & 1) != 0);
        const RtKeyInfo *info = rt_keys_info(rt_keys_find_alt(vk / 2, (vk & 1) != 0));
        check(grid == NULL ? info == NULL : info != NULL && strcmp(info->grid, grid) == 0,
              "find alt", "", vk / 2, vk & 1);
    }
    for (int i = 0; i < RT_LANG_COUNT; i++)
    {
        check(strcmp(rt_keys_language_code((RtLanguage)i), s_language_codes[i]) == 0, "language",
              s_language_codes[i], i, 0);
    }
    check(ROWS(s_language_codes) == RT_LANG_COUNT, "language", "count", 0, 0);
    check(rt_keys_language_code(RT_LANG_COUNT) == NULL, "language", "past the end", 0, 0);
}

static bool same_text(const char *a, const char *b)
{
    return (a == NULL || b == NULL) ? a == b : strcmp(a, b) == 0;
}

static void test_labels(void)
{
    int cases = 0;
    for (int i = 0; i < ROWS(s_label_cases); i++)
    {
        const LabelCase *row = &s_label_cases[i];
        const bool more = i + 1 < ROWS(s_label_cases) && s_label_cases[i + 1].language != 0;
        const int end = more ? s_label_cases[i + 1].language : RT_LANG_COUNT;
        for (int language = row->language; language < end; language++)
        {
            RtKeyLabel want = row->label;
            RtKeyLabel label = {NULL, NULL, NULL};
            if (strcmp(row->grid, "G11") == 0 && same_text(want.primary, "AVSH") &&
                (language <= RT_LANG_SWEDISH || language == RT_LANG_SDS))
            {
                want.primary = "AVSN"; /* 2200/9 4.2 */
            }
            if (strcmp(row->grid, "B0") == 0 && language == RT_LANG_NORWEGIAN)
            {
                want.primary = "<"; /* KB, row B */
                want.shifted = ">";
            }
            const int key = rt_keys_find_grid(row->grid);
            check(rt_keys_label(key, (RtLanguage)language, &label) == 1 &&
                      same_text(label.primary, want.primary) &&
                      same_text(label.shifted, want.shifted) &&
                      same_text(label.alternative, want.alternative),
                  "label", row->grid, language, 0);
            cases++;
        }
    }
    printf("labels: %d\n", cases);
    check(cases == ROWS(s_grid_cases) * RT_LANG_COUNT, "label", "count", cases, 0);
}

/* Codes outside the TypeScript remapping. 2215 9.1.4 (German), 2200/9 4.6 (French, FAO) and
 * 4.2 (Swedish E4). */
static int added_code(int language, uint32_t codepoint)
{
    return (language == RT_LANG_GERMAN && codepoint == 0xDFu)    ? 0x7E
           : (language == RT_LANG_FRENCH && codepoint == 0xA3u)  ? 0x23
           : (language == RT_LANG_SWEDISH && codepoint == 0xA4u) ? 0x24
           : (language == RT_LANG_FAO && codepoint == 0xA7u)     ? 0x24
                                                                  : -1;
}

/* Code of a character outside ASCII; -1 when the national set is not known to have it. */
static int national_code(int language, uint32_t codepoint)
{
    for (int i = 0; i < ROWS(s_char_cases); i++)
    {
        if (s_char_cases[i].language == language && s_char_cases[i].codepoint == codepoint)
        {
            return s_char_cases[i].code;
        }
    }
    return added_code(language, codepoint);
}

static void test_chars(void)
{
    uint8_t out[1];
    for (int language = 0; language < RT_LANG_COUNT; language++)
    {
        for (uint32_t codepoint = 0u; codepoint < 0x180u; codepoint++)
        {
            const int want =
                codepoint < 0x80u ? (int)codepoint : national_code(language, codepoint);
            const int length =
                rt_keys_char(codepoint, 0u, (RtLanguage)language, out, sizeof out);
            check(want < 0 ? length == RT_KEYS_E_NO_CODE : length == 1 && out[0] == want, "char",
                  "", language, (int)codepoint);
        }
    }
}

/* 2215 6.2.1. */
static int control_of(int code)
{
    return code == 0x20 ? 0 : (code >= 0x40 && code < 0x7F) ? code & 0x1F : -1;
}

static int hex_value(const char *text)
{
    unsigned value = 0u;
    return sscanf(text, "%x", &value) == 1 ? (int)value : -1;
}

/* The 7-bit code of what the TypeScript keyboard types without CTRL; -1 for none. */
static int typed_code(const PressCase *row, int language, int bits)
{
    const char *text = row->codes[bits & ~2];
    if (strcmp(row->grid, "D54") == 0)
    {
        return 0x20; /* KB, row D; TS sends its label */
    }
    if (strcmp(row->grid, "B0") == 0 && language == RT_LANG_NORWEGIAN)
    {
        return (bits & 1) != 0 ? '>' : '<'; /* KB, row B */
    }
    if (text == NULL)
    {
        return -1;
    }
    const int value = hex_value(text);
    if (strlen(text) == 4u)
    {
        return national_code(language, (uint32_t)(((value >> 8) & 0x1F) << 6 | (value & 0x3F)));
    }
    return strlen(text) == 2u ? value : -1;
}

static Want want_press(const PressCase *row, int language, int bits, char *text)
{
    const GridCase *grid = grid_case(row->grid);
    const bool text_key = grid->color == 0 && (grid->flags & ~16) == 0;

    if (!text_key)
    {
        return want_grid(grid, 8 | (bits & 3));
    }
    int code = typed_code(row, language, bits);
    if (code < 0)
    {
        return want_error(RT_KEYS_E_NO_CODE);
    }
    if ((bits & 2) != 0)
    {
        code = control_of(code);
        if (code < 0)
        {
            return want_error(RT_KEYS_E_NOTHING);
        }
    }
    (void)snprintf(text, 3u, "%02x", (unsigned)code);
    return want_code(text);
}

static int vkey_index(const char *grid)
{
    RtVKey vkey;
    for (int i = 0; rt_vkeyboard_key(i, &vkey) > 0; i++)
    {
        if (strcmp(rt_keys_info(vkey.key)->grid, grid) == 0)
        {
            return i;
        }
    }
    return -1;
}

static void press_row(const PressCase *row, int language, int *differ)
{
    const RtKeyModes modes = modes_of(true, false, 0);
    uint8_t out[RT_KEYS_MAX];
    char text[8];

    for (int bits = 0; bits < 8; bits++)
    {
        RtVKeyboard keyboard = {.language = (RtLanguage)language,
                                .shift = (bits & 1) != 0,
                                .ctrl = (bits & 2) != 0,
                                .caps = (bits & 4) != 0};
        const int length = rt_vkeyboard_press(&keyboard, vkey_index(row->grid), 0u, &modes, out,
                                              sizeof out);
        const Want want = want_press(row, language, bits, text);
        *differ += check_answer(length, out, want, row->codes[bits], "press", row->grid,
                                language, bits)
                       ? 0
                       : 1;
        check(!keyboard.shift && !keyboard.ctrl && keyboard.caps == ((bits & 4) != 0), "press",
              "state after", language, bits);
    }
}

static void test_presses(void)
{
    int cases = 0;
    int differ = 0;
    for (int i = 0; i < ROWS(s_press_cases); i++)
    {
        const PressCase *row = &s_press_cases[i];
        const bool more = i + 1 < ROWS(s_press_cases) && s_press_cases[i + 1].language != 0;
        const int end = more ? s_press_cases[i + 1].language : RT_LANG_COUNT;
        for (int language = row->language; language < end; language++)
        {
            press_row(row, language, &differ);
            cases += 8;
        }
    }
    printf("virtual keyboard: %d presses, %d differ from TypeScript\n", cases, differ);
    /* Local keys with CTRL 5 x 4 x 12 = 240; D54 8 x 12 = 96; CTRL and space 4 x 12 = 48; B0 no 4;
     * CTRL and ` 22; CTRL and { | } ~ 20; CTRL and a national letter 72; national characters,
     * which TypeScript sends as Unicode, 116. */
    check(differ == 618, "press", "number of differences", differ, 618);
}

static void test_layout(void)
{
    RtVKey a;
    RtVKey b;
    int width;
    int height;

    check(rt_vkeyboard_count() == ROWS(s_rect_cases), "layout", "count", 0, 0);
    for (int i = 0; i < ROWS(s_rect_cases); i++)
    {
        const RectCase *row = &s_rect_cases[i];
        const int index = vkey_index(row->grid);
        check(rt_vkeyboard_key(index, &a) == 1 && a.x == row->x && a.y == row->y &&
                  a.width == row->width && a.height == row->height && a.compact == row->compact,
              "layout", row->grid, a.x, a.y);
        check(rt_vkeyboard_at(a.x, a.y, false) == index &&
                  rt_vkeyboard_at(a.x + a.width - 1, a.y + a.height - 1, false) == index &&
                  rt_vkeyboard_at(a.x, a.y, true) == (a.compact ? index : RT_KEYS_E_UNKNOWN),
              "at", row->grid, 0, 0);
        for (int j = 0; j < index; j++)
        {
            (void)rt_vkeyboard_key(j, &b); /* j is below the count */
            check(a.x >= b.x + b.width || b.x >= a.x + a.width || a.y >= b.y + b.height ||
                      b.y >= a.y + a.height,
                  "overlap", row->grid, index, j);
        }
    }
    rt_vkeyboard_size(false, &width, &height);
    check(width == s_full_size[0] && height == s_full_size[1], "size", "full", width, height);
    rt_vkeyboard_size(true, &width, &height);
    check(width == s_compact_size[0] && height == s_compact_size[1], "size", "compact", width,
          height);
    check(rt_vkeyboard_at(1065, 5, false) == RT_KEYS_E_UNKNOWN, "at", "gap", 0, 0);
}

/* By hand: TDV 2200 keys. Mode: 'e' extended, 'o' off, 'p' extended with pad function. */
typedef struct
{
    const char *grid;
    unsigned mods;
    char mode;
    const char *code;
} HandCase;

// clang-format off
static const HandCase s_hand[] =
{
    /* 2200/9 9.1 */
    {"G0", 0, 'e', "1b"},           {"G0", RT_MOD_SHIFT, 'e', "1b"},
    {"G9", 0, 'e', "1b5b30305f"},   {"G9", RT_MOD_SHIFT, 'e', "1b5b30315f"},
    {"G47", 0, 'e', "1b5b31305f"},  {"G49", RT_MOD_SHIFT, 'e', "1b5b31355f"},
    {"G53", 0, 'e', "1b5b34365f"},  {"G53", RT_MOD_SHIFT, 'e', "1b5b34375f"},
    {"G54", 0, 'e', "1b5b34385f"},  {"F54", RT_MOD_SHIFT, 'e', "1b5b35395f"},
    {"F52", RT_MOD_CTRL, 'e', "1b5b35345f"}, {"F53", RT_MOD_CTRL, 'e', "1b5b35375f"},
    {"E14", 0, 'e', "7f"},          {"E47", RT_MOD_SHIFT, 'e', "1b5b32335f"},
    {"E51", 0, 'e', "1b5b36305f"},  {"E54", RT_MOD_SHIFT, 'e', "1b5b36375f"},
    {"D99", 0, 'e', "1b5b38325f"},  {"C99", RT_MOD_SHIFT, 'e', "1b5b38355f"},
    {"D47", 0, 'e', "1b5b32385f"},  {"D47", RT_MOD_SHIFT, 'e', "1b5b32395f"},
    {"D49", 0, 'e', "1b5b33325f"},  {"D49", RT_MOD_SHIFT, 'e', "1b5b33335f"},
    {"D13", 0, 'e', "0a"},          {"C13", 0, 'e', "0d"},
    {"A47", 0, 'e', "1b5b33385f"},  {"A49", RT_MOD_SHIFT, 'e', "1b5b34315f"},
    /* 2215 6.3.1 */
    {"B47", 0, 'e', "08"}, {"C48", 0, 'e', "1c"}, {"A48", 0, 'e', "0b"}, {"B48", 0, 'e', "1d"},
    {"B49", 0, 'e', "18"}, {"B48", 0, 'o', "1d"}, {"B48", RT_MOD_SHIFT, 'o', "1d"},
    /* 2200/9 7.2 */
    {"G10", 0, 'o', "02"}, {"G11", 0, 'o', "01"}, {"G12", 0, 'o', "03"}, {"G47", 0, 'o', "04"},
    {"G48", 0, 'o', "10"}, {"G49", 0, 'o', "19"}, {"G51", 0, 'o', "16"}, {"F47", 0, 'o', "09"},
    {"F48", 0, 'o', "11"}, {"F49", 0, 'o', "14"}, {"F51", 0, 'o', "1e"}, {"F52", 0, 'o', "1f"},
    {"F53", 0, 'o', "18"}, {"E13", 0, 'o', "08"}, {"E14", 0, 'o', "7f"}, {"E47", 0, 'o', "1a"},
    {"E48", 0, 'o', "12"}, {"E49", 0, 'o', "13"}, {"E51", 0, 'o', "303030"},
    {"E52", 0, 'o', "3030"}, {"E53", 0, 'o', "30"}, {"E54", 0, 'o', "2b"},
    {"D99", 0, 'o', "07"}, {"D47", 0, 'o', "06"}, {"D48", 0, 'o', "15"}, {"D49", 0, 'o', "05"},
    {"C99", 0, 'o', "05"}, {"C47", 0, 'o', "0c"}, {"C49", 0, 'o', "17"}, {"A47", 0, 'o', "15"},
    {"A49", 0, 'o', "09"}, {"B54", 0, 'o', "0d"},
    /* 2200/9 9.2 */
    {"A51", 0, 'p', "1b5b36385f"}, {"B51", 0, 'p', "1b5b36395f"}, {"C51", 0, 'p', "1b5b37325f"},
    {"D51", 0, 'p', "1b5b37355f"}, {"D53", 0, 'p', "1b5b37375f"}, {"A53", 0, 'p', "1b5b37385f"},
    {"C54", 0, 'p', "1b5b37395f"}, {"D54", 0, 'p', "1b5b38305f"}, {"B54", 0, 'p', "1b5b38315f"},
    {"D51", 0, 'e', "37"},         {"D54", 0, 'e', "20"},         {"B54", 0, 'e', "0d"},
    /* 2215 6.2.1 and table 6.1, Norwegian 9.1.2 */
    {"C1", 0, 'e', "61"},            {"C1", RT_MOD_SHIFT, 'e', "41"},
    {"C1", RT_MOD_CTRL, 'e', "01"},  {"C1", RT_MOD_CAPS, 'e', "41"},
    {"E1", RT_MOD_CAPS, 'e', "31"},  {"E1", RT_MOD_LOCK, 'e', "21"},
    {"C1", RT_MOD_LOCK, 'e', "41"},  {"A5", RT_MOD_CTRL, 'e', "00"},
    {"E12", RT_MOD_CTRL, 'e', "00"}, {"C11", 0, 'e', "7b"},
    {"C10", 0, 'e', "7c"},           {"D11", 0, 'e', "7d"},
    {"C11", RT_MOD_SHIFT, 'e', "5b"}, {"C11", RT_MOD_CTRL, 'e', "1b"},
    {"D11", RT_MOD_CTRL, 'e', "1d"}, {"D12", RT_MOD_CTRL, 'e', "1e"},
    /* KB, row B */
    {"B0", 0, 'e', "3c"},            {"B0", RT_MOD_SHIFT, 'e', "3e"},
    /* 2200/9 4.5: LOCK is ignored for arrows, DEL, ESC, LF and CR */
    {"C48", RT_MOD_LOCK, 'e', "1c"}, {"E14", RT_MOD_LOCK, 'e', "7f"},
    {"G0", RT_MOD_LOCK, 'e', "1b"},  {"D13", RT_MOD_LOCK, 'e', "0a"},
    {"C13", RT_MOD_LOCK, 'e', "0d"},
};

/* VT420 tables 3-3 and 3-4. Mode: 'n' normal, 'a' application keypad, 'c' application cursor,
 * 'l' new line. */
typedef struct
{
    int host;
    char mode;
    const char *code;
} VtHand;

static const VtHand s_vt_hand[] =
{
    {RT_HOST_UP, 'n', "1b5b41"},    {RT_HOST_UP, 'c', "1b4f41"},
    {RT_HOST_DOWN, 'n', "1b5b42"},  {RT_HOST_DOWN, 'c', "1b4f42"},
    {RT_HOST_RIGHT, 'n', "1b5b43"}, {RT_HOST_RIGHT, 'c', "1b4f43"},
    {RT_HOST_LEFT, 'n', "1b5b44"},  {RT_HOST_LEFT, 'c', "1b4f44"},
    {RT_HOST_F1, 'n', "1b4f50"},    {RT_HOST_F1 + 3, 'n', "1b4f53"},
    {RT_HOST_F1, 'a', "1b4f50"},    {RT_HOST_PAD_ENTER, 'a', "1b4f4d"},
    {RT_HOST_PAD_ENTER, 'n', "0d"}, {RT_HOST_PAD_ENTER, 'l', "0d0a"},
    {RT_HOST_RETURN, 'n', "0d"},    {RT_HOST_RETURN, 'l', "0d0a"},
    {RT_HOST_PAD_0, 'a', "1b4f70"}, {RT_HOST_PAD_0 + 1, 'a', "1b4f71"},
    {RT_HOST_PAD_0 + 2, 'a', "1b4f72"}, {RT_HOST_PAD_0 + 3, 'a', "1b4f73"},
    {RT_HOST_PAD_0 + 4, 'a', "1b4f74"}, {RT_HOST_PAD_0 + 5, 'a', "1b4f75"},
    {RT_HOST_PAD_0 + 6, 'a', "1b4f76"}, {RT_HOST_PAD_0 + 7, 'a', "1b4f77"},
    {RT_HOST_PAD_0 + 8, 'a', "1b4f78"}, {RT_HOST_PAD_0 + 9, 'a', "1b4f79"},
    {RT_HOST_PAD_COMMA, 'a', "1b4f6c"}, {RT_HOST_PAD_PLUS, 'a', "1b4f6c"},
    {RT_HOST_PAD_MINUS, 'a', "1b4f6d"}, {RT_HOST_PAD_PERIOD, 'a', "1b4f6e"},
};
// clang-format on

static void test_hand(void)
{
    uint8_t out[RT_KEYS_MAX];
    for (int i = 0; i < ROWS(s_hand); i++)
    {
        const HandCase *row = &s_hand[i];
        const RtKeyModes modes = modes_of(row->mode != 'o', row->mode == 'p', 0);
        const int length = rt_keys_tdv_press(rt_keys_find_grid(row->grid), row->mods, &modes,
                                             out, sizeof out);
        (void)check_answer(length, out, want_code(row->code), NULL, "hand", row->grid, i, length);
    }
    for (int i = 0; i < ROWS(s_vt_hand); i++)
    {
        const VtHand *row = &s_vt_hand[i];
        const RtKeyModes modes = {.app_keypad = row->mode == 'a',
                                  .app_cursor = row->mode == 'c',
                                  .new_line = row->mode == 'l'};
        const int length = rt_keys_vt100_host(row->host, 0u, &modes, out, sizeof out);
        (void)check_answer(length, out, want_code(row->code), NULL, "vt hand", "", row->host, i);
    }
    printf("by hand: %d TDV, %d VT100\n", ROWS(s_hand), ROWS(s_vt_hand));
}

/* One case where a key must give an error. */
static void refuse(const char *grid, unsigned mods, bool pad, int error)
{
    const RtKeyModes modes = modes_of(true, pad, 0);
    uint8_t out[RT_KEYS_MAX];
    const int got = rt_keys_tdv_press(rt_keys_find_grid(grid), mods, &modes, out, sizeof out);
    check(got == error, "error", grid, got, error);
}

static void test_errors(void)
{
    const RtKeyModes modes = modes_of(true, true, 0);
    uint8_t out[RT_KEYS_MAX] = {0xAAu};

    refuse("G14", 0u, false, RT_KEYS_E_LOCAL);
    refuse("G51", RT_MOD_CTRL, false, RT_KEYS_E_LOCAL);
    refuse("G54", RT_MOD_CTRL, false, RT_KEYS_E_LOCAL);
    refuse("G1", 0u, false, RT_KEYS_E_PUSH);
    refuse("G53", RT_MOD_LOCK, false, RT_KEYS_E_LOCKED);
    refuse("D51", RT_MOD_LOCK, true, RT_KEYS_E_LOCKED);
    refuse("B54", RT_MOD_LOCK, true, RT_KEYS_E_LOCKED);
    refuse("E1", RT_MOD_CTRL, false, RT_KEYS_E_NOTHING);
    refuse("Z9", 0u, false, RT_KEYS_E_UNKNOWN);
    check(rt_keys_tdv_code(rt_keys_find_grid("G53"), 0u, &modes, out, 4u) == RT_KEYS_E_SPACE &&
              out[0] == 0xAAu,
          "error", "space", 0, 0);
    check(rt_keys_tdv_code(0, 0u, NULL, out, 4u) == RT_KEYS_E_ARGUMENT, "error", "NULL", 0, 0);
    check(rt_keys_tdv_code(-1, 0u, &modes, out, 4u) == RT_KEYS_E_UNKNOWN, "error", "key", 0, 0);
    check(rt_keys_char(0x20ACu, 0u, RT_LANG_NORWEGIAN, out, 4u) == RT_KEYS_E_NO_CODE, "error",
          "euro", 0, 0);
    check(rt_keys_char('a', 0u, RT_LANG_COUNT, out, 4u) == RT_KEYS_E_ARGUMENT, "error",
          "language", 0, 0);
    check(rt_keys_char('a', 0u, RT_LANG_USASCII, out, 0u) == RT_KEYS_E_SPACE, "error", "space",
          0, 0);
    check(rt_keys_vt100_host(RT_HOST_PAD_0, 0u, &(RtKeyModes){.language = RT_LANG_USASCII}, out,
                             sizeof out) == RT_KEYS_E_TEXT,
          "error", "pad text", 0, 0);
    for (int error = -9; error < 0; error++)
    {
        check(strcmp(rt_keys_error_name(error), "unknown error") != 0, "error name", "", error,
              0);
    }
    check(strcmp(rt_keys_error_name(0), "unknown error") == 0, "error name", "", 0, 0);
}

/* Press a key of the screen keyboard by its number; the answer or the error. */
static int click(RtVKeyboard *keyboard, const char *grid, uint8_t *out)
{
    const RtKeyModes modes = modes_of(true, false, 0);
    return rt_vkeyboard_press(keyboard, vkey_index(grid), 0u, &modes, out, RT_KEYS_MAX);
}

static void test_keyboard_state(void)
{
    RtVKeyboard keyboard = {.language = RT_LANG_NORWEGIAN};
    uint8_t out[RT_KEYS_MAX];

    check(click(&keyboard, "B99", out) == RT_KEYS_E_LOCAL && keyboard.shift, "state", "shift", 0,
          0);
    check(rt_vkeyboard_is_on(&keyboard, vkey_index("B11")), "state", "both shifts", 0, 0);
    check(rt_keys_push_number(rt_keys_find_grid("G8"), rt_vkeyboard_mods(&keyboard)) == 16,
          "state", "P16", 0, 0);
    check(click(&keyboard, "C1", out) == 1 && out[0] == 'A', "state", "A", out[0], 0);
    check(click(&keyboard, "C1", out) == 1 && out[0] == 'a', "state", "a", out[0], 0);
    check(click(&keyboard, "C0", out) == RT_KEYS_E_LOCAL && keyboard.lock, "state", "lock", 0, 0);
    check(rt_vkeyboard_has_lamp(vkey_index("C0")) && rt_vkeyboard_has_lamp(vkey_index("E0")) &&
              !rt_vkeyboard_has_lamp(vkey_index("B99")),
          "state", "lamps", 0, 0);
    check(rt_vkeyboard_is_on(&keyboard, vkey_index("C0")) &&
              !rt_vkeyboard_is_on(&keyboard, vkey_index("E0")),
          "state", "lit", 0, 0);
    check(click(&keyboard, "E1", out) == 1 && out[0] == '!', "state", "locked 1", out[0], 0);
    check(click(&keyboard, "G53", out) == RT_KEYS_E_LOCKED, "state", "locked G53", 0, 0);
    check(click(&keyboard, "C0", out) == RT_KEYS_E_LOCAL && !keyboard.lock, "state", "unlock", 0,
          0);
    check(click(&keyboard, "D0", out) == RT_KEYS_E_LOCAL, "state", "ctrl", 0, 0);
    check(click(&keyboard, "C1", out) == 1 && out[0] == 1u, "state", "ctrl A", out[0], 0);
    check(click(&keyboard, "G2", out) == RT_KEYS_E_PUSH, "state", "push", 0, 0);
    check(rt_vkeyboard_press(&keyboard, 999, 0u, &(RtKeyModes){.extended = true}, out,
                             sizeof out) == RT_KEYS_E_ARGUMENT,
          "state", "index", 0, 0);
}

static void test_modes(void)
{
    RtState state;
    memset(&state, 0, sizeof state);
    state.extended = true;
    state.app_keypad = true;
    const RtKeyModes modes = rt_keys_modes(&state, RT_LANG_SWISS);
    check(modes.extended && modes.app_keypad && !modes.app_cursor && !modes.new_line &&
              modes.language == RT_LANG_SWISS,
          "modes", "", 0, 0);
}

int main(void)
{
    test_grid();
    test_tdv_host();
    test_vt_host();
    test_lookups();
    test_labels();
    test_chars();
    test_presses();
    test_layout();
    test_hand();
    test_errors();
    test_keyboard_state();
    test_modes();
    printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
