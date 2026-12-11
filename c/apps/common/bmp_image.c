/*
 * bmp_image.c - a BMP picture file shown on a 1-bit screen: shrunk to fit, dithered
 * (bmp_image.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The file layout is Microsoft's BITMAPFILEHEADER (14 bytes) and BITMAPINFOHEADER (40 bytes, or
 * a longer V4/V5 header that starts the same way), little-endian; rows padded to 4 bytes and
 * stored from the bottom unless the height is negative.
 */
#include "bmp_image.h"

#include <string.h>

#define FILE_HEADER 14u
#define BI_RGB       0u
#define BI_BITFIELDS 3u

static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8u) | ((uint32_t)p[2] << 16u) |
           ((uint32_t)p[3] << 24u);
}

static uint16_t get16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (p[1] << 8u));
}

/* Grey of a colour, 0..255, with the weights of ITU-R BT.601 (0.299, 0.587, 0.114) scaled to
   1024: 306, 601, 117. */
static uint8_t grey_of(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint8_t)(((306u * r) + (601u * g) + (117u * b)) >> 10u);
}

static bool read_all(const BmpImage *image, uint32_t offset, uint8_t *out, size_t length)
{
    return image->read(image->context, offset, out, length) == (long)length;
}

int bmp_image_open(BmpImage *image, BmpImageRead read, void *context)
{
    uint8_t head[FILE_HEADER + 40u];
    uint8_t colours[256u * 4u];

    if ((image == NULL) || (read == NULL))
    {
        return -1;
    }
    memset(image, 0, sizeof *image);
    image->read = read;
    image->context = context;
    if (!read_all(image, 0u, head, sizeof head) || (head[0] != 'B') || (head[1] != 'M'))
    {
        return -1;
    }
    const uint8_t *const info = &head[FILE_HEADER];
    const uint32_t info_size = get32(&info[0]);
    const int32_t width = (int32_t)get32(&info[4]);
    const int32_t height = (int32_t)get32(&info[8]);
    const uint32_t compression = get32(&info[16]);
    uint32_t used = get32(&info[32]);

    image->bits = get16(&info[14]);
    image->data_offset = get32(&head[10]);
    if ((info_size < 40u) || (width <= 0) || (width > BMP_IMAGE_MAX_WIDTH) || (height == 0) ||
        (height < -100000) || (get16(&info[12]) != 1u))
    {
        return -1;
    }
    /* BI_BITFIELDS with 32 bits: the usual masks (X8R8G8B8) are taken as they are. */
    if ((compression != BI_RGB) && !((compression == BI_BITFIELDS) && (image->bits == 32)))
    {
        return -1; /* RLE, JPEG or PNG inside: not read */
    }
    if ((image->bits != 1) && (image->bits != 4) && (image->bits != 8) && (image->bits != 24) &&
        (image->bits != 32))
    {
        return -1;
    }
    image->width = (int)width;
    image->top_down = height < 0;
    image->height = image->top_down ? (int)-height : (int)height;
    image->row_bytes = ((((uint32_t)image->width * (uint32_t)image->bits) + 31u) / 32u) * 4u;
    if (image->bits <= 8)
    {
        const uint32_t most = 1u << (uint32_t)image->bits;

        used = ((used == 0u) || (used > most)) ? most : used;
        if (!read_all(image, FILE_HEADER + info_size, colours, (size_t)used * 4u))
        {
            return -1;
        }
        for (uint32_t i = 0u; i < used; i++)
        {
            /* stored blue, green, red, 0 */
            image->grey[i] = grey_of(colours[(4u * i) + 2u], colours[(4u * i) + 1u],
                                     colours[4u * i]);
        }
        image->lit_index = (image->grey[1] > image->grey[0]) ? 1 : 0;
    }
    return 0;
}

/* Grey of source pixel x of a stored row. */
static uint8_t pixel_grey(const BmpImage *image, const uint8_t *row, int x)
{
    const uint32_t ux = (uint32_t)x;

    switch (image->bits)
    {
    case 1:
        return image->grey[(row[ux >> 3u] >> (7u - (ux & 7u))) & 1u];
    case 4:
        return image->grey[(row[ux >> 1u] >> (((ux & 1u) != 0u) ? 0u : 4u)) & 0x0Fu];
    case 8:
        return image->grey[row[ux]];
    case 24:
        return grey_of(row[(3u * ux) + 2u], row[(3u * ux) + 1u], row[3u * ux]);
    default:
        return grey_of(row[(4u * ux) + 2u], row[(4u * ux) + 1u], row[4u * ux]);
    }
}

