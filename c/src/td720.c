/*
 * td720.c - the TDV 2200's TD720 graphics board: its 720 x 336 dot picture, dot writers, line
 * patterns and line walk (rt_tek.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * A port of Td720Picture.cs, Td720LinePatterns.cs and the board picture path of
 * TektronixPlotter.cs of the C# RetroTerm (commit 075d315). The ROM addresses are those the C#
 * read in the board ROM 067141 (U61). Dots are x 0-719 from the left and y 0-335 from the
 * bottom, as the board's routines take them; the board's own memory layout (four banks of
 * 96-byte rows, column offset F2BB) does not change which dot is which and is not copied. A dot
 * outside the picture is dropped (C# BUGS.md B64).
 */
#include "retroterm/rt_tek.h"

#include <string.h>

#include "draw_internal.h"

/* The board's rounded scaling, 0BB6, and its limits (0B4A/0B65, 0B80/0B9B). */
#define DOT_MAX_X 719
#define DOT_MAX_Y 335
#define TEK_MAX_X 1023
#define TEK_MAX_Y 779

#define USER_AREA   10 /* bytes of one host pattern */
#define MAX_NUMBERS 11 /* numbers the board's parser keeps (04FF) */

/* The ROM patterns, 0F4C to 0F57, and where patterns 0 to 4 start (table at 0F3C). */
static const uint8_t k_rom_patterns[] = {
    0x7F, 0xFF,             /* 0F4C: ESC ` solid */
    0x09, 0x88,             /* 0F4E: ESC a */
    0x09, 0x08, 0x11, 0x88, /* 0F50: ESC b */
    0x11, 0x90,             /* 0F54: ESC c */
    0x19, 0x98,             /* 0F56: ESC d */
};
static const int k_rom_start[5] = {0, 2, 4, 8, 10};

static int scale_rounded(int value, int numerator, int denominator)
{
    return ((value * numerator) + (denominator / 2)) / denominator;
}

int rt_td720_dot_x(int x)
{
    return scale_rounded(x, DOT_MAX_X, TEK_MAX_X);
}

int rt_td720_dot_y(int y)
{
    return scale_rounded(y, DOT_MAX_Y, TEK_MAX_Y);
}

void rt_td720_clear(RtTd720 *b)
{
    if (b != NULL)
    {
        memset(b->dots, 0, sizeof b->dots);
    }
}

void rt_td720_reset(RtTd720 *b)
{
    if (b == NULL)
    {
        return;
    }
    rt_td720_clear(b);
    b->writing_mode = 0;
    b->pattern = 0;
    memset(b->user_patterns, 0xFF, sizeof b->user_patterns); /* start-up sets them solid */
    b->coordinates_are_dots = false;
    b->last_x = 0;
    b->last_y = 0;
}

bool rt_td720_set_writing_mode(RtTd720 *b, int mode)
{
    if ((b == NULL) || (mode < 0) || (mode > 2))
    {
        return false; /* 07E9: CP 3; RET NC */
    }
    b->writing_mode = mode;
    return true;
}

static bool inside(int x, int y)
{
    return (x >= 0) && (x < RT_TD720_WIDTH) && (y >= 0) && (y < RT_TD720_HEIGHT);
}

bool rt_td720_is_lit(const RtTd720 *b, int x, int y)
{
    if ((b == NULL) || !inside(x, y))
    {
        return false;
    }
    return (b->dots[y][x / 8] & (0x80u >> (x % 8))) != 0u;
}

void rt_td720_write_dot(RtTd720 *b, int x, int y)
{
    if ((b == NULL) || !inside(x, y))
    {
        return;
    }
    uint8_t *const cell = &b->dots[y][x / 8];
    const uint8_t bit = (uint8_t)(0x80u >> (x % 8));

    switch (b->writing_mode)
    {
    case 1:
        *cell = (uint8_t)(*cell & ~bit); /* 08E7: CPL; AND (HL) */
        break;
    case 2:
        *cell = (uint8_t)(*cell ^ bit); /* 08E3: XOR (HL) */
        break;
    default:
        *cell = (uint8_t)(*cell | bit); /* 08EC: OR (HL) */
        break;
    }
}

