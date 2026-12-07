/*
 * main.c - ndtermx on the Olimex RP2350pc. PLAN.md phase 9 item 5, step 3: the terminal in fixed
 * memory, drawn into a 1-bit picture that goes out on HDMI (hdmi.c); a USB keyboard
 * (usb_keyboard.c, build option RP2350PC_USB_KEYBOARD) whose keys are written on the screen as a
 * test; the user LED blinks. The debug build (CMake option RP2350PC_DEBUG, debug_log.h) adds
 * the log with the status every 2 seconds on UART0 and RTT (and on USB serial in the serial
 * build), and in the keyboard build LOG.TXT and Ctrl+Alt+S screenshots on a USB stick.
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
#include "hardware/watchdog.h"
#include "hardware/structs/hstx_fifo.h"
#include "pico/stdlib.h"
#include "retroterm/rt_keys.h"
#include "retroterm/rt_render.h"
#include "retroterm/rt_screen.h"
#include "retroterm/rt_term.h"
#include "rtnet/rt_conn.h"

#include "debug_log.h"
#include "fault.h"
#include "hdmi.h"
#if RP2350PC_USB_KEYBOARD
#include "usb_keyboard.h"
#include "usb_serial.h"
#endif
#if RP2350PC_DEBUG && RP2350PC_USB_KEYBOARD
#include "screenshot.h"
#include "usb_storage.h"
#endif

/* Memory of the terminal: rt_term_size() at 80 columns is 123,620 bytes (measured on the board,
 * 6 December 2026). */
#define TERM_BYTES (160u * 1024u)

/* The line, in rtnet's address form (serial_rp2350pc.c): the USB adapter in the keyboard build,
 * UART1 in the USB serial build (no USB host there). TODO(ronny): the F12 menu's Line, Speed and
 * Frame, kept in flash (phases 2 to 4); 9600 8N1 is a starting value, not from an ND manual. */
#if RP2350PC_USB_KEYBOARD
static const char k_line_address[] = "serial:usb,9600,8N1";
#else
static const char k_line_address[] = "serial:uart1,9600,8N1";
#endif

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

/* The start text. Each line is at most 79 characters: one of 80 would wrap at the right edge
 * and leave an empty line after it. The video mode line is made from the mode (mode_line). */
static const char k_hello[] =
    "\x1b[2J\x1b[H"
    "ndtermx on the Olimex RP2350pc\r\n"
    "\r\n";
static const char k_hello_rest[] =
    "\r\n"
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ abcdefghijklmnopqrstuvwxyz 0123456789\r\n"
    "\x1b[7m reverse \x1b[0m  \x1b[4munderline\x1b[0m\r\n"
    "\r\n"
    "Without a USB serial adapter: type on the USB keyboard; text appears here,\r\n"
    "other keys as [host H mods M usage U].\r\n"
    "With an adapter (CDC-ACM, FTDI, CP210x, CH34x, PL2303) the keys go out on it\r\n"
    "and what comes back is shown.\r\n";

#if RP2350PC_DEBUG && RP2350PC_USB_KEYBOARD
/* Ctrl+Alt+S was pressed: the screenshot is taken in the main loop, as writing to the stick runs
   USB, and on_key is called from inside USB (usb_keyboard_poll). */
static bool s_screenshot_wanted;

/* Is this Ctrl+Alt and a letter (upper case host code, usb_keyboard_event)? */
static bool is_ctrl_alt(const KeyEvent *event, int letter)
{
    const unsigned both = (unsigned)RT_MOD_CTRL | (unsigned)RT_MOD_ALT;

    return (event->kind == KEY_EVENT_KEY) && (event->host == letter) &&
           ((event->mods & both) == both);
}

/* The debug keys, before a key goes anywhere else: Ctrl+Alt+S a screenshot, Ctrl+Alt+T every
   category to LOG_TRACE (each key and the line's bytes) and back to LOG_DEBUG. True when the
   key was one of them. */
static bool debug_key(const KeyEvent *event, uint8_t usage)
{
    LOG(LOG_CAT_KEY, LOG_TRACE, "key: kind %d host %d mods %u usage 0x%02X codepoint %lu",
        (int)event->kind, event->host, event->mods, (unsigned)usage,
        (unsigned long)event->codepoint);
    if (is_ctrl_alt(event, 'S'))
    {
        s_screenshot_wanted = true;
        return true;
    }
    if (is_ctrl_alt(event, 'T'))
    {
        const bool tracing = debug_log_level(LOG_CAT_KEY) == LOG_TRACE;

        debug_log_set_level(LOG_CAT_COUNT, tracing ? LOG_DEBUG : LOG_TRACE);
        LOG(LOG_CAT_MAIN, LOG_INFO, "log: trace %s (Ctrl+Alt+T)", tracing ? "off" : "on");
        return true;
    }
    return false;
}

