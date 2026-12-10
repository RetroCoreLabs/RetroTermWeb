/*
 * tek4014.c - a plain Tektronix 4014 as xterm has it in its Tektronix mode (rt_tek.h): one
 * storage-tube picture that keeps vectors and alpha text until PAGE (ESC FF).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Sources: RetroTerm's decisions of 10 December 2026 (one 4014 screen, text in the picture in
 * four sizes, erase only on PAGE, GS BEL draws, ESC ENQ answers 68h and the position, GIN reports
 * X first; c/docs/tektronix.md), the 4110/4120 reference 070-5141-01 (4010 status report p.7-338,
 * GIN p.7-335, BEL p.7-13), the C# Tek4014Emulator (character sizes 74x35, 81x38, 121x58,
 * 133x64; margin 2 at the middle after a line feed on the last row) and vttest 2.7 tek4014.c,
 * which is the test (Ronny, 10 December 2026). What is not from a source is marked.
 */
#include "retroterm/rt_tek.h"

#include <string.h>

#include "draw_internal.h"
#include "font_internal.h"

/* Columns and lines of the four sizes (C# Tek4014Emulator.SelectCharacterSize). */
static const int k_cols[4] = {74, 81, 121, 133};
static const int k_lines[4] = {35, 38, 58, 64};

static int cell_w(const RtTek4014 *p)
{
    return RT_TEK4014_WIDTH / k_cols[p->size];
}

static int cell_h(const RtTek4014 *p)
{
    return RT_TEK4014_HEIGHT / k_lines[p->size];
}

/* Home: the left of the top line. */
static void home(RtTek4014 *p)
{
    p->margin = 0;
    p->alpha_x = 0;
    p->alpha_y = RT_TEK4014_HEIGHT - cell_h(p);
}

void rt_tek4014_reset(RtTek4014 *p)
{
    if (p == NULL)
    {
        return;
    }
    memset(p, 0, sizeof *p);
    p->decoder.bell_draws = true; /* GS BEL xy draws on a 4014 (070-5141-01 p.7-13) */
    rt_tek_reset(&p->decoder);
    home(p);
}

static void put_dot(RtTek4014 *p, int x, int y)
{
    if ((x >= 0) && (x < RT_TEK4014_WIDTH) && (y >= 0) && (y < RT_TEK4014_HEIGHT))
    {
        p->dots[y][x / 8] = (uint8_t)(p->dots[y][x / 8] | (0x80u >> (unsigned)(x % 8)));
    }
}

/* A solid line, Bresenham; the line styles are not built (unverified which dots each lights). */
static void line(RtTek4014 *p, int x0, int y0, int x1, int y1)
{
    const int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    const int dy = (y1 > y0) ? (y0 - y1) : (y1 - y0); /* negative */
    const int sx = (x0 < x1) ? 1 : -1;
    const int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;

    for (;;)
    {
        put_dot(p, x0, y0);
        if ((x0 == x1) && (y0 == y1))
        {
            break;
        }
        const int e2 = 2 * err;

        if (e2 >= dy)
        {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx)
        {
            err += dx;
            y0 += sy;
        }
    }
}

/* A finished point from the decoder: a move, a plotted point or a vector; the alpha cursor
   follows the beam (text after US starts at the last point; C# corpus test). */
static void point(void *context, const RtTekDecoder *d, int x, int y)
{
    RtTek4014 *const p = context;

    if (d->mode == RT_TEK_POINT)
    {
        put_dot(p, x, y);
    }
    else if (!d->next_starts_figure)
    {
        line(p, p->last_x, p->last_y, x, y);
    }
    p->last_x = x;
    p->last_y = y;
    p->alpha_x = x;
    p->alpha_y = y;
}

/* One character of the VT100 ROM font (8 x 10) stretched over the cell, bottom at alpha_y. The
   4014's own character shapes are not built. */
static void draw_char(RtTek4014 *p, uint8_t code)
{
    const int w = cell_w(p);
    const int h = cell_h(p);

    for (int py = 0; py < h; py++)
    {
        const uint8_t row = g_rt_font_vt100[code][((h - 1 - py) * RT_VT_HEIGHT) / h];

        for (int px = 0; px < w; px++)
        {
            if ((row & (0x80u >> (unsigned)((px * RT_FONT_WIDTH) / w))) != 0u)
            {
                put_dot(p, p->alpha_x + px, p->alpha_y + py);
            }
        }
    }
}

