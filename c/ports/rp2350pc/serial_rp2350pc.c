/*
 * serial_rp2350pc.c - the serial lines of the RP2350pc for rtnet (conn_internal.h,
 * rt_serial_open), so the shared program code opens them as it opens /dev/ttyS0 on the PC:
 *
 *   serial:usb,9600,8N1    the USB serial adapter in one of the USB-A sockets (usb_serial.c,
 *                          keyboard build only)
 *   serial:uart1,9600,8N1  UART1 on UEXT2 pins 3 and 4 (uart_line.c)
 *
 * One line is open at a time. The "usb" line opens without an adapter plugged in: it reads
 * nothing and sends nothing until one comes, and takes the frame when it does.
 *
 * Sending never waits: rt_conn's write is called from inside USB handling (a key comes from
 * tuh_task), where waiting for USB to send would run TinyUSB inside itself. Bytes that do not
 * fit the send buffer are dropped and counted in the log.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include <stdio.h>
#include <string.h>

#include "conn_internal.h"
#include "debug_log.h"
#include "uart_line.h"
#if RP2350PC_USB_KEYBOARD
#include "usb_serial.h"
#endif

typedef enum
{
    LINE_NONE,
    LINE_USB,
    LINE_UART1
} LineKind;

static LineKind s_kind; /* the line open now; its value is the RtLine's line */

#if RP2350PC_DEBUG
/* The bytes of the line in hex, at most 16 of each piece, when the line category traces
   (Ctrl+Alt+T). Here, as every byte in and out of the board's lines passes these functions. */
static void trace_line(const char *way, const uint8_t *bytes, size_t length)
{
    char hex[16u * 3u + 1u];
    size_t used = 0u;

    if ((length == 0u) || !debug_log_is_enabled(LOG_CAT_LINE, LOG_TRACE))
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

/* Count of bytes a full send buffer dropped. */
static void note_dropped(size_t asked, size_t taken)
{
    if (taken < asked)
    {
        LOG(LOG_CAT_LINE, LOG_WARN, "line: send buffer full, %u bytes dropped",
            (unsigned)(asked - taken));
    }
}

static int line_read(void *line, uint8_t *data, size_t cap)
{
    size_t got = 0u;

    (void)line;
    switch (s_kind)
    {
#if RP2350PC_USB_KEYBOARD
    case LINE_USB:
        got = usb_serial_read(data, cap);
        break;
#endif
    case LINE_UART1:
        got = uart_line_read(data, cap);
        break;
    default:
        return RT_CONN_E_CLOSED;
    }
#if RP2350PC_DEBUG
    trace_line("in", data, got);
#endif
    return (int)got;
}

static int line_write(void *line, const uint8_t *data, size_t length)
{
    (void)line;
#if RP2350PC_DEBUG
    trace_line("out", data, length);
#endif
    switch (s_kind)
    {
#if RP2350PC_USB_KEYBOARD
    case LINE_USB:
        note_dropped(length, usb_serial_write(data, length));
        return 0;
#endif
    case LINE_UART1:
        note_dropped(length, uart_line_write(data, length));
        return 0;
    default:
        return RT_CONN_E_IO;
    }
}

static int line_break(void *line)
{
    (void)line;
    return (s_kind == LINE_UART1) ? ((uart_line_break() == 0) ? 0 : RT_CONN_E_IO)
                                  : RT_CONN_E_UNSUPPORTED; /* not asked of the USB adapter yet */
}

static int line_handle(const void *line)
{
    (void)line;
    return -1; /* no file descriptor on the board: the main loop polls */
}

static void line_close(void *line)
{
    (void)line;
    if (s_kind == LINE_UART1)
    {
        uart_line_close();
    }
    s_kind = LINE_NONE;
}

static const RtLineOps k_line_ops = {line_read,   line_write, line_break,
                                     line_handle, line_close, NULL};

int rt_serial_open(const RtConnAddress *address, RtLine *line, char *error, size_t cap)
{
    if (s_kind != LINE_NONE)
    {
        (void)snprintf(error, cap, "a serial line is already open");
        return RT_CONN_E_IO;
    }
    if (strcmp(address->host, "uart1") == 0)
    {
        if (uart_line_open((uint32_t)address->baud, address->data_bits, address->parity,
                           address->stop_bits) != 0)
        {
            (void)snprintf(error, cap, "uart1 can not take %d %d%c%d", address->baud,
                           address->data_bits, address->parity, address->stop_bits);
            return RT_CONN_E_ADDRESS;
        }
        s_kind = LINE_UART1;
    }
#if RP2350PC_USB_KEYBOARD
    else if (strcmp(address->host, "usb") == 0)
    {
        if (usb_serial_set_frame((uint32_t)address->baud, address->data_bits, address->parity,
                                 address->stop_bits) != 0)
        {
            (void)snprintf(error, cap, "the USB adapter can not take %d %d%c%d", address->baud,
                           address->data_bits, address->parity, address->stop_bits);
            return RT_CONN_E_ADDRESS;
        }
        s_kind = LINE_USB;
    }
#endif
    else
    {
        (void)snprintf(error, cap, "no serial line \"%s\" on this board (usb or uart1)",
                       address->host);
        return RT_CONN_E_ADDRESS;
    }
    line->ops = &k_line_ops;
    line->line = &s_kind;
    LOG(LOG_CAT_LINE, LOG_INFO, "line: %s open, %d %d%c%d", address->host, address->baud,
        address->data_bits, address->parity, address->stop_bits);
    return 0;
}
