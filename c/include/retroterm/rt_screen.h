/*
 * rt_screen.h - a copy of the screen, for drawing it outside the lock of the terminal.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * No operating system, no drawing, no memory allocation. The caller owns the RtScreen. Only
 * rt_term_copy reads the terminal; a caller with more than one thread calls it under the lock that
 * it holds for rt_term_feed, and reads the copy without it.
 */
#ifndef RT_SCREEN_H
#define RT_SCREEN_H

#include "retroterm/rt_term.h"

/** Copy of a terminal's screen. Set it to zero before its first use, and for another terminal. */
typedef struct
{
    uint32_t version;                  /**< of the terminal; 0: nothing copied yet */
    uint32_t row_version[RT_MAX_ROWS]; /**< of each row */
    RtModel model;
    int rows;
    int cols;
    RtState state;
    RtLampState lamps[RT_LAMPS];
    RtLineSize sizes[RT_MAX_ROWS];
    RtCell cells[RT_MAX_ROWS][RT_MAX_COLS]; /**< rows and cols of them are the screen */
} RtScreen;

/**
 * @brief Bring a copy up to date. Only the rows that changed are copied.
 * @param term   Terminal.
 * @param screen Copy.
 * @return true when anything changed.
 */
bool rt_term_copy(const RtTerm *term, RtScreen *screen);

#endif