/* A line feed: one line down; past the bottom, back to the top at the other margin (C#
   Tek4014Emulator.HandleLineFeed: the manual's margin 2 at the middle of the row). */
static void line_feed(RtTek4014 *p)
{
    p->alpha_y -= cell_h(p);
    if (p->alpha_y < 0)
    {
        p->margin = (p->margin == 0) ? (RT_TEK4014_WIDTH / 2) : 0;
        p->alpha_y = RT_TEK4014_HEIGHT - cell_h(p);
        p->alpha_x = p->margin;
    }
}

/* Alpha mode: text and its control codes. */
static RtTek4014Action alpha(RtTek4014 *p, uint8_t byte)
{
    switch (byte)
    {
    case 0x07:
        return RT_TEK4014_BELL;
    case 0x08:
        /* BS at the left margin goes to the last place on the right (as vttest expects of xterm:
           its screen size comes from home, BS, ESC ENQ; unverified on a 4014) */
        p->alpha_x -= cell_w(p);
        if (p->alpha_x < p->margin)
        {
            p->alpha_x = RT_TEK4014_WIDTH - cell_w(p);
        }
        return RT_TEK4014_NONE;
    case 0x09:
        p->alpha_x += cell_w(p);
        return RT_TEK4014_NONE;
    case 0x0A:
        line_feed(p);
        return RT_TEK4014_NONE;
    case 0x0D:
        p->alpha_x = p->margin;
        return RT_TEK4014_NONE;
    default:
        break;
    }
    if ((byte >= 0x20u) && (byte <= 0x7Eu))
    {
        if ((p->alpha_x + cell_w(p)) > RT_TEK4014_WIDTH)
        {
            p->alpha_x = p->margin; /* the end of the row: on at the next line */
            line_feed(p);
        }
        draw_char(p, byte);
        p->alpha_x += cell_w(p);
    }
    return RT_TEK4014_NONE;
}

/* The 4010 status report: status byte, then the beam X first (070-5141-01 p.7-338). The byte is
   68h as RetroTerm decided; the manual gives a byte whose high bits are 01 (20h-3Fh) and xterm
   and Tek4010 disagree on it (c/docs/tektronix.md): open. No end mark, as xterm. */
static void status(const RtTek4014 *p, uint8_t reply[5])
{
    const int x = (p->decoder.mode == RT_TEK_ALPHA) ? p->alpha_x : p->last_x;
    const int y = (p->decoder.mode == RT_TEK_ALPHA) ? p->alpha_y : p->last_y;

    reply[0] = 0x68u;
    reply[1] = (uint8_t)(0x20u | (((unsigned)x >> 5u) & 0x1Fu));
    reply[2] = (uint8_t)(0x20u | ((unsigned)x & 0x1Fu));
    reply[3] = (uint8_t)(0x20u | (((unsigned)y >> 5u) & 0x1Fu));
    reply[4] = (uint8_t)(0x20u | ((unsigned)y & 0x1Fu));
}

static RtTek4014Action escape(RtTek4014 *p, uint8_t byte, uint8_t reply[5])
{
    p->esc = 0;
    switch (byte)
    {
    case 0x03:
        return RT_TEK4014_LEAVE; /* xterm: back to the VT window */
    case 0x05:
        status(p, reply);
        return RT_TEK4014_REPLY;
    case 0x0C:
        memset(p->dots, 0, sizeof p->dots); /* PAGE: text and graphics together */
        p->decoder.mode = RT_TEK_ALPHA;
        rt_tek_begin_figure(&p->decoder);
        home(p);
        return RT_TEK4014_NONE;
    case 0x1A:
        p->gin = true;
        return RT_TEK4014_NONE;
    default:
        break;
    }
    if ((byte >= '8') && (byte <= ';'))
    {
        p->size = byte - '8';
    }
    else if ((byte >= '`') && (byte <= 'd'))
    {
        p->pattern = byte - '`'; /* a line style, not a reset (EK-VT3XX-GP-002 p.215) */
    }
    return RT_TEK4014_NONE;
}