/* One output row from source rows y0 .. y1 - 1 and columns mapped onto out_w: the grey of each
   output pixel is the mean of the source pixels it covers (a box shrink). */
static int sum_rows(const BmpImage *image, BmpImageWork *work, int y0, int y1, int out_w)
{
    memset(work->sum, 0, (size_t)out_w * sizeof work->sum[0]);
    memset(work->count, 0, (size_t)out_w * sizeof work->count[0]);
    for (int y = y0; y < y1; y++)
    {
        const int stored = image->top_down ? y : (image->height - 1 - y);

        if (!read_all(image, image->data_offset + ((uint32_t)stored * image->row_bytes),
                      work->row, image->row_bytes))
        {
            return -1;
        }
        for (int x = 0; x < image->width; x++)
        {
            const int ox = (int)(((int64_t)x * out_w) / image->width);

            work->sum[ox] += pixel_grey(image, work->row, x);
            work->count[ox]++;
        }
    }
    return 0;
}

int bmp_image_draw(const BmpImage *image, BmpImageWork *work, uint8_t *out, int width,
                   int height, size_t stride)
{
    if ((image == NULL) || (work == NULL) || (out == NULL) || (width <= 0) ||
        (width > BMP_IMAGE_MAX_OUT) || (height <= 0) || (image->width <= 0))
    {
        return -1;
    }
    /* The size drawn: the picture's own when it fits, else shrunk keeping its shape. */
    int out_w = image->width;
    int out_h = image->height;

    if ((out_w > width) || (out_h > height))
    {
        if (((int64_t)image->width * height) > ((int64_t)image->height * width))
        {
            out_w = width;
            out_h = (int)(((int64_t)image->height * width) / image->width);
        }
        else
        {
            out_h = height;
            out_w = (int)(((int64_t)image->width * height) / image->height);
        }
        out_w = (out_w < 1) ? 1 : out_w;
        out_h = (out_h < 1) ? 1 : out_h;
    }
    const int left = (width - out_w) / 2;
    const int top = (height - out_h) / 2;
    const bool dither = image->bits != 1;

    memset(work->error, 0, sizeof work->error);
    for (int oy = 0; oy < out_h; oy++)
    {
        const int y0 = (int)(((int64_t)oy * image->height) / out_h);
        int y1 = (int)(((int64_t)(oy + 1) * image->height) / out_h);

        y1 = (y1 <= y0) ? (y0 + 1) : y1;
        if (sum_rows(image, work, y0, y1, out_w) != 0)
        {
            return -1;
        }
        int16_t *const now = work->error[oy & 1];
        int16_t *const next = work->error[(oy + 1) & 1];
        uint8_t *const line = &out[(size_t)(top + oy) * stride];

        memset(next, 0, sizeof work->error[0]);
        for (int ox = 0; ox < out_w; ox++)
        {
            const int mean = (work->count[ox] > 0u) ? (int)(work->sum[ox] / work->count[ox]) : 0;
            bool lit = false;

            if (dither)
            {
                /* Floyd-Steinberg: the error of each pixel goes 7/16 right, 3/16 down left,
                   5/16 down, 1/16 down right (index + 1: error[] has room on both sides). */
                const int want = mean + now[ox + 1];

                lit = want >= 128;
                const int err = want - (lit ? 255 : 0);

                now[ox + 2] = (int16_t)(now[ox + 2] + ((err * 7) / 16));
                next[ox] = (int16_t)(next[ox] + ((err * 3) / 16));
                next[ox + 1] = (int16_t)(next[ox + 1] + ((err * 5) / 16));
                next[ox + 2] = (int16_t)(next[ox + 2] + (err / 16));
            }
            else
            {
                /* 1 bit: lit where most of the covered pixels are the lit colour */
                const int lit_grey = image->grey[image->lit_index];
                const int dark_grey = image->grey[1 - image->lit_index];

                lit = (mean * 2) > (lit_grey + dark_grey);
            }
            const uint32_t px = (uint32_t)(left + ox);

            if (lit)
            {
                line[px >> 3u] = (uint8_t)(line[px >> 3u] | (0x80u >> (px & 7u)));
            }
        }
    }
    return 0;
}
