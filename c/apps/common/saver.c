/*
 * saver.c - the screen saver (saver.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The numbers are those of matrix.js and animate.js on https://www.hackercorp.no/ (read
 * 11 December 2026): a trail of TAIL_SIZE 16 characters per column, the characters a-z and 0-9
 * picked again at every step; a column starts at floor(random * rows - 2/3 * rows); each step
 * moves it one row down, and past rows + 16 it starts again at -floor(random * MAX_V_DELAY 8);
 * a step every 7th animation frame (FRAME_SKIP 6), about 8.6 a second at 60 Hz. The page draws
 * trail cell c with opacity (c + 1) / 16, the head (c = 15) the brightest; a screen of lit and
 * dark pixels shows cell c where a fixed 4 x 4 pattern lets (c + 1) of 16 cells through, and
 * the head in reverse. The page leaves a gap of 10 pixels beside each 8-pixel character: here
 * every other text column.
 */
#include "saver.h"

#include <string.h>

#include "logo_nd.h"

#define TAIL_SIZE   16
#define MAX_V_DELAY 8
#define STEP_MS     116u /* 7 frames at 60 Hz */
#define LOGO_STEP_MS 40u /* the logo: 25 steps a second */
#define LOGO_SPEED   2   /* pixels a step, across and down */

/* The page's characters (matrix.js buildValidCharacters). */
static const char k_chars[] = "abcdefghijklmnopqrstuvwxyz0123456789";

// clang-format off
/* 4 x 4 ordered dither thresholds 0-15: a cell shows when its trail level is above it. */
static const uint8_t k_pattern[4][4] = {
    { 0,  8,  2, 10},
    {12,  4, 14,  6},
    { 3, 11,  1,  9},
    {15,  7, 13,  5},
};
// clang-format on

/* xorshift32: small, and the same picture for the same seed. */
static uint32_t next_random(uint32_t *seed)
{
    uint32_t x = (*seed != 0u) ? *seed : 0x2545F491u;

    x ^= x << 13u;
    x ^= x >> 17u;
    x ^= x << 5u;
    *seed = x;
    return x;
}

/* A whole number 0 .. n-1. */
static int random_below(uint32_t *seed, int n)
{
    return (n > 0) ? (int)(next_random(seed) % (uint32_t)n) : 0;
}

void saver_start(Saver *saver, int kind, int cols, int rows, int width, int height,
                 uint64_t now_ms)
{
    if (saver == NULL)
    {
        return;
    }
    const uint32_t seed = (uint32_t)now_ms ^ 0x9E3779B9u;

    memset(saver, 0, sizeof *saver);
    saver->on = true;
    saver->kind = (kind == SAVER_LOGO) ? SAVER_LOGO : SAVER_MATRIX;
    saver->width = width;
    saver->height = height;
    /* the logo starts at a place of the random numbers, going down to the right */
    saver->logo_x = (width > LOGO_ND_WIDTH) ? (int)(seed % (uint32_t)(width - LOGO_ND_WIDTH)) : 0;
    saver->logo_y =
        (height > LOGO_ND_HEIGHT) ? (int)((seed >> 12u) % (uint32_t)(height - LOGO_ND_HEIGHT)) : 0;
    saver->logo_dx = LOGO_SPEED;
    saver->logo_dy = LOGO_SPEED;
    saver->cols = (cols > RT_MAX_COLS) ? RT_MAX_COLS : ((cols < 1) ? 1 : cols);
    saver->rows = (rows > RT_MAX_ROWS) ? RT_MAX_ROWS : ((rows < 1) ? 1 : rows);
    saver->seed = seed;
    for (int c = 0; c < saver->cols; c++)
    {
        /* floor(random * rows - 2/3 * rows): most trails start above the screen */
        saver->y[c] = random_below(&saver->seed, saver->rows) - ((2 * saver->rows) / 3);
    }
    saver->next_ms = now_ms;
}

void saver_stop(Saver *saver)
{
    if (saver != NULL)
    {
        saver->on = false;
    }
}

