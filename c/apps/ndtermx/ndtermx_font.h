/*
 * ndtermx_font.h - the font of the key labels, DejaVu Sans, built into ndtermx as bytes by
 * c/apps/CMakeLists.txt from c/apps/ndtermx/fonts/DejaVuSans.ttf (licence beside it).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef NDTERMX_FONT_H
#define NDTERMX_FONT_H

#include <stddef.h>
#include <stdint.h>

extern const uint8_t g_ndtermx_font[];   /**< the font file */
extern const size_t g_ndtermx_font_size; /**< its size in bytes */

#endif