#endif

#if RP2350PC_DEBUG
/* The bytes of the line in hex, at most 16 of each piece, when the line category traces. */
static void trace_line(const char *way, const uint8_t *bytes, size_t length)
{
    char hex[16u * 3u + 1u];
    size_t used = 0u;

    if (!debug_log_is_enabled(LOG_CAT_LINE, LOG_TRACE))
    {
        return;
    }
    for (size_t i = 0u; (i < length) && (i < 16u); i++)
    {
        (void)snprintf(&hex[used], sizeof hex - used, "%02X ", (unsigned)bytes[i]);
        used += 3u;
    }
    hex[used] = '\0';
    LOG(LOG_CAT_LINE, LOG_TRACE, "line %s %u bytes: %s%s", way, (unsigned)length, hex,
        (length > 16u) ? "..." : "");
}
#endif

/* The open line, or NULL (rt_conn_open failed). */
static RtConn *s_conn;

/* Can the line take keys now? The USB line only with an adapter plugged in; without one the
   keyboard test runs (on_key). */
static bool line_is_live(void)
{
#if RP2350PC_USB_KEYBOARD
    return (s_conn != NULL) && ((strncmp(k_line_address, "serial:usb", 10u) != 0) ||
                                usb_serial_is_open());
#else
    return s_conn != NULL;
#endif
}

/* Bytes out on the line; a full send buffer drops the rest (serial_rp2350pc.c logs it). */
static void line_send(const char *way, const uint8_t *data, size_t length)
{
#if RP2350PC_DEBUG
    trace_line(way, data, length);
#else
    (void)way;
#endif
    if (line_is_live())
    {
        (void)rt_conn_write(s_conn, data, length); /* never an error on the board's lines */
    }
}

/* Bytes that came on the line into the terminal; called every pass of the main loop. */
static void line_poll(RtTerm *term)
{
    uint8_t bytes[256];
    const int got = (s_conn != NULL) ? rt_conn_read(s_conn, bytes, sizeof bytes) : 0;

    if (got > 0)
    {
#if RP2350PC_DEBUG
        trace_line("in", bytes, (size_t)got);
#endif
        rt_term_feed(term, bytes, (size_t)got);
    }
}

/* The terminal's own answers (reports) out on the line. */
static void on_term_send(void *ctx, const uint8_t *data, size_t length)
{
    (void)ctx;
    line_send("out (report)", data, length);
}

/* Open the line of k_line_address; a failure is shown on the screen. */
static void line_open(RtTerm *term)
{
    RtConnAddress address;
    const RtConnOptions options = {0};
    char error[RT_CONN_TEXT_MAX + 1u] = "";

    if (rt_conn_parse(k_line_address, RT_CONN_SERIAL, &address) == 0)
    {
        s_conn = rt_conn_open(&address, &options, error, sizeof error);
    }
    if (s_conn == NULL)
    {
        static const char k_not_open[] = "\r\nLINE NOT OPEN: ";

        rt_term_feed(term, (const uint8_t *)k_not_open, sizeof k_not_open - 1u);
        rt_term_feed(term, (const uint8_t *)error, strlen(error));
        rt_term_feed(term, (const uint8_t *)"\r\n", 2u);
        LOG(LOG_CAT_LINE, LOG_ERROR, "line: %s not open: %s", k_line_address, error);
    }
}

#if RP2350PC_USB_KEYBOARD
/* A line about USB on the screen, and in the log. */
static void on_usb_line(const char *line, void *context)
{
    RtTerm *const term = (RtTerm *)context;

    fault_note(line);
    rt_term_feed(term, (const uint8_t *)"\r\n", 2u);
    rt_term_feed(term, (const uint8_t *)line, strlen(line));
    rt_term_feed(term, (const uint8_t *)"\r\n", 2u);
    LOG(LOG_CAT_USB, LOG_INFO, "%s", line);
}