void rt_td720_invert_dot(RtTd720 *b, int x, int y)
{
    if ((b == NULL) || !inside(x, y))
    {
        return;
    }
    b->dots[y][x / 8] = (uint8_t)(b->dots[y][x / 8] ^ (0x80u >> (x % 8)));
}

bool rt_td720_select_pattern(RtTd720 *b, uint8_t final)
{
    if (b == NULL)
    {
        return false;
    }
    if ((final >= 'x') && (final <= 'z'))
    {
        b->pattern = final - 0x73; /* 5 to 7 */
        return true;
    }
    /* 0290-0296 send every ESC 60h-7Ah here; 03C7 keeps finals whose low three bits are below
       5, so ESC h-l and ESC p-t pick 0-4 too */
    if ((final >= '`') && (final < 'x') && ((final & 7u) < 5u))
    {
        b->pattern = (int)(final & 7u);
        return true;
    }
    return false;
}

bool rt_td720_define_pattern(RtTd720 *b, uint8_t final, const int *numbers, int count)
{
    int at;

    if (b == NULL)
    {
        return false;
    }
    if (final == 'a')
    {
        at = 0;
    }
    else if ((final == 'b') || (final == 'c'))
    {
        at = USER_AREA; /* both write F2C9; nothing writes F2D3 */
    }
    else
    {
        return false;
    }
    if (numbers == NULL)
    {
        count = 0;
    }
    const int n_used = (count < 1) ? 1 : ((count > MAX_NUMBERS) ? MAX_NUMBERS : count);
    int on = 1;

    /* each number n is (n AND 3Fh) x 2 plus an on bit that flips; the last gets bit 7. Eleven
       numbers run into the next area, as in the board's RAM. */
    for (int i = 0; i < n_used; i++)
    {
        /* the board's parser gives no negative number; one from a caller counts as 0 */
        const int n = ((i < count) && (numbers[i] > 0)) ? numbers[i] : 0;
        uint8_t value = (uint8_t)((((unsigned)n & 0x3Fu) << 1u) + (unsigned)on);

        if (i == (n_used - 1))
        {
            value = (uint8_t)(value | 0x80u);
        }
        b->user_patterns[at + i] = value;
        on ^= 1;
    }
    return true;
}

/* The selected pattern and how many bytes may be read from it. */
static const uint8_t *selected_pattern(const RtTd720 *b, int *length)
{
    if (b->pattern < 5)
    {
        *length = (int)sizeof k_rom_patterns - k_rom_start[b->pattern];
        return &k_rom_patterns[k_rom_start[b->pattern]];
    }
    *length = (int)sizeof b->user_patterns - ((b->pattern - 5) * USER_AREA);
    return &b->user_patterns[(b->pattern - 5) * USER_AREA];
}

/*
 * The board's walk through the pattern, draw_vector 08A8-08DB: before each dot the byte value
 * goes down by 2; while 0 or more the dot uses its bit 0; below 0 the next byte is taken (back
 * to the first after one with bit 7) and the dot uses its bit 0 at once. Started again for every
 * line, so the first run is n dots and every later one n + 1.
 */
typedef struct
{
    const uint8_t *pattern;
    int length;
    int index;
    int value;
} PatternWalk;

static void walk_start(PatternWalk *w, const RtTd720 *b)
{
    w->pattern = selected_pattern(b, &w->length);
    w->index = 0;
    w->value = (int)(w->pattern[0] & 0x7Fu);
}

static bool walk_next(PatternWalk *w)
{
    w->value -= 2;
    if (w->value < 0)
    {
        /* a pattern never ending in bit 7 (RAM written past its end) stops at what is held */
        const bool last = ((w->pattern[w->index] & 0x80u) != 0u) || ((w->index + 1) >= w->length);

        w->index = last ? 0 : (w->index + 1);
        w->value = (int)(w->pattern[w->index] & 0x7Fu);
    }
    return ((unsigned)w->value & 1u) != 0u; /* value is 0 or more here */
}

