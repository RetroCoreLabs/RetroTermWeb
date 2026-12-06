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

static alignas(max_align_t) uint8_t s_term_memory[TERM_BYTES];
static uint8_t s_picture[HDMI_STRIDE * HDMI_HEIGHT];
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
static bool make_surface(RtTerm *term, const RtLook *look, RtSurface *surface)
{
    int width = 0;
    int height = 0;

    rt_render_size_of(rt_term_cols(term), rt_term_rows(term), RT_MODEL_TDV2200, look, &width,
                      &height);
    if ((width > HDMI_WIDTH) || (height > HDMI_HEIGHT))
    {
        return false;
    }
    /* Whole bytes across, so the left edge is on a byte. */
    const size_t left = (size_t)((HDMI_WIDTH - width) / 2) / 8u;
    const size_t top = (size_t)((HDMI_HEIGHT - height) / 2);

    *surface = (RtSurface){&s_picture[(top * HDMI_STRIDE) + left], width, height, HDMI_STRIDE,
                           RT_PIXEL_MONO1};
    return true;
}

int main(void)
{
    /* Before anything that takes its rate from clk_sys (UART); USB has its own PLL. */
    (void)set_sys_clock_khz(HDMI_SYS_CLOCK_KHZ, true);
    stdio_init_all();
    gpio_init(PICO_DEFAULT_LED_PIN);
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
    hdmi_start(s_picture, SCREEN_GREEN);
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
        fits = make_surface(term, &look, &surface);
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

            printf("hdmi: %u frames/s (x1000), fifo stat 0x%08x (WOF %u)\n",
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
