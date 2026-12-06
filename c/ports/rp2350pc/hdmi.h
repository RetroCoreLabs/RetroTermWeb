/*
 * hdmi.h - 640 x 480 at 60 Hz on the RP2350pc's HDMI socket from a 1-bit picture in RAM, through
 * the RP2350's HSTX block (PLAN.md phase 9, c/docs/rp2350pc/port-analysis.md).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef HDMI_H
#define HDMI_H

#include <stdint.h>

#define HDMI_WIDTH       640
#define HDMI_HEIGHT      480
#define HDMI_STRIDE      (HDMI_WIDTH / 8) /**< bytes of a row of the 1-bit picture */

/** HSTX bit rate is two bits per clk_hstx cycle; 640 x 480 at 60 Hz needs 252 Mbit/s, so the
 *  system clock (which the SDK also gives the HSTX) must be this; set before hdmi_start. */
#define HDMI_SYS_CLOCK_KHZ 126000u

/**
 * @brief Start sending the picture; from then on it is read 60 times a second by DMA.
 * @param picture    HDMI_STRIDE * HDMI_HEIGHT bytes, 1 bit a pixel, leftmost pixel in the highest
 *                   bit of a byte (RT_PIXEL_MONO1); kept, not owned. Draw into it at any time.
 * @param foreground The colour of a 1 bit, 0xRRGGBB; a 0 bit is black.
 */
void hdmi_start(const uint8_t *picture, uint32_t foreground);

/**
 * @brief Frames sent since hdmi_start: it counts up 60 a second while the DMA runs.
 * @return The count.
 */
uint32_t hdmi_frames(void);

/**
 * @brief The HSTX FIFO status register (RP2350 datasheet, HSTX_FIFO STAT): bit WOF is set when
 *        a write found the FIFO full, and is cleared by this call.
 * @return The register as read.
 */
uint32_t hdmi_fifo_status(void);

#endif
