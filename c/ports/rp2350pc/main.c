/*
 * main.c - ndtermx on the Olimex RP2350pc. PLAN.md phase 9 item 5, step 2: the terminal in fixed
 * memory, drawn into a 1-bit picture that goes out on HDMI (hdmi.c); text on USB serial and UART0
 * every 2 seconds; the user LED blinks. The keyboard and the serial lines come next.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include <stdalign.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/structs/hstx_fifo.h"
#include "pico/stdlib.h"
#include "retroterm/rt_render.h"
#include "retroterm/rt_screen.h"
#include "retroterm/rt_term.h"

#include "hdmi.h"

/* Memory of the terminal: rt_term_size() at 80 columns is 123,620 bytes (measured on the board,
 * 6 December 2026). */
#define TERM_BYTES (160u * 1024u)

/* The lit colour on the screen: the green of the TDV look. A choice, not from a manual. */
#define SCREEN_GREEN 0x33FF66u

/* The screen settings. TODO(ronny): items of the F12 menu (PLAN.md phase 9 item 5) and kept in
 * flash; until that menu exists they are set here. */
static const HdmiMode k_video_mode = HDMI_MODE_720X400;
/* Edge test: a box on the outermost dots of the signal, to see whether the monitor shows every
 * edge (Ronny, 6 December 2026). */
static const bool k_edge_box = true;

static alignas(max_align_t) uint8_t s_term_memory[TERM_BYTES];
static uint8_t s_picture[HDMI_PICTURE_BYTES];
static RtScreen s_screen;
static RtPainter s_painter;

static const char k_hello[] =
    "\x1b[2J\x1b[H"
    "ndtermx on the Olimex RP2350pc\r\n"
    "\r\n"
    "640 x 480 HDMI from a 1-bit picture, 80 columns.\r\n"
    "\r\n"
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ abcdefghijklmnopqrstuvwxyz 0123456789\r\n"
    "\x1b[7m reverse \x1b[0m  \x1b[4munderline\x1b[0m\r\n";

/* The picture of the terminal, in the middle of the screen; false when it does not fit. */
static bool make_surface(RtTerm *term, const RtLook *look, const HdmiTiming *t,
                         RtSurface *surface)
{
    const size_t stride = (size_t)t->width / 8u;
    int width = 0;
    int height = 0;

    rt_render_size_of(rt_term_cols(term), rt_term_rows(term), RT_MODEL_TDV2200, look, &width,
                      &height);
    if ((width > t->width) || (height > t->height))
    {
        return false;
    }
    /* Whole bytes across, so the left edge is on a byte. */
    const size_t left = (size_t)((t->width - width) / 2) / 8u;
    const size_t top = (size_t)((t->height - height) / 2);

    *surface =
        (RtSurface){&s_picture[(top * stride) + left], width, height, stride, RT_PIXEL_MONO1};
    return true;
}

/* The edge test: a box one dot wide on the outermost rows and columns of the signal. */
static void draw_edge_box(const HdmiTiming *t)
{
    const size_t stride = (size_t)t->width / 8u;
    uint8_t *const last_row = &s_picture[(size_t)(t->height - 1) * stride];

    memset(s_picture, 0xFF, stride);
    memset(last_row, 0xFF, stride);
    for (int y = 0; y < t->height; y++)
    {
        uint8_t *const row = &s_picture[(size_t)y * stride];

        row[0] |= 0x80u;          /* leftmost dot: the highest bit (RT_PIXEL_MONO1) */
        row[stride - 1u] |= 0x01u; /* rightmost dot */
    }
}

int main(void)
{
    const HdmiTiming *const timing = hdmi_timing(k_video_mode);

    /* Before anything that takes its rate from clk_sys (UART); USB has its own PLL. */
    (void)set_sys_clock_khz(timing->sys_clock_khz, true);
    stdio_init_all();
    gpio_init(PICO_DEFAULT_LED_PIN);
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
    if (k_edge_box)
    {
        draw_edge_box(timing);
    }
    hdmi_start(k_video_mode, s_picture, SCREEN_GREEN);
    /* Hot plug detect: HDMI pin 19 through R71/R72 to GPIO21 (hardware.md); high = a monitor. */
    gpio_init(21u);
    gpio_set_dir(21u, GPIO_IN);

    RtTerm *const term = rt_term_init(s_term_memory, sizeof s_term_memory, RT_MODEL_TDV2200,
                                      NULL, NULL);
    const RtLook look = rt_render_look(RT_MODEL_TDV2200);
    RtSurface surface;
    bool fits = false;

    if (term != NULL)
    {
        rt_term_feed(term, (const uint8_t *)k_hello, sizeof k_hello - 1u);
        fits = make_surface(term, &look, timing, &surface);
    }
    /* Fast blink: no terminal or no room on the screen; slow blink: running. */
    const uint32_t half_ms = ((term == NULL) || !fits) ? 100u : 500u;

    for (uint32_t blink = 0u;; blink++)
    {
        if (fits && rt_term_copy(term, &s_screen))
        {
            const RtPaint job = {.now_ms = to_ms_since_boot(get_absolute_time())};

            (void)rt_render_paint(&s_painter, &s_screen, &look, &surface, &job);
        }
        gpio_put(PICO_DEFAULT_LED_PIN, true);
        sleep_ms(half_ms);
        gpio_put(PICO_DEFAULT_LED_PIN, false);
        sleep_ms(half_ms);
        if ((blink % 2u) == 1u)
        {
            /* clk_hstx measured by the frequency counter, not the SDK's own note of it. */
            printf("terminal %u bytes needed, %u given: %s; clk_sys %u Hz; picture %dx%d %s\n",
                   (unsigned)rt_term_size(), (unsigned)sizeof s_term_memory,
                   (term != NULL) ? "running" : "too small", (unsigned)clock_get_hz(clk_sys),
                   fits ? surface.width : 0, fits ? surface.height : 0,
                   fits ? "on HDMI" : "does not fit");
            static uint32_t s_last_frames;
            static uint64_t s_last_us;
            const uint64_t now_us = time_us_64();
            const uint32_t frames = hdmi_frames();
            const uint32_t fifo = hdmi_fifo_status();

            printf("hdmi: %dx%d, %u frames/s (x1000), fifo stat 0x%08x (WOF %u)\n",
                   timing->width, timing->height,
                   (unsigned)(((uint64_t)(frames - s_last_frames) * 1000000000ull) /
                              ((now_us - s_last_us) + 1u)),
                   (unsigned)fifo, ((fifo & HSTX_FIFO_STAT_WOF_BITS) != 0u) ? 1u : 0u);
            s_last_frames = frames;
            s_last_us = now_us;
            printf("hdmi: frames %u, clk_hstx measured %u kHz, hot plug GPIO21 %d\n",
                   (unsigned)frames,
                   (unsigned)frequency_count_khz(CLOCKS_FC0_SRC_VALUE_CLK_HSTX),
                   gpio_get(21u) ? 1 : 0);
        }
    }
}
