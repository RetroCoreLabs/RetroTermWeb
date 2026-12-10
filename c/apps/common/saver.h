/*
 * saver.h - the screen saver of ndtermx and the RP2350pc board: falling trails of letters and
 * digits, after Ronny's own JavaScript on https://www.hackercorp.no/ (matrix.js, animate.js).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Win+Space starts it (Ronny, 11 December 2026: an easter egg; more savers may come later as a
 * choice). It fills a text screen of its own, which the program draws as it draws the
 * terminal (rt_render_paint), so it needs no drawing code of its own.
 */
#ifndef SAVER_H
#define SAVER_H

#include <stdbool.h>
#include <stdint.h>

#include "retroterm/rt_screen.h"

/** State of the saver. */
typedef struct
{
    bool on;                /**< it runs: the program shows saver_screen, not the terminal */
    int cols;               /**< text columns of the screen it fills */
    int rows;               /**< text rows */
    int y[RT_MAX_COLS];     /**< each trail's row below its head, as matrix.js keeps it */
    uint32_t seed;          /**< the random numbers */
    uint64_t next_ms;       /**< when the next step is due */
    uint32_t steps;         /**< steps made, for the screen's version numbers */
} Saver;

/**
 * @brief Start it.
 * @param saver  The saver.
 * @param cols   Text columns (the terminal's, 80).
 * @param rows   Text rows.
 * @param now_ms Clock.
 */
void saver_start(Saver *saver, int cols, int rows, uint64_t now_ms);

/**
 * @brief Stop it; the program shows the terminal again (copy it in full: the saver's screen was
 *        in its place).
 * @param saver The saver.
 */
void saver_stop(Saver *saver);

/**
 * @brief Make a step when one is due.
 * @param saver  The saver.
 * @param now_ms Clock.
 * @return true when a step was made: fill the screen again with saver_screen.
 */
bool saver_tick(Saver *saver, uint64_t now_ms);

/**
 * @brief Fill a text screen with the saver's picture: the head of each trail in reverse, the
 *        rest thinning out towards the tail.
 * @param saver  The saver.
 * @param screen Filled; its model, rows and cols are set, and every row's version moves on so
 *               rt_render_paint draws it all.
 * @param model  The terminal's model (the font it is drawn in).
 */
void saver_screen(const Saver *saver, RtScreen *screen, RtModel model);

#endif
