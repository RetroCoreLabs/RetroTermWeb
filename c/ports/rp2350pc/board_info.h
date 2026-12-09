/*
 * board_info.h - the hardware of the RP2350pc as lines for the F12 menu's Hardware page and the
 * log: chip and its version, clock, memory, PSRAM, the stack guards, board id and build.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef BOARD_INFO_H
#define BOARD_INFO_H

#define BOARD_INFO_LINES 12
#define BOARD_INFO_LEN   72

/**
 * @brief Make the lines, each also logged. Call on core 0 after board_psram_start.
 * @param lines Gets the lines.
 * @return The number of lines.
 */
int board_info(char lines[BOARD_INFO_LINES][BOARD_INFO_LEN + 1]);

#endif
