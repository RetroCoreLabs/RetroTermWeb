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
 *   150 MHz and feeds clk_hstx from clk_sys (runtime_init_clocks.c), so main sets the mode's
 *   clock (HdmiTiming.sys_clock_khz): 2 bits a cycle, 10 bits a dot.
 * - Two modes, with the sync words built for each at start (their sync polarity differs).
 *
 * The pins: HSTX outputs 0..7 are GPIO12..19 (RP2350 datasheet, HSTX). On the RP2350pc D0 is
 * GPIO12/13, CLK GPIO14/15, D2 GPIO16/17, D1 GPIO18/19 (c/docs/rp2350pc/hardware.md, KICAD),
 * the same order as the Pico DVI Sock the example was written for.
 *
 * Core 1 runs the video: its DMA interrupt comes once a line (about 31,000 times a second) and
 * makes the next line, so on core 0 it held up the USB host interrupt every time. Both
 * known-good programs that run video and the USB host together on this kind of chip do the
 * same split: Paul Robson's rp2350-modules for this board (modules/dvi/library/setup.c,
 * multicore_launch_core1(dvi_core1_main)) and reload-emulator (platforms/rp2040/systems/oric/
 * src/oric.c, video interrupt registered from core 1). Seen on the board before the change
 * (6 December 2026): TinyUSB hung while setting up the keyboard and the watchdog restarted it.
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
#include "hardware/timer.h"
#include "pico/flash.h"
#include "pico/multicore.h"

/* TMDS control symbols of lane 0, indexed by (vsync level << 1) | hsync level (DVI 1.0, as in
 * the example); lanes 1 and 2 send symbol 00. */
static const uint32_t k_tmds_ctrl[4] = {0x354u, 0x0abu, 0x154u, 0x2abu};

/* The modes. 640 x 480: the example's numbers, both syncs low, 25.2 MHz. 720 x 400 at 70 Hz:
 * Linux drivers/gpu/drm/drm_edid.c, established timing "720x400@70Hz": 28.32 MHz, 720 738 846
 * 900, 400 412 414 449, hsync low, vsync high. */
static const HdmiTiming k_timings[2] = {
    {640, 480, 126000u, 16u, 96u, 48u, 10u, 2u, 33u, false, false},
    {720, 400, 141600u, 18u, 108u, 54u, 12u, 2u, 35u, false, true},
};

#define MAX_WIDTH 720u

#define HSTX_CMD_RAW_REPEAT (0x1u << 12u)
#define HSTX_CMD_TMDS       (0x2u << 12u)
#define HSTX_CMD_NOP        (0xfu << 12u)

/* The two DMA channels, claimed from the pico-sdk (dma_claim_unused_channel) so nothing else
 * gets them. */
static uint32_t s_ch_ping;
static uint32_t s_ch_pong;

/* Command lists of a blank line (vsync off and on) and the head of an active line, made for the
 * mode by build_lists. */
#define BLANK_WORDS   7u
#define VACTIVE_WORDS 9u
static uint32_t s_vblank_vsync_off[BLANK_WORDS];
static uint32_t s_vblank_vsync_on[BLANK_WORDS];

static const HdmiTiming *s_t;
static uint32_t s_total_lines;
static uint32_t s_first_active;
static uint32_t s_stride; /* bytes of a row of the picture */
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
#define LINE_WORDS (VACTIVE_WORDS + (MAX_WIDTH / 4u))
static uint32_t s_line[2][LINE_WORDS];
static uint32_t s_line_words; /* of the mode */
static bool s_pong;
static uint32_t s_scanline = 2u;
static volatile uint32_t s_frames; /* written in the DMA interrupt, read by main */
/* Self-repair (restart_frame). Seen on the board 7 December 2026: after a reset by RST1 the
 * board counted 280 frames a second instead of 70 and the monitor stayed black, for good: once
 * the interrupt was late the channels never came back in step with s_scanline. What made it
 * late is not known. A frame shorter than s_min_frame_us can only be channels out of step. */
static uint32_t s_min_frame_us;    /* three quarters of the mode's frame time */
static uint32_t s_frame_start_us;  /* when line 0 last came; 0: not yet */
static volatile uint32_t s_restarts; /* written in the DMA interrupt, read by main */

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
static void __not_in_flash_func(expand_line)(uint32_t y, uint32_t *line)
{
    const uint8_t *in = &s_picture[y * s_stride];
    uint32_t *const out = &line[VACTIVE_WORDS];

    for (uint32_t i = 0u; i < s_stride; i++)
    {
        out[(2u * i)] = s_expand[in[i]][0];
        out[(2u * i) + 1u] = s_expand[in[i]][1];
    }
}

