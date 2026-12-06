/*
 * screen_view.h - the picture of the terminal screen in ndtermx, drawn without SDL: a copy of
 * the session's terminal, the look and colours of the settings, and the pixels, drawn as many
 * whole times larger (k) as the window code asks. The window code shows the pixels: main.c with
 * SDL, later the RP2350pc build.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef SCREEN_VIEW_H
#define SCREEN_VIEW_H

#include <stdbool.h>
#include <stdint.h>

#include "app.h"
#include "retroterm/rt_colours.h"
#include "retroterm/rt_render.h"
#include "retroterm/rt_screen.h"

/** The screen picture. Zero it, then screen_view_resize. */
typedef struct
{
    RtScreen screen;   /**< copy of the session's terminal at the last paint */
    RtPainter painter; /**< what is drawn already: only changes are drawn again */
    RtLook look;       /**< the model's look with the colours of the settings, at scale 1 */
    RtColours colours; /**< the colours the screen was last drawn in */
    RtSurface surface; /**< room for the largest screen (132 columns of a VT100) times k */
    int k;             /**< the screen is drawn this many times larger than the picture */
} ScreenView;

/**
 * @brief Take the look and colours of the model and colours in the settings in use.
 * @param view The picture.
 * @param app  The program.
 */
void screen_view_look(ScreenView *view, const App *app);

/**
 * @brief Make the pixels for a scale k, drawn all again at the next paint.
 * @param view The picture; its old pixels are freed.
 * @param k    1 to 4.
 * @return true, or false without memory (the view then has no pixels).
 */
bool screen_view_resize(ScreenView *view, int k);

/**
 * @brief Tell if the next screen_view_paint draws all again: another terminal model (the session
 *        made its terminal again) or other colours. The window code clears its selection then.
 * @param view The picture.
 * @param app  The program.
 * @return true when all is drawn again.
 */
bool screen_view_is_new(const ScreenView *view, const App *app);

/**
 * @brief Copy the terminal and draw what changed. Another model or other colours draw all
 *        again, and app->model_changed is set back to false.
 * @param view      The picture.
 * @param app       The program.
 * @param selection The selected text, or NULL.
 * @param font      A host font for the cells, or NULL for the ROM font.
 * @param now_ms    Clock, for blinking.
 * @return Cells drawn (0: nothing changed), or -1 when it can not be drawn.
 */
int screen_view_paint(ScreenView *view, App *app, const RtSelection *selection,
                      const RtCellFont *font, uint32_t now_ms);

/**
 * @brief Free the pixels.
 * @param view The picture, or NULL.
 */
void screen_view_free(ScreenView *view);

#endif
