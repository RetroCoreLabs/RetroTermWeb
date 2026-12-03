/*
 * draw.c - rectangles and glyphs on a surface.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "draw_internal.h"

#include <string.h>

#define PIXEL_BYTES 4u

static RtRect both(RtRect a, RtRect b)
{
    const int right = ((a.x + a.w) < (b.x + b.w)) ? a.x + a.w : b.x + b.w;
    const int bottom = ((a.y + a.h) < (b.y + b.h)) ? a.y + a.h : b.y + b.h;
    RtRect r = {.x = (a.x > b.x) ? a.x : b.x, .y = (a.y > b.y) ? a.y : b.y};

    r.w = right - r.x;
    r.h = bottom - r.y;
    return r;
}

/* The four bytes of a pixel. memcpy: the caller's pixels need no alignment. */
static void pixel_bytes(const RtSurface *s, uint32_t color, uint8_t bytes[PIXEL_BYTES])
{
    if (s->format == RT_PIXEL_ARGB32)
    {
        memcpy(bytes, &color, PIXEL_BYTES);
        return;
    }
    bytes[0] = (uint8_t)(color >> 16u);
    bytes[1] = (uint8_t)(color >> 8u);
    bytes[2] = (uint8_t)color;
    bytes[3] = (uint8_t)(color >> 24u);
}

void rt_draw_fill(const RtSurface *s, RtRect rect, RtRect clip, uint32_t color)
{
    const RtRect r = both(rect, clip);
    uint8_t bytes[PIXEL_BYTES];

    pixel_bytes(s, color, bytes);
    for (int y = r.y; y < (r.y + r.h); y++)
    {
        uint8_t *at = (uint8_t *)s->pixels + ((size_t)y * s->stride);

        for (int x = r.x; x < (r.x + r.w); x++)
        {
            memcpy(&at[(size_t)x * PIXEL_BYTES], bytes, PIXEL_BYTES);
        }
    }
}

void rt_draw_glyph(const RtSurface *s, const RtGlyphDraw *g, int x, int y, RtRect clip,
                   uint32_t color)
{
    for (int row = 0; row < g->height; row++)
    {
        int col = 0;

        while (col < RT_FONT_WIDTH)
        {
            int run = 0;

            while (((col + run) < RT_FONT_WIDTH) &&
                   (((g->rows[row] >> (RT_FONT_WIDTH - 1 - col - run)) & 1) != 0))
            {
                run++;
            }
            if (run > 0)
            {
                const RtRect r = {x + (col * g->scale_x) + g->advance, y + (row * g->scale_y),
                                  run * g->scale_x, g->scale_y};

                rt_draw_fill(s, r, clip, color);
            }
            col += run + 1;
        }
    }
}

bool rt_draw_fits(const RtSurface *s, int width, int height)
{
    return (s->pixels != NULL) && (s->width >= width) && (s->height >= height) &&
           ((s->stride / PIXEL_BYTES) >= (size_t)s->width);
}