/* Both channels stopped and loaded as at start (setup_dma), the line counter as at start, and
 * the first channel started again: the monitor sees one bad frame and locks again. The abort
 * bits are written for both channels at once and waited on (RP2350 datasheet, DMA CHAN_ABORT);
 * the interrupt flags they may leave are cleared after. */
static void __not_in_flash_func(restart_frame)(void)
{
    const uint32_t both = (1u << s_ch_ping) | (1u << s_ch_pong);

    dma_hw->abort = both;
    while ((dma_hw->abort & both) != 0u)
    {
    }
    dma_hw->intr = both;
    dma_hw->ch[s_ch_ping].read_addr = (uintptr_t)s_vblank_vsync_off;
    dma_hw->ch[s_ch_ping].transfer_count = BLANK_WORDS;
    dma_hw->ch[s_ch_pong].read_addr = (uintptr_t)s_vblank_vsync_off;
    dma_hw->ch[s_ch_pong].transfer_count = BLANK_WORDS;
    s_scanline = 2u;
    s_pong = false;
    s_frame_start_us = 0u;
    s_restarts++;
    dma_hw->multi_channel_trigger = 1u << s_ch_ping;
}

/* A DMA channel finished: give it the line after the one the other channel is sending now.
 * An active line y is made into buffer y & 1 here; the other buffer is being sent. */