/*
 * One line, board ROM 0811-0972: the ends swapped so the walk starts at the left; x is the
 * longer side only when dy is smaller than dx; the error starts at 2 x shorter - longer, grows
 * by 2 x shorter while negative, else by that minus 2 x longer with a step on the shorter side
 * too (so 0 steps both ways); longer + 1 dots, each written when the pattern has it on.
 */
void rt_td720_line(RtTd720 *b, int from_x, int from_y, int to_x, int to_y)
{
    if (b == NULL)
    {
        return;
    }
    if (to_x < from_x)
    {
        const int sx = from_x;
        const int sy = from_y;

        from_x = to_x;
        from_y = to_y;
        to_x = sx;
        to_y = sy;
    }
    const int dx = to_x - from_x;
    const int step_y = (to_y < from_y) ? -1 : 1;
    const int dy = (to_y < from_y) ? (from_y - to_y) : (to_y - from_y);
    const bool along_x = dy < dx;
    const int longer = along_x ? dx : dy;
    const int shorter = along_x ? dy : dx;
    int error = (2 * shorter) - longer;
    int x = from_x;
    int y = from_y;
    PatternWalk walk;

    walk_start(&walk, b);
    for (int i = 0; i <= longer; i++)
    {
        if (walk_next(&walk))
        {
            rt_td720_write_dot(b, x, y);
        }
        if (error < 0)
        {
            error += 2 * shorter;
            if (along_x)
            {
                x++;
            }
            else
            {
                y += step_y;
            }
        }
        else
        {
            error += (2 * shorter) - (2 * longer);
            x++;
            y += step_y;
        }
    }
}

void rt_td720_point(void *context, const RtTekDecoder *decoder, int x, int y)
{
    RtTd720 *const b = context;

    if ((b == NULL) || (decoder == NULL))
    {
        return;
    }
    if (b->coordinates_are_dots)
    {
        /* back to Tektronix units: the inverse of 0BB6, x 1023/719 and y 779/335, rounded */
        x = scale_rounded(x, TEK_MAX_X, DOT_MAX_X);
        y = scale_rounded(y, TEK_MAX_Y, DOT_MAX_Y);
    }
    if (decoder->mode == RT_TEK_POINT)
    {
        rt_td720_write_dot(b, rt_td720_dot_x(x), rt_td720_dot_y(y));
    }
    else if (!decoder->next_starts_figure)
    {
        rt_td720_line(b, rt_td720_dot_x(b->last_x), rt_td720_dot_y(b->last_y), rt_td720_dot_x(x),
                      rt_td720_dot_y(y));
    }
    b->last_x = x;
    b->last_y = y;
}

void rt_td720_paint(const RtTd720 *b, const RtSurface *surface, RtRect area, uint32_t ink,
                    uint32_t ground)
{
    if ((b == NULL) || (surface == NULL) || (area.w <= 0) || (area.h <= 0))
    {
        return;
    }
    const RtRect clip = {0, 0, surface->width, surface->height};

    /* Each surface pixel shows the dot under its middle; runs of the same state are filled at
       once. The top surface row is the top dot row (y 335). */
    for (int py = 0; py < area.h; py++)
    {
        const int dot_y =
            (RT_TD720_HEIGHT - 1) - ((((2 * py) + 1) * RT_TD720_HEIGHT) / (2 * area.h));
        int start = 0;
        bool lit = rt_td720_is_lit(b, (RT_TD720_WIDTH / (2 * area.w)), dot_y);

        for (int px = 1; px <= area.w; px++)
        {
            const bool now =
                (px < area.w) &&
                rt_td720_is_lit(b, (((2 * px) + 1) * RT_TD720_WIDTH) / (2 * area.w), dot_y);

            if ((px == area.w) || (now != lit))
            {
                rt_draw_fill(surface, (RtRect){area.x + start, area.y + py, px - start, 1}, clip,
                             lit ? ink : ground);
                start = px;
                lit = now;
            }
        }
    }
}