RtTek4014Action rt_tek4014_feed(RtTek4014 *p, uint8_t byte, uint8_t reply[5])
{
    if ((p == NULL) || (reply == NULL))
    {
        return RT_TEK4014_NONE;
    }
    byte &= 0x7Fu;
    if (p->esc != 0)
    {
        return escape(p, byte, reply);
    }
    if (byte == 0x1Bu)
    {
        p->esc = 1;
        return RT_TEK4014_NONE;
    }
    if (rt_tek_feed(&p->decoder, byte, point, p))
    {
        return RT_TEK4014_NONE;
    }
    if (p->decoder.mode == RT_TEK_ALPHA)
    {
        return alpha(p, byte);
    }
    return (byte == 0x07u) ? RT_TEK4014_BELL : RT_TEK4014_NONE;
}

int rt_tek4014_gin(RtTek4014 *p, uint8_t lead, int x, int y, uint8_t report[5])
{
    if ((p == NULL) || (report == NULL) || !p->gin)
    {
        return 0;
    }
    x = (x < 0) ? 0 : ((x > 1023) ? 1023 : x);
    y = (y < 0) ? 0 : ((y > 1023) ? 1023 : y);
    report[0] = lead;
    report[1] = (uint8_t)(0x20u | (((unsigned)x >> 5u) & 0x1Fu));
    report[2] = (uint8_t)(0x20u | ((unsigned)x & 0x1Fu));
    report[3] = (uint8_t)(0x20u | (((unsigned)y >> 5u) & 0x1Fu));
    report[4] = (uint8_t)(0x20u | ((unsigned)y & 0x1Fu));
    p->gin = false; /* vttest arms it again for every pick */
    return 5;
}

static bool lit(const RtTek4014 *p, int x, int y)
{
    return (p->dots[y][x / 8] & (0x80u >> (unsigned)(x % 8))) != 0u;
}

void rt_tek4014_paint(const RtTek4014 *p, const RtSurface *surface, RtRect area, uint32_t ink,
                      uint32_t ground)
{
    if ((p == NULL) || (surface == NULL) || (area.w <= 0) || (area.h <= 0))
    {
        return;
    }
    const RtRect clip = {0, 0, surface->width, surface->height};

    /* A pixel shows the dots under it: when the picture is made smaller, a pixel is lit when
       any dot it covers is lit, so no line or text dot is lost (Ronny, 10 December 2026: the
       grid lost most of its lines); when it is made larger, the dot under the pixel's middle. */
    for (int py = 0; py < area.h; py++)
    {
        const int top = (RT_TEK4014_HEIGHT - 1) - ((py * RT_TEK4014_HEIGHT) / area.h);
        const int bottom_end =
            (RT_TEK4014_HEIGHT - 1) - ((((py + 1) * RT_TEK4014_HEIGHT) / area.h) - 1);
        const int y_last = (bottom_end < top) ? bottom_end : top;
        int start = 0;
        bool on = false;

        for (int px = 0; px <= area.w; px++)
        {
            bool now = false;

            if (px < area.w)
            {
                const int x0 = (px * RT_TEK4014_WIDTH) / area.w;
                int x1 = ((px + 1) * RT_TEK4014_WIDTH) / area.w;

                x1 = (x1 > x0) ? x1 : (x0 + 1);
                for (int y = y_last; (y <= top) && !now; y++)
                {
                    for (int x = x0; (x < x1) && !now; x++)
                    {
                        now = lit(p, x, y);
                    }
                }
            }
            if ((px > 0) && ((px == area.w) || (now != on)))
            {
                rt_draw_fill(surface, (RtRect){area.x + start, area.y + py, px - start, 1}, clip,
                             on ? ink : ground);
                start = px;
            }
            on = now;
        }
    }
}

bool rt_tek4014_unit_at(RtRect area, int px, int py, int *x, int *y)
{
    if ((x == NULL) || (y == NULL) || (area.w <= 0) || (area.h <= 0) || (px < area.x) ||
        (py < area.y) || (px >= (area.x + area.w)) || (py >= (area.y + area.h)))
    {
        return false;
    }
    *x = (((2 * (px - area.x)) + 1) * RT_TEK4014_WIDTH) / (2 * area.w);
    *y = (RT_TEK4014_HEIGHT - 1) - ((((2 * (py - area.y)) + 1) * RT_TEK4014_HEIGHT) / (2 * area.h));
    return true;
}