static void __not_in_flash_func(dma_irq_handler)(void)
{
    const uint32_t ch_num = s_pong ? s_ch_pong : s_ch_ping;
    dma_channel_hw_t *const ch = &dma_hw->ch[ch_num];

    dma_hw->intr = 1u << ch_num;
    s_pong = !s_pong;
    if ((s_scanline >= s_t->v_front) && (s_scanline < (s_t->v_front + s_t->v_sync)))
    {
        ch->read_addr = (uintptr_t)s_vblank_vsync_on;
        ch->transfer_count = BLANK_WORDS;
    }
    else if (s_scanline < s_first_active)
    {
        ch->read_addr = (uintptr_t)s_vblank_vsync_off;
        ch->transfer_count = BLANK_WORDS;
    }
    else
    {
        const uint32_t y = s_scanline - s_first_active;

        expand_line(y, s_line[y & 1u]);
        ch->read_addr = (uintptr_t)s_line[y & 1u];
        ch->transfer_count = s_line_words;
    }
    s_scanline = (s_scanline + 1u) % s_total_lines;
    if (s_scanline != 0u)
    {
        return;
    }
    const uint32_t now_us = time_us_32();

    if ((s_frame_start_us != 0u) && ((now_us - s_frame_start_us) < s_min_frame_us))
    {
        restart_frame();
        return;
    }
    s_frame_start_us = now_us;
    s_frames++;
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
 * finished. The interrupt itself is switched on by core 1 (video_core1). */
static void setup_dma(void)
{
    s_ch_ping = (uint32_t)dma_claim_unused_channel(true);
    s_ch_pong = (uint32_t)dma_claim_unused_channel(true);
    for (uint32_t i = 0u; i < 2u; i++)
    {
        const uint32_t ch = (i == 0u) ? s_ch_ping : s_ch_pong;
        dma_channel_config c = dma_channel_get_default_config(ch);

        channel_config_set_chain_to(&c, (i == 0u) ? s_ch_pong : s_ch_ping);
        channel_config_set_dreq(&c, DREQ_HSTX);
        dma_channel_configure(ch, &c, &hstx_fifo_hw->fifo, s_vblank_vsync_off, BLANK_WORDS,
                              false);
    }
    dma_hw->ints0 = (1u << s_ch_ping) | (1u << s_ch_pong);
    dma_hw->inte0 = (1u << s_ch_ping) | (1u << s_ch_pong);
    bus_ctrl_hw->priority = BUSCTRL_BUS_PRIORITY_DMA_W_BITS | BUSCTRL_BUS_PRIORITY_DMA_R_BITS;
}

/* Core 1: the DMA interrupt is enabled in this core's interrupt controller only (each core has
 * its own NVIC), so the line work never runs on core 0. Then core 1 sleeps between
 * interrupts. */
static void video_core1(void)
{
    /* Lets core 0 hold this core in RAM while it erases and writes the flash (flash_store.c,
       pico/flash.h); without it flash_safe_execute refuses. The picture can jump then. */
    (void)flash_safe_execute_core_init(); /* false only when out of resources: then saving fails */
    irq_set_exclusive_handler(DMA_IRQ_0, dma_irq_handler);
    irq_set_priority(DMA_IRQ_0, 0u); /* highest on this core: nothing may delay the reload */
    irq_set_enabled(DMA_IRQ_0, true);
    dma_channel_start(s_ch_ping);
    for (;;)
    {
        __wfi();
    }
}

uint32_t hdmi_frames(void)
{
    return s_frames;
}

uint32_t hdmi_restarts(void)
{
    return s_restarts;
}

uint32_t hdmi_fifo_status(void)
{
    const uint32_t stat = hstx_fifo_hw->stat;

    hstx_fifo_hw->stat = HSTX_FIFO_STAT_WOF_BITS; /* write 1 to clear */
    return stat;
}

const HdmiTiming *hdmi_timing(HdmiMode mode)
{
    return (mode == HDMI_MODE_720X400) ? &k_timings[1] : &k_timings[0];
}

/* The word of a control period: the levels of the two syncs, from "pulse or not" and the
 * mode's polarity. */
static uint32_t sync_word(bool v_pulse, bool h_pulse)
{
    const uint32_t v = (v_pulse == s_t->v_sync_high) ? 1u : 0u;
    const uint32_t h = (h_pulse == s_t->h_sync_high) ? 1u : 0u;

    return k_tmds_ctrl[(v << 1u) | h] | (k_tmds_ctrl[0] << 10u) | (k_tmds_ctrl[0] << 20u);
}

/* The command lists of the mode, as the example's: blank lines, and the head of an active line
 * in front of both line buffers. */
static void build_lists(void)
{
    const uint32_t width = (uint32_t)s_t->width;
    const uint32_t blank_rest = s_t->h_back + width;

    for (uint32_t on = 0u; on < 2u; on++)
    {
        uint32_t *const l = (on != 0u) ? s_vblank_vsync_on : s_vblank_vsync_off;
        const bool v = on != 0u;

        l[0] = HSTX_CMD_RAW_REPEAT | s_t->h_front;
        l[1] = sync_word(v, false);
        l[2] = HSTX_CMD_RAW_REPEAT | s_t->h_sync;
        l[3] = sync_word(v, true);
        l[4] = HSTX_CMD_RAW_REPEAT | blank_rest;
        l[5] = sync_word(v, false);
        l[6] = HSTX_CMD_NOP;
    }
    for (uint32_t b = 0u; b < 2u; b++)
    {
        uint32_t *const l = s_line[b];

        l[0] = HSTX_CMD_RAW_REPEAT | s_t->h_front;
        l[1] = sync_word(false, false);
        l[2] = HSTX_CMD_NOP;
        l[3] = HSTX_CMD_RAW_REPEAT | s_t->h_sync;
        l[4] = sync_word(false, true);
        l[5] = HSTX_CMD_NOP;
        l[6] = HSTX_CMD_RAW_REPEAT | s_t->h_back;
        l[7] = sync_word(false, false);
        l[8] = HSTX_CMD_TMDS | width;
    }
}

void hdmi_start(HdmiMode mode, const uint8_t *picture, uint32_t foreground)
{
    if (picture == NULL)
    {
        return;
    }
    s_t = hdmi_timing(mode);
    s_total_lines = s_t->v_front + s_t->v_sync + s_t->v_back + (uint32_t)s_t->height;
    s_first_active = s_total_lines - (uint32_t)s_t->height;
    s_stride = (uint32_t)s_t->width / 8u;
    s_line_words = VACTIVE_WORDS + ((uint32_t)s_t->width / 4u);
    {
        /* The frame time: dots of a frame x 5 clk_sys cycles a dot (hdmi.h). */
        const uint32_t dots = (s_t->h_front + s_t->h_sync + s_t->h_back + (uint32_t)s_t->width) *
                              s_total_lines;
        const uint64_t frame_us = ((uint64_t)dots * 5u * 1000u) / s_t->sys_clock_khz;

        s_min_frame_us = (uint32_t)((frame_us * 3u) / 4u);
    }
    s_picture = picture;
    build_lists();
    make_table(foreground);
    setup_hstx();
    setup_dma();
    multicore_launch_core1(video_core1);
}
