/*
 * board_sd.h - is a card in the microSD socket of the RP2350pc, and what is it. Read only: the
 * card is asked who it is and how big it is, nothing is read from or written to its blocks.
 * Files go on the USB stick (Ronny, 7 December 2026); this is for the Hardware page.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef BOARD_SD_H
#define BOARD_SD_H

#include <stdbool.h>
#include <stdint.h>

/** What the card said. */
typedef struct
{
    bool present;        /**< a card answered CMD0 */
    bool ready;          /**< it finished its start (ACMD41) */
    bool high_capacity;  /**< SDHC or SDXC (OCR bit 30, CCS) */
    uint64_t bytes;      /**< size from the CSD register; 0 when not read */
    uint8_t maker;       /**< CID manufacturer id */
    char oem[3];         /**< CID OEM id, two characters */
    char name[6];        /**< CID product name, five characters */
    uint8_t revision;    /**< CID product revision, n.m as one byte */
    uint32_t serial;     /**< CID serial number */
    uint16_t year;       /**< CID date made */
    uint8_t month;
    char failed[32];     /**< the step that did not answer, when !ready; empty otherwise */
} BoardSd;

/**
 * @brief Ask the card. Takes a few milliseconds with no card, up to a second with one.
 *        Core 0 only; uses SPI1 on GPIO9 (CS), 10 (clock), 11 (to card), 24 (from card).
 * @param out Gets what the card said.
 */
void board_sd_probe(BoardSd *out);

#endif
