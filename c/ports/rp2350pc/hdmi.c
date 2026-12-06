/*
 * hdmi.c - HDMI (DVI signalling) from a 1-bit picture through the RP2350 HSTX block.
 *
 * Built on the pico-examples program hstx/dvi_out_hstx_encoder (BSD-3-Clause, Raspberry Pi):
 * the timing, the TMDS control symbols, the HSTX set-up and the two DMA channels that take
 * turns are from there. What differs:
 * - The picture is 1 bit a pixel. The HSTX TMDS encoder can not make a full-bright colour from
 *   one bit (it takes the bits of a lane from bit 7 down, RP2350 datasheet EXPAND_TMDS: one bit
 *   is level 128), so each line is first turned into 640 bytes of RGB332 in a line buffer, one
 *   line ahead of the screen, by a table of 256 entries x 8 pixels.
 * - The clock: the example leaves the HSTX at 125 MHz; pico-sdk 2.3.1 runs the RP2350 at
 *   150 MHz and feeds clk_hstx from clk_sys (runtime_init_clocks.c), so main sets 126 MHz
 *   (HDMI_SYS_CLOCK_KHZ): 2 bits a cycle = 252 Mbit/s, a 25.2 MHz pixel clock.
 *
 * The pins: HSTX outputs 0..7 are GPIO12..19 (RP2350 datasheet, HSTX). On the RP2350pc D0 is
 * GPIO12/13, CLK GPIO14/15, D2 GPIO16/17, D1 GPIO18/19 (c/docs/rp2350pc/hardware.md, KICAD),
 * the same order as the Pico DVI Sock the example was written for.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "hdmi.h"

#include <stdbool.h>
#include <stddef.h>

#include "hardware/dma.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/structs/bus_ctrl.h"
#include "hardware/structs/hstx_ctrl.h"
#include "hardware/structs/hstx_fifo.h"

/* TMDS control symbols (DVI 1.0, as in the example). */
#define TMDS_CTRL_00 0x354u
#define TMDS_CTRL_01 0x0abu
#define TMDS_CTRL_10 0x154u
#define TMDS_CTRL_11 0x2abu
#define SYNC_V0_H0   (TMDS_CTRL_00 | (TMDS_CTRL_00 << 10u) | (TMDS_CTRL_00 << 20u))
#define SYNC_V0_H1   (TMDS_CTRL_01 | (TMDS_CTRL_00 << 10u) | (TMDS_CTRL_00 << 20u))
#define SYNC_V1_H0   (TMDS_CTRL_10 | (TMDS_CTRL_00 << 10u) | (TMDS_CTRL_00 << 20u))
#define SYNC_V1_H1   (TMDS_CTRL_11 | (TMDS_CTRL_00 << 10u) | (TMDS_CTRL_00 << 20u))

/* 640 x 480 at 60 Hz, both syncs low (the example's numbers). */
#define H_FRONT_PORCH 16u
#define H_SYNC_WIDTH  96u
#define H_BACK_PORCH  48u
#define V_FRONT_PORCH 10u
#define V_SYNC_WIDTH  2u
#define V_BACK_PORCH  33u
#define V_TOTAL_LINES (V_FRONT_PORCH + V_SYNC_WIDTH + V_BACK_PORCH + HDMI_HEIGHT)
#define V_FIRST_ACTIVE (V_TOTAL_LINES - HDMI_HEIGHT)

#define HSTX_CMD_RAW_REPEAT (0x1u << 12u)
#define HSTX_CMD_TMDS       (0x2u << 12u)
#define HSTX_CMD_NOP        (0xfu << 12u)

#define DMACH_PING 0u
#define DMACH_PONG 1u

static const uint32_t s_vblank_vsync_off[] = {
    HSTX_CMD_RAW_REPEAT | H_FRONT_PORCH, SYNC_V1_H1, HSTX_CMD_RAW_REPEAT | H_SYNC_WIDTH,
    SYNC_V1_H0, HSTX_CMD_RAW_REPEAT | (H_BACK_PORCH + HDMI_WIDTH), SYNC_V1_H1, HSTX_CMD_NOP};

static const uint32_t s_vblank_vsync_on[] = {
    HSTX_CMD_RAW_REPEAT | H_FRONT_PORCH, SYNC_V0_H1, HSTX_CMD_RAW_REPEAT | H_SYNC_WIDTH,
    SYNC_V0_H0, HSTX_CMD_RAW_REPEAT | (H_BACK_PORCH + HDMI_WIDTH), SYNC_V0_H1, HSTX_CMD_NOP};

static const uint32_t s_vactive[] = {
    HSTX_CMD_RAW_REPEAT | H_FRONT_PORCH, SYNC_V1_H1, HSTX_CMD_NOP,
    HSTX_CMD_RAW_REPEAT | H_SYNC_WIDTH,  SYNC_V1_H0, HSTX_CMD_NOP,
    HSTX_CMD_RAW_REPEAT | H_BACK_PORCH,  SYNC_V1_H1, HSTX_CMD_TMDS | HDMI_WIDTH};