/* The bytes of a key on the line: characters as they are, Return CR, Backspace BS, Escape ESC
 * (1B, as the TDV session found), Tab, CTRL and a letter its control code. A first step: the
 * TDV codes of the other keys come with the shared program code (c/apps/common/app.c,
 * app_event). Returns the number of bytes, 0 for a key not sent yet. */
static size_t line_bytes(const KeyEvent *event, uint8_t *out)
{
    if (event->kind == KEY_EVENT_TEXT)
    {
        out[0] = (uint8_t)event->codepoint; /* US layout: ASCII only */
        return 1u;
    }
    if (((event->mods & (unsigned)RT_MOD_CTRL) != 0u) && (event->host >= 'A') &&
        (event->host <= 'Z'))
    {
        out[0] = (uint8_t)(event->host & 0x1F);
        return 1u;
    }
    switch (event->host)
    {
    case RT_HOST_RETURN:
        out[0] = 0x0Du;
        return 1u;
    case RT_HOST_BACKSPACE:
        out[0] = 0x08u;
        return 1u;
    case RT_HOST_ESCAPE:
        out[0] = 0x1Bu;
        return 1u;
    case RT_HOST_TAB:
        out[0] = 0x09u;
        return 1u;
    case RT_HOST_SPACE:
        out[0] = 0x20u;
        return 1u;
    default:
        return 0u;
    }
}

/* A key: out on the line when there is one; otherwise the keyboard test: a typed character is
 * written as it is, Return starts a new line, Backspace rubs out, any other key is written as
 * its numbers so a layout can be checked. */
static void on_key(const KeyEvent *event, uint8_t usage, void *context)
{
    RtTerm *const term = (RtTerm *)context;
    char text[48];
    int length = 0;

#if RP2350PC_DEBUG
    if (debug_key(event, usage))
    {
        return;
    }
#endif
    if (line_is_live())
    {
        uint8_t out[1];
        const size_t n = line_bytes(event, out);

        if (n > 0u)
        {
            line_send("out", out, n);
        }
        return;
    }

    if (event->kind == KEY_EVENT_TEXT)
    {
        text[0] = (char)event->codepoint; /* US layout: ASCII only */
        length = 1;
    }
    else if (event->host == RT_HOST_RETURN)
    {
        length = snprintf(text, sizeof text, "\r\n");
    }
    else if (event->host == RT_HOST_BACKSPACE)
    {
        length = snprintf(text, sizeof text, "\b \b");
    }
    else
    {
        length = snprintf(text, sizeof text, "[host %d mods %u usage 0x%02X]", event->host,
                          event->mods, (unsigned)usage);
    }
    if ((length > 0) && ((size_t)length < sizeof text))
    {
        rt_term_feed(term, (const uint8_t *)text, (size_t)length);
    }
}
#endif

/* Whole frames a second of a mode: the dot clock (clk_sys / 5, hdmi.h) over the dots of a frame,
 * blanking included. 60 for 640 x 480, 70 for 720 x 400. */
static unsigned frame_hz(const HdmiTiming *t)
{
    const uint32_t dots_across = t->h_front + t->h_sync + t->h_back + (uint32_t)t->width;
    const uint32_t lines = t->v_front + t->v_sync + t->v_back + (uint32_t)t->height;
    const uint64_t dot_hz = ((uint64_t)t->sys_clock_khz * 1000u) / 5u;

    return (unsigned)((dot_hz + ((dots_across * lines) / 2u)) / (dots_across * lines));
}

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

#if RP2350PC_DEBUG && RP2350PC_USB_KEYBOARD
/* A line of ASCII in the band under the terminal picture, which the terminal can not draw over
 * (junk from a line can clear the terminal, the band stays). Lined up with the terminal's left
 * edge; the outermost byte at each side is left alone so the edge box stays. Nothing is drawn
 * when the band is lower than a glyph. */
static void draw_band_text(const HdmiTiming *t, const RtSurface *picture, const char *text)
{
    const size_t stride = (size_t)t->width / 8u;
    const int band = (t->height - picture->height) / 2;
    const int rows = RT_RENDER_TDV_GLYPH_ROWS;

    if ((text == NULL) || (band < (rows + 2)))
    {
        return;
    }
    const int top = (t->height - band) + ((band - rows) / 2);
    const size_t left = (size_t)((t->width - picture->width) / 2) / 8u;
    const size_t length = strlen(text);

    for (int r = 0; r < rows; r++)
    {
        uint8_t *const line = &s_picture[(size_t)(top + r) * stride];

        memset(&line[1], 0, stride - 2u);
        for (size_t i = 0u; (i < length) && ((left + i) < (stride - 1u)); i++)
        {
            const uint8_t *const glyph = rt_render_tdv_glyph((uint32_t)(uint8_t)text[i]);

            line[left + i] = (glyph != NULL) ? glyph[r] : 0u;
        }
    }
}
#endif

