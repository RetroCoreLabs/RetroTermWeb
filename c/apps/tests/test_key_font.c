/*
 * test_key_font.c - the labels of the drawn keyboard in DejaVu Sans (ndtermx/key_font.c): every
 * label of every language fits its key whole, from the smallest keyboard to the largest.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include <SDL.h>
#include <stdlib.h>

#include "key_font.h"
#include "retroterm/rt_vk_render.h"
#include "test_support.h"

/* Draw the keyboard in every language at a scale; returns the labels not shown whole. */
static int cut_at(int percent)
{
    int width = 0;
    int height = 0;
    int cut = 0;
    const RtVkFont font = {key_font_draw, NULL};

    rt_vk_render_size(percent, &width, &height);
    RtSurface surface = {calloc((size_t)width * (size_t)height, 4u), width, height,
                         (size_t)width * 4u, RT_PIXEL_ARGB32};

    if (surface.pixels == NULL)
    {
        return -1;
    }
    for (int language = 0; language < (int)RT_LANG_COUNT; language++)
    {
        const RtVKeyboard keyboard = {.language = (RtLanguage)language};

        cut += rt_vk_render_font(&keyboard, NULL, percent, 0u, &surface, &font);
    }
    free(surface.pixels);
    return cut;
}

/* From 48 percent, the smallest keyboard ndtermx draws (KEYS_PERCENT_MIN in ndtermx/main.c), no
 * label is cut; at 46 percent one is, which is why 48 is the smallest. */
static void test_fits(void)
{
    CHECK_INT(key_font_open(), 0);
    CHECK(cut_at(46) > 0);
    CHECK_INT(cut_at(48), 0);
    CHECK_INT(cut_at(81), 0);
    CHECK_INT(cut_at(100), 0);
    CHECK_INT(cut_at(162), 0);
    key_font_close();
}

/* A label the font lacks a character of goes back to the library (-1); an empty label is 0. */
static void test_missing(void)
{
    uint32_t pixels[64 * 32];
    const RtSurface surface = {pixels, 64, 32, 64u * 4u, RT_PIXEL_ARGB32};
    const RtRect area = {0, 0, 64, 20};

    CHECK_INT(key_font_open(), 0);
    CHECK_INT(key_font_draw(NULL, &surface, area, area, "\xEE\x80\x80", 0xFF000000u), -1);
    CHECK_INT(key_font_draw(NULL, &surface, area, area, "", 0xFF000000u), 0);
    CHECK_INT(key_font_draw(NULL, &surface, area, area, "HJELP", 0xFF000000u), 0);
    key_font_close();
}

int main(int argc, char **argv)
{
    static const TestCase k_tests[] = {{"fits", test_fits}, {"missing", test_missing}};

    return run_tests(k_tests, sizeof k_tests / sizeof k_tests[0], (argc > 1) ? argv[1] : NULL);
}