static const uint8_t *s_picture;
/* 8 RGB332 pixels for each byte of the picture, as two words (little endian: pixel 0 first). */
static uint32_t s_expand[256][2];
/* Two line buffers: one is being sent while the next line is made in the other. Each holds the
 * active line's command list (s_vactive) and then its 640 RGB332 pixels, so that a line is ONE
 * DMA transfer. The example sends the command list and the pixels as two transfers; then the
 * interrupt has only the few microseconds of the command list to reload the channel that
 * finished, and with USB serial running beside it (same interrupt priority) it was late: the
 * channel restarted from stale addresses, the board counted about 207 frames a second instead
 * of 60 (measured 6 December 2026) and the monitor showed nothing. With one transfer a line it
 * has a whole line, about 30 microseconds. */
#define VACTIVE_WORDS (sizeof s_vactive / sizeof s_vactive[0])
#define LINE_WORDS    (VACTIVE_WORDS + (HDMI_WIDTH / 4u))
static uint32_t s_line[2][LINE_WORDS];
static bool s_pong;
static uint32_t s_scanline = 2u;
static volatile uint32_t s_frames; /* written in the DMA interrupt, read by main */

/* RGB332 as the example sets up the lanes: bits 7:5, 4:2 and 1:0 go to TMDS lanes 2, 1, 0. Lane 1
 * is green; lanes 2 and 0 are red and blue (the example names them so; not checked on a screen). */
static uint8_t rgb332(uint32_t rgb)
{
    const uint32_t r = (rgb >> 16u) & 0xFFu;
    const uint32_t g = (rgb >> 8u) & 0xFFu;
    const uint32_t b = rgb & 0xFFu;

    return (uint8_t)((r & 0xE0u) | ((g & 0xE0u) >> 3u) | ((b & 0xC0u) >> 6u));
}

/* Line y of the picture into a line buffer. */
static void __scratch_x("") expand_line(uint32_t y, uint32_t *line)
{
    const uint8_t *in = &s_picture[y * HDMI_STRIDE];
    uint32_t *const out = &line[VACTIVE_WORDS];

    for (uint32_t i = 0u; i < HDMI_STRIDE; i++)
    {
        out[(2u * i)] = s_expand[in[i]][0];
        out[(2u * i) + 1u] = s_expand[in[i]][1];
    }
}

/* A DMA channel finished: give it the line after the one the other channel is sending now.
 * An active line y is made into buffer y & 1 here; the other buffer is being sent. */
static void __scratch_x("") dma_irq_handler(void)
{
    const uint32_t ch_num = s_pong ? DMACH_PONG : DMACH_PING;
    dma_channel_hw_t *const ch = &dma_hw->ch[ch_num];

    dma_hw->intr = 1u << ch_num;
    s_pong = !s_pong;
    if ((s_scanline >= V_FRONT_PORCH) && (s_scanline < (V_FRONT_PORCH + V_SYNC_WIDTH)))
    {
        ch->read_addr = (uintptr_t)s_vblank_vsync_on;
        ch->transfer_count = count_of(s_vblank_vsync_on);
    }
    else if (s_scanline < V_FIRST_ACTIVE)
    {
        ch->read_addr = (uintptr_t)s_vblank_vsync_off;
        ch->transfer_count = count_of(s_vblank_vsync_off);
    }
    else
    {
        const uint32_t y = s_scanline - V_FIRST_ACTIVE;

        expand_line(y, s_line[y & 1u]);
        ch->read_addr = (uintptr_t)s_line[y & 1u];
        ch->transfer_count = LINE_WORDS;
    }
    s_scanline = (s_scanline + 1u) % V_TOTAL_LINES;
    s_frames += (s_scanline == 0u) ? 1u : 0u;
}

/* The table of 8 pixels a byte: bit 7 is the leftmost pixel (RT_PIXEL_MONO1). */
static void make_table(uint32_t foreground)
{
    const uint32_t on = rgb332(foreground);

    for (uint32_t v = 0u; v < 256u; v++)
    {
        for (uint32_t half = 0u; half < 2u; half++)
        {
            uint32_t word = 0u;

            for (uint32_t p = 0u; p < 4u; p++)
            {
                const uint32_t bit = 7u - ((half * 4u) + p);

                word |= (((v >> bit) & 1u) != 0u) ? (on << (8u * p)) : 0u;
            }
            s_expand[v][half] = word;
        }
    }
}

/* HSTX: RGB332 into the TMDS encoders, the pin pairs, and the serial clock. The example's
 * settings (dvi_out_hstx_encoder.c). */