int main(void)
{
    const HdmiTiming *const timing = hdmi_timing(k_video_mode);

    /* Before anything that takes its rate from clk_sys (UART); USB has its own PLL. */
    (void)set_sys_clock_khz(timing->sys_clock_khz, true);
    stdio_init_all();
#if RP2350PC_DEBUG
    debug_log_init();
#endif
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

    const RtCallbacks callbacks = {.send = on_term_send};
    RtTerm *const term = rt_term_init(s_term_memory, sizeof s_term_memory, RT_MODEL_TDV2200,
                                      NULL, &callbacks);
    const RtLook look = rt_render_look(RT_MODEL_TDV2200);
    RtSurface surface;
    bool fits = false;

    if (term != NULL)
    {
        static char s_report[640];

        char mode_line[80];
        const int n = snprintf(mode_line, sizeof mode_line,
                               "%d x %d at %u Hz HDMI from a 1-bit picture, %d x %d characters.\r\n",
                               timing->width, timing->height, frame_hz(timing), rt_term_cols(term),
                               rt_term_rows(term));

        rt_term_feed(term, (const uint8_t *)k_hello, sizeof k_hello - 1u);
        if ((n > 0) && ((size_t)n < sizeof mode_line))
        {
            rt_term_feed(term, (const uint8_t *)mode_line, (size_t)n);
        }
        rt_term_feed(term, (const uint8_t *)k_hello_rest, sizeof k_hello_rest - 1u);
        if (fault_take_report(s_report, sizeof s_report))
        {
            rt_term_feed(term, (const uint8_t *)s_report, strlen(s_report));
            LOG(LOG_CAT_FAULT, LOG_ERROR, "%s", s_report);
        }
        fits = make_surface(term, &look, timing, &surface);
    }
#if RP2350PC_USB_KEYBOARD
    /* After two restarts in a row from a fault, a panic or a hang, USB is left off so the
       report stays on the screen instead of the board restarting again and again. */
    const bool usb_held = fault_restarts() >= 2u;

    if ((term != NULL) && usb_held)
    {
        static const char k_held[] = "USB NOT STARTED: two restarts in a row (see above). "
                                     "Switch the power off and on to try again.\r\n";

        rt_term_feed(term, (const uint8_t *)k_held, sizeof k_held - 1u);
        LOG(LOG_CAT_USB, LOG_ERROR, "%s", k_held);
    }
    if ((term != NULL) && !usb_held)
    {
        usb_keyboard_set_log(on_usb_line, term);
        usb_serial_set_log(on_usb_line, term);
        usb_keyboard_start(on_key, term);
        line_open(term);
    }
#else
    if (term != NULL)
    {
        line_open(term);
    }
#endif
    /* Fast blink: no terminal or no room on the screen; slow blink: running. */
    const uint32_t half_ms = ((term == NULL) || !fits) ? 100u : 500u;
    uint32_t next_blink_ms = 0u;
    uint32_t next_paint_ms = 0u;
#if RP2350PC_DEBUG
    uint32_t next_status_ms = 2000u;
    uint64_t pass_start_us = time_us_64();
    uint32_t longest_pass_us = 0u; /* the slowest loop pass since the last status: near the
                                      watchdog's 2 s is a hang about to happen */
#endif
    bool led = false;
    bool ran_ok = false;

    /* A hang restarts the board after 2 s, and the reason is shown after the restart
       (fault.c). Paused while a debugger halts the chip. */
    watchdog_enable(2000u, true);

    /* USB must be run every few milliseconds, so the loop never sleeps long. */
    for (;;)
    {
        watchdog_update();
        const uint32_t now_ms = to_ms_since_boot(get_absolute_time());

#if RP2350PC_DEBUG
        const uint64_t pass_now_us = time_us_64();

        if ((pass_now_us - pass_start_us) > longest_pass_us)
        {
            longest_pass_us = (uint32_t)(pass_now_us - pass_start_us);
        }
        pass_start_us = pass_now_us;
#endif
#if RP2350PC_USB_KEYBOARD
        if (!usb_held)
        {
            usb_keyboard_poll();
#if RP2350PC_DEBUG
            usb_storage_poll();
            if (s_screenshot_wanted && fits)
            {
                char name[16];

                s_screenshot_wanted = false;
                if (screenshot_save(s_picture, timing->width, timing->height,
                                    (size_t)timing->width / 8u, SCREEN_GREEN, name,
                                    sizeof name) != 0)
                {
                    LOG(LOG_CAT_STORE, LOG_WARN, "screenshot: not saved (stick in and FAT?)");
                }
            }
#endif
        }
#endif
        if (term != NULL)
        {
            line_poll(term);
        }
#if RP2350PC_DEBUG
        debug_log_poll(now_ms);
#endif
        if (!ran_ok && (now_ms >= 10000u))
        {
            ran_ok = true;
            fault_running_ok(); /* 10 s without trouble */
        }
        if (fits && (now_ms >= next_paint_ms))
        {
            next_paint_ms = now_ms + 20u; /* a copy of the screen at most 50 times a second */
            if (rt_term_copy(term, &s_screen))
            {
                const RtPaint job = {.now_ms = now_ms};

                (void)rt_render_paint(&s_painter, &s_screen, &look, &surface, &job);
            }
        }
        if (now_ms >= next_blink_ms)
        {
            next_blink_ms = now_ms + half_ms;
            led = !led;
            gpio_put(PICO_DEFAULT_LED_PIN, led);
        }
#if RP2350PC_DEBUG
        if (now_ms >= next_status_ms)
        {
            next_status_ms = now_ms + 2000u;
            static uint32_t s_last_frames;
            static uint64_t s_last_us;
            const uint64_t now_us = time_us_64();
            const uint32_t frames = hdmi_frames();
            const uint32_t fifo = hdmi_fifo_status();
            const unsigned rate = (unsigned)(((uint64_t)(frames - s_last_frames) * 1000000000ull) /
                                             ((now_us - s_last_us) + 1u));

            LOG(LOG_CAT_MAIN, LOG_DEBUG,
                "terminal %u bytes needed, %u given: %s; clk_sys %u Hz; picture %dx%d %s",
                (unsigned)rt_term_size(), (unsigned)sizeof s_term_memory,
                (term != NULL) ? "running" : "too small", (unsigned)clock_get_hz(clk_sys),
                fits ? surface.width : 0, fits ? surface.height : 0,
                fits ? "on HDMI" : "does not fit");
            LOG(LOG_CAT_MAIN, LOG_DEBUG, "loop: slowest pass %lu us, log dropped %u bytes",
                (unsigned long)longest_pass_us, debug_log_dropped());
            longest_pass_us = 0u;
            LOG(LOG_CAT_HDMI, LOG_DEBUG,
                "hdmi: %dx%d, %u frames/s (x1000), fifo stat 0x%08x (WOF %u)", timing->width,
                timing->height, rate, (unsigned)fifo,
                ((fifo & HSTX_FIFO_STAT_WOF_BITS) != 0u) ? 1u : 0u);
#if RP2350PC_USB_KEYBOARD
            if (fits)
            {
                char band[96];
                uint32_t in = 0u;
                uint32_t out = 0u;

                usb_serial_counts(&in, &out);
                (void)snprintf(band, sizeof band,
                               "adapter %s  in %lu  out %lu  keyboards %d  frames/s %u  up %lu s",
                               usb_serial_is_open() ? "open" : "none", (unsigned long)in,
                               (unsigned long)out, usb_keyboard_count(), rate / 1000u,
                               (unsigned long)(now_ms / 1000u)); /* a cut line is still useful */
                draw_band_text(timing, &surface, band);
            }
            LOG(LOG_CAT_USB, LOG_DEBUG, "usb: %d keyboard(s), serial adapter %s, stick %s",
                usb_keyboard_count(), usb_serial_is_open() ? "open" : "none",
                usb_storage_is_ready() ? "mounted" : "none");
#endif
            s_last_frames = frames;
            s_last_us = now_us;
            /* clk_hstx measured by the frequency counter, not the SDK's own note of it. */
            LOG(LOG_CAT_HDMI, LOG_DEBUG,
                "hdmi: frames %u, clk_hstx measured %u kHz, hot plug GPIO21 %d", (unsigned)frames,
                (unsigned)frequency_count_khz(CLOCKS_FC0_SRC_VALUE_CLK_HSTX),
                gpio_get(21u) ? 1 : 0);
        }
#endif
    }
}