bool saver_tick(Saver *saver, uint64_t now_ms)
{
    if ((saver == NULL) || !saver->on || (now_ms < saver->next_ms))
    {
        return false;
    }
    saver->steps++;
    if (saver->kind == SAVER_LOGO)
    {
        /* a side, the top or the bottom turns that part of its move round */
        const int right = saver->width - LOGO_ND_WIDTH;
        const int bottom = saver->height - LOGO_ND_HEIGHT;

        saver->next_ms = now_ms + LOGO_STEP_MS;
        saver->logo_x += saver->logo_dx;
        saver->logo_y += saver->logo_dy;
        if ((saver->logo_x <= 0) || (saver->logo_x >= right))
        {
            saver->logo_x = (saver->logo_x <= 0) ? 0 : ((right > 0) ? right : 0);
            saver->logo_dx = -saver->logo_dx;
        }
        if ((saver->logo_y <= 0) || (saver->logo_y >= bottom))
        {
            saver->logo_y = (saver->logo_y <= 0) ? 0 : ((bottom > 0) ? bottom : 0);
            saver->logo_dy = -saver->logo_dy;
        }
        return true;
    }
    saver->next_ms = now_ms + STEP_MS;
    for (int c = 0; c < saver->cols; c++)
    {
        int y = saver->y[c] + 1;

        if (y > (saver->rows + TAIL_SIZE))
        {
            y = -random_below(&saver->seed, MAX_V_DELAY);
        }
        saver->y[c] = y;
    }
    return true;
}

void saver_screen(const Saver *saver, RtScreen *screen, RtModel model)
{
    if ((saver == NULL) || (screen == NULL))
    {
        return;
    }
    uint32_t seed = saver->seed ^ saver->steps; /* new characters at every step */

    screen->model = model;
    screen->rows = saver->rows;
    screen->cols = saver->cols;
    screen->version++;
    memset(&screen->state, 0, sizeof screen->state);
    screen->state.video_on = true; /* 0 is the TDV's screen off (STX/ETX, 2215 8.4) */
    screen->state.cursor_visible = false;
    for (int r = 0; r < saver->rows; r++)
    {
        screen->sizes[r] = RT_LINE_SINGLE;
        screen->row_version[r]++;
        memset(screen->cells[r], 0, sizeof screen->cells[r]);
        for (int c = 0; c < saver->cols; c++)
        {
            screen->cells[r][c].codepoint = ' ';
            screen->cells[r][c].tdv_char = ' ';
        }
    }
    for (int c = 0; c < saver->cols; c += 2) /* the page's gap beside each character */
    {
        for (int t = 0; t < TAIL_SIZE; t++)
        {
            /* matrix.js draws trail cell t at row y + t - TAIL_SIZE; t = 15 is the head */
            const int r = saver->y[c] + t - TAIL_SIZE;
            const char ch = k_chars[random_below(&seed, (int)sizeof k_chars - 1)];

            if ((r < 0) || (r >= saver->rows) || (t < k_pattern[r & 3][(c / 2) & 3]))
            {
                continue; /* off the screen, or thinned out at this level */
            }
            RtCell *const cell = &screen->cells[r][c];

            cell->codepoint = (uint32_t)(uint8_t)ch;
            cell->tdv_char = (uint8_t)ch;
            cell->attrs = (t == (TAIL_SIZE - 1)) ? (uint16_t)RT_ATTR_REVERSE : 0u;
        }
    }
}

void saver_logo_row(const Saver *saver, int y, uint8_t *row, int row_bytes)
{
    if ((saver == NULL) || (row == NULL) || (saver->kind != SAVER_LOGO))
    {
        return;
    }
    const int line = y - saver->logo_y;

    if ((line < 0) || (line >= LOGO_ND_HEIGHT))
    {
        return;
    }
    const uint8_t *const bits = &g_logo_nd_bits[line * LOGO_ND_ROW_BYTES];

    for (int x = 0; x < LOGO_ND_WIDTH; x++)
    {
        const int px = saver->logo_x + x;

        if (((bits[x >> 3] & (0x80u >> (x & 7))) != 0u) && (px >= 0) && ((px >> 3) < row_bytes))
        {
            row[px >> 3] |= (uint8_t)(0x80u >> (px & 7));
        }
    }
}