static void setup_hstx(void)
{
    hstx_ctrl_hw->expand_tmds = (2u << HSTX_CTRL_EXPAND_TMDS_L2_NBITS_LSB) |
                                (0u << HSTX_CTRL_EXPAND_TMDS_L2_ROT_LSB) |
                                (2u << HSTX_CTRL_EXPAND_TMDS_L1_NBITS_LSB) |
                                (29u << HSTX_CTRL_EXPAND_TMDS_L1_ROT_LSB) |
                                (1u << HSTX_CTRL_EXPAND_TMDS_L0_NBITS_LSB) |
                                (26u << HSTX_CTRL_EXPAND_TMDS_L0_ROT_LSB);
    /* Pixels come 4 to a word, 8 bits each; a control symbol is a whole word. */
    hstx_ctrl_hw->expand_shift = (4u << HSTX_CTRL_EXPAND_SHIFT_ENC_N_SHIFTS_LSB) |
                                 (8u << HSTX_CTRL_EXPAND_SHIFT_ENC_SHIFT_LSB) |
                                 (1u << HSTX_CTRL_EXPAND_SHIFT_RAW_N_SHIFTS_LSB) |
                                 (0u << HSTX_CTRL_EXPAND_SHIFT_RAW_SHIFT_LSB);
    /* A clock period of 5 cycles, a pop every 5 cycles, 2 bits out each cycle. */
    hstx_ctrl_hw->csr = 0u;
    hstx_ctrl_hw->csr = HSTX_CTRL_CSR_EXPAND_EN_BITS | (5u << HSTX_CTRL_CSR_CLKDIV_LSB) |
                        (5u << HSTX_CTRL_CSR_N_SHIFTS_LSB) | (2u << HSTX_CTRL_CSR_SHIFT_LSB) |
                        HSTX_CTRL_CSR_EN_BITS;
    /* CLK on outputs 2/3 (GPIO14/15); lanes 0, 1, 2 on outputs 0, 6, 4 (D0 GPIO12/13,
       D1 GPIO18/19, D2 GPIO16/17); the second pin of a pair inverted. */
    static const uint32_t k_lane_to_output_bit[3] = {0u, 6u, 4u};

    hstx_ctrl_hw->bit[2] = HSTX_CTRL_BIT0_CLK_BITS;
    hstx_ctrl_hw->bit[3] = HSTX_CTRL_BIT0_CLK_BITS | HSTX_CTRL_BIT0_INV_BITS;
    for (uint32_t lane = 0u; lane < 3u; lane++)
    {
        const uint32_t bit = k_lane_to_output_bit[lane];
        const uint32_t sel = ((lane * 10u) << HSTX_CTRL_BIT0_SEL_P_LSB) |
                             (((lane * 10u) + 1u) << HSTX_CTRL_BIT0_SEL_N_LSB);

        hstx_ctrl_hw->bit[bit] = sel;
        hstx_ctrl_hw->bit[bit + 1u] = sel | HSTX_CTRL_BIT0_INV_BITS;
    }
    for (uint32_t pin = 12u; pin <= 19u; pin++)
    {
        gpio_set_function(pin, GPIO_FUNC_HSTX);
    }
}

/* Two channels, each one transfer and then the other; the interrupt reloads the one that
 * finished. */
static void setup_dma(void)
{
    for (uint32_t ch = DMACH_PING; ch <= DMACH_PONG; ch++)
    {
        dma_channel_config c = dma_channel_get_default_config(ch);

        channel_config_set_chain_to(&c, (ch == DMACH_PING) ? DMACH_PONG : DMACH_PING);
        channel_config_set_dreq(&c, DREQ_HSTX);
        dma_channel_configure(ch, &c, &hstx_fifo_hw->fifo, s_vblank_vsync_off,
                              count_of(s_vblank_vsync_off), false);
    }
    dma_hw->ints0 = (1u << DMACH_PING) | (1u << DMACH_PONG);
    dma_hw->inte0 = (1u << DMACH_PING) | (1u << DMACH_PONG);
    irq_set_exclusive_handler(DMA_IRQ_0, dma_irq_handler);
    irq_set_priority(DMA_IRQ_0, 0u); /* highest: nothing else may delay the reload */
    irq_set_enabled(DMA_IRQ_0, true);
    bus_ctrl_hw->priority = BUSCTRL_BUS_PRIORITY_DMA_W_BITS | BUSCTRL_BUS_PRIORITY_DMA_R_BITS;
}

uint32_t hdmi_frames(void)
{
    return s_frames;
}

uint32_t hdmi_fifo_status(void)
{
    const uint32_t stat = hstx_fifo_hw->stat;

    hstx_fifo_hw->stat = HSTX_FIFO_STAT_WOF_BITS; /* write 1 to clear */
    return stat;
}

void hdmi_start(const uint8_t *picture, uint32_t foreground)
{
    if (picture == NULL)
    {
        return;
    }
    s_picture = picture;
    for (uint32_t b = 0u; b < 2u; b++)
    {
        for (uint32_t i = 0u; i < VACTIVE_WORDS; i++)
        {
            s_line[b][i] = s_vactive[i];
        }
    }
    make_table(foreground);
    setup_hstx();
    setup_dma();
    dma_channel_start(DMACH_PING);
}
