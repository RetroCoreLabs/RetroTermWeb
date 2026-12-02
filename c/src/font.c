/*
 * font.c - the glyph of a cell.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The ROM of the TDV 2200 has four sets of 128 glyphs: the main set, and the sets 2, 3 and 4 that
 * a cell names in its font. A cell of sets 5 to 7 is of the main set with national letters.
 */
#include <stdbool.h>

#include "font_internal.h"

#define ROWS(table) (sizeof(table) / sizeof((table)[0]))
#define SET_SIZE    128u
#define O_UMLAUT    1018u
#define SHARP_S     1019u

// clang-format off
/* Characters of the ROM positions 1 to 31, read off the glyphs. 13 is not known; 8 equals 28. */
static const uint16_t k_letters[32] =
{
    0x0000u, 0x00C4u, 0x00C5u, 0x00C9u, 0x00DCu, 0x00C6u, 0x00D8u, 0x0152u,
    0x0000u, 0x00C7u, 0x00FCu, 0x00F9u, 0x00E7u, 0x0000u, 0x0133u, 0x00F1u,
    0x00E6u, 0x00E4u, 0x00E0u, 0x00E1u, 0x00E2u, 0x00E3u, 0x00E5u, 0x00EBu,
    0x00E8u, 0x00E9u, 0x00EAu, 0x00EFu, 0x00F6u, 0x00F8u, 0x0153u, 0x00F4u,
};

/* Sets 2 and 3 from code 20, TdvCharacterGenerator.cs of the C# emulator; 0: not in Unicode. */
static const uint16_t k_set2[95] =
{
    0x0000u, 0x03B1u, 0x03B2u, 0x03B3u, 0x03B4u, 0x03B5u, 0x03B6u, 0x03B7u, /* 20 */
    0x03B8u, 0x03B9u, 0x03BAu, 0x03BBu, 0x03BCu, 0x03BDu, 0x03BEu, 0x03C0u, /* 28 */
    0x03C1u, 0x03C3u, 0x03C4u, 0x03C5u, 0x03C6u, 0x03C7u, 0x03C8u, 0x03C9u, /* 30 */
    0x0000u, 0x0398u, 0x03A9u, 0x03A8u, 0x03A5u, 0x03A0u, 0x03A3u, 0x22BFu, /* 38 */
    0x03A6u, 0x0393u, 0x039Bu, 0x03A7u, 0x039Eu, 0x0000u, 0x0000u, 0x0000u, /* 40 */
    0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x00B7u, 0x00F7u, 0x223Cu, /* 48 */
    0x2282u, 0x2283u, 0x222Bu, 0x221Au, 0x2229u, 0x222Au, 0x00B1u, 0x2248u, /* 50 */
    0x221Eu, 0x2208u, 0x00ACu, 0x2264u, 0x2265u, 0x2260u, 0x2220u, 0x2016u, /* 58 */
    0x2500u, 0x2514u, 0x2534u, 0x2518u, 0x251Cu, 0x253Cu, 0x2524u, 0x250Cu, /* 60 */
    0x252Cu, 0x2510u, 0x2502u, 0x005Bu, 0x005Cu, 0x005Du, 0x007Bu, 0x007Du, /* 68 */
    0x25CFu, 0x002Bu, 0x0023u, 0x21B2u, 0x00A3u, 0x00A7u, 0x00A9u, 0x25ABu, /* 70 */
    0x25A1u, 0x2192u, 0x2190u, 0x2191u, 0x2193u, 0x2196u, 0x2261u, /* 78 */
};

