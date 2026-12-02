/*
 * screen.c - a copy of the screen, for drawing it outside the lock of the terminal.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "retroterm/rt_screen.h"

#include <string.h>

#include "term_internal.h"

bool rt_term_copy(const RtTerm *term, RtScreen *screen)
{
    if (screen->version == term->version)
    {
        return false;
    }
    screen->version = term->version;
    screen->model = term->model;
    screen->rows = term->rows;
    screen->cols = term->cols;
    rt_term_state(term, &screen->state);
    memcpy(screen->lamps, term->lamps, sizeof screen->lamps);
    for (int row = 0; row < term->rows; row++)
    {
        if (screen->row_version[row] != term->row_version[row])
        {
            screen->row_version[row] = term->row_version[row];
            screen->sizes[row] = term->sizes[term->screen][row];
            memcpy(screen->cells[row], term->screens[term->screen][row],
                   sizeof screen->cells[row]);
        }
    }
    return true;
}
