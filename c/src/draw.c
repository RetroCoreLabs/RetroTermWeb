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

/* Bits of one pixel of a format: 32 for the 4-byte ones. */
static unsigned bits_per_pixel(RtPixelFormat format)
{
    switch (format)
    {
    case RT_PIXEL_MONO1:
        return 1u;
    case RT_PIXEL_GREY2:
        return 2u;
    case RT_PIXEL_ARGB32:
        /* fall through */
    case RT_PIXEL_RGBA_BYTES:
        /* fall through */
    default:
        return PIXEL_BYTES * 8u;
    }
}

/* The level of a colour in a packed format, from its brightness (rt_render.h, RtPixelFormat). */
static unsigned packed_level(RtPixelFormat format, uint32_t color)
{
    const unsigned y = ((77u * ((color >> 16u) & 0xFFu)) + (150u * ((color >> 8u) & 0xFFu)) +
                        (29u * (color & 0xFFu))) >>
                       8u;

    return (format == RT_PIXEL_MONO1) ? ((y >= 128u) ? 1u : 0u) : (y >> 6u);
}

/* A rectangle (already clipped) in a packed format: each pixel's bits set in its byte. */
static void fill_packed(const RtSurface *s, RtRect r, uint32_t color)
{
    const unsigned bits = bits_per_pixel(s->format);
    const unsigned per_byte = 8u / bits;
    const unsigned mask = (1u << bits) - 1u;
    const unsigned level = packed_level(s->format, color);

    for (int y = r.y; y < (r.y + r.h); y++)
    {
        uint8_t *at = (uint8_t *)s->pixels + ((size_t)y * s->stride);

        for (int x = r.x; x < (r.x + r.w); x++)
        {
            const unsigned shift = (8u - bits) - (((unsigned)x % per_byte) * bits);
            uint8_t *byte = &at[(unsigned)x / per_byte];

            *byte = (uint8_t)((*byte & ~(mask << shift)) | (level << shift));
        }
    }
}

void rt_draw_fill(const RtSurface *s, RtRect rect, RtRect clip, uint32_t color)
{
    const RtRect r = both(rect, clip);
    uint8_t bytes[PIXEL_BYTES];

    if ((s->format == RT_PIXEL_MONO1) || (s->format == RT_PIXEL_GREY2))
    {
        fill_packed(s, r, color);
        return;
    }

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
           (((s->stride * 8u) / bits_per_pixel(s->format)) >= (size_t)s->width);
}