static const uint16_t k_set3[95] =
{
    0x0000u, 0x00E3u, 0x00F5u, 0x017Du, 0x0106u, 0x010Cu, 0x0160u, 0x017Eu, /* 20 */
    0x0107u, 0x010Du, 0x0161u, 0x0000u, 0x0000u, 0x005Bu, 0x005Cu, 0x005Du, /* 28 */
    0x007Bu, 0x00A6u, 0x007Du, 0x0025u, 0x0026u, 0x2019u, 0x005Eu, 0x005Fu, /* 30 */
    0x00BFu, 0x00A1u, 0x007Cu, 0x00B4u, 0x0000u, 0x0000u, 0x0000u, 0x0000u, /* 38 */
    0x00C0u, 0x00C1u, 0x00C2u, 0x00C3u, 0x0104u, 0x00C8u, 0x00C9u, 0x1EBCu, /* 40 */
    0x00CBu, 0x0118u, 0x011Eu, 0x00CCu, 0x00CDu, 0x00CEu, 0x0128u, 0x0130u, /* 48 */
    0x00CFu, 0x0143u, 0x00D2u, 0x00D3u, 0x00D4u, 0x015Au, 0x015Eu, 0x00D9u, /* 50 */
    0x00DAu, 0x0168u, 0x00DDu, 0x0178u, 0x0179u, 0x017Bu, 0x00E1u, 0x00E2u, /* 58 */
    0x0105u, 0x00EAu, 0x00EBu, 0x0119u, 0x011Fu, 0x00EDu, 0x00EEu, 0x0129u, /* 60 */
    0x00EFu, 0x0144u, 0x00F3u, 0x00F4u, 0x015Bu, 0x015Fu, 0x00FAu, 0x00FBu, /* 68 */
    0x0169u, 0x00FDu, 0x00FFu, 0x017Au, 0x017Cu, 0x0060u, 0x00B4u, 0x02C6u, /* 70 */
    0x02DCu, 0x02C7u, 0x02D9u, 0x00A8u, 0x0000u, 0x02DAu, 0x00B8u, /* 78 */
};
// clang-format on

/* Position of a value in a table, or the table's size. Zero is no value. */
static size_t find(const uint16_t *table, size_t size, uint32_t value)
{
    for (size_t i = 0; i < size; i++)
    {
        if (table[i] != 0u && table[i] == value)
        {
            return i;
        }
    }
    return size;
}

const uint8_t *rt_font_tdv_unicode(uint32_t codepoint)
{
    if (codepoint < SET_SIZE)
    {
        return rt_font_tdv2200[codepoint];
    }
    if (codepoint == 0xD6u || codepoint == 0xDFu)
    {
        return rt_font_tdv2200[codepoint == 0xD6u ? O_UMLAUT : SHARP_S];
    }
    size_t at = find(k_letters, ROWS(k_letters), codepoint);

    if (at < ROWS(k_letters))
    {
        return rt_font_tdv2200[at];
    }
    at = find(k_set2, ROWS(k_set2), codepoint);
    if (at < ROWS(k_set2))
    {
        return rt_font_tdv2200[SET_SIZE + 0x20u + at];
    }
    at = find(k_set3, ROWS(k_set3), codepoint);
    return at < ROWS(k_set3) ? rt_font_tdv2200[(2u * SET_SIZE) + 0x20u + at] : NULL;
}

/* The ROM position of a line drawing character is its place in DEC's set, 5F to 7E. */
static const uint8_t *vt100_glyph(uint32_t codepoint)
{
    for (uint32_t i = 0u; codepoint >= SET_SIZE && i < 32u; i++)
    {
        if (rt_vt_line_drawing(0x5Fu + i) == codepoint)
        {
            return rt_font_vt100[i];
        }
    }
    return codepoint < SET_SIZE ? rt_font_vt100[codepoint] : NULL;
}

const uint8_t *rt_font_glyph(RtModel model, const RtCell *cell)
{
    if (model == RT_MODEL_VT100)
    {
        return vt100_glyph(cell->codepoint);
    }
    if (cell->font >= 2u && cell->font <= 4u && cell->codepoint < SET_SIZE)
    {
        return rt_font_tdv2200[((cell->font - 1u) * SET_SIZE) + cell->codepoint];
    }
    if (cell->font >= 5u && cell->font <= 7u)
    {
        return rt_font_tdv_unicode(
            rt_national_unicode((RtNational)(cell->font - 4), cell->codepoint));
    }
    return rt_font_tdv_unicode(cell->codepoint);
}
