/*
 * usb_serial.c - the first USB serial adapter that connects, as the terminal's line, through the
 * TinyUSB CDC host (class/cdc/cdc_host.h of the TinyUSB in tinyusb-version.txt).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "usb_serial.h"

#include "tusb.h"

#define NO_LINE 0xFFu
#define RING_BYTES 1024u /* a power of two: the indices wrap with a mask */

/* Bytes in, from tuh_cdc_rx_cb (inside tuh_task) to usb_serial_read (the main loop): one
   thread, so no locking. */
static uint8_t s_ring[RING_BYTES];
static uint32_t s_head;
static uint32_t s_tail;
static uint32_t s_lost;
/* The frame for the line; 9600 8N1 until usb_serial_set_frame. */
static cdc_line_coding_t s_frame = {.bit_rate = 9600u,
                                    .stop_bits = CDC_LINE_CODING_STOP_BITS_1,
                                    .parity = CDC_LINE_CODING_PARITY_NONE,
                                    .data_bits = 8u};
static uint8_t s_line = NO_LINE; /* TinyUSB CDC index of the line */
static cdc_line_coding_t s_coding; /* kept: the request is answered after the call returns */
static UsbSerialLog s_log;
static void *s_log_context;
/* Bytes in and out on the line, from start (shown on the screen to see whether the adapter
   talks at all). */
static volatile uint32_t s_in;
static volatile uint32_t s_out;

void usb_serial_counts(uint32_t *in, uint32_t *out)
{
    if (in != NULL)
    {
        *in = s_in;
    }
    if (out != NULL)
    {
        *out = s_out;
    }
}

static void say(const char *line)
{
    if (s_log != NULL)
    {
        s_log(line, s_log_context);
    }
}

void usb_serial_set_log(UsbSerialLog log, void *context)
{
    s_log = log;
    s_log_context = context;
}

size_t usb_serial_read(uint8_t *data, size_t cap)
{
    size_t n = 0u;

    while ((data != NULL) && (n < cap) && (s_head != s_tail))
    {
        data[n] = s_ring[s_tail & (RING_BYTES - 1u)];
        s_tail++;
        n++;
    }
    return n;
}

uint32_t usb_serial_lost(void)
{
    return s_lost;
}

bool usb_serial_is_open(void)
{
    return (s_line != NO_LINE) && tuh_cdc_mounted(s_line);
}

size_t usb_serial_write(const uint8_t *bytes, size_t length)
{
    if (!usb_serial_is_open() || (bytes == NULL))
    {
        return 0u;
    }
    const uint32_t taken = tuh_cdc_write(s_line, bytes, (uint32_t)length);

    s_out += taken;

    (void)tuh_cdc_write_flush(s_line); /* what was not sent now goes with the next call */
    return (size_t)taken;
}

static void coding_done(tuh_xfer_t *xfer);

/* Ask the adapter for the frame; DTR and RTS follow in coding_done. Every request passes a
   completion function (see tuh_cdc_mount_cb). */
static void send_frame(uint8_t idx)
{
    s_coding = s_frame;
    if (!tuh_cdc_set_line_coding(idx, &s_coding, coding_done, (uintptr_t)idx))
    {
        say("usb: serial adapter: line format request not taken");
    }
}

int usb_serial_set_frame(uint32_t baud, int data_bits, char parity, int stop_bits)
{
    uint8_t cdc_parity = CDC_LINE_CODING_PARITY_NONE;

    if ((baud == 0u) || (data_bits < 5) || (data_bits > 8) ||
        ((stop_bits != 1) && (stop_bits != 2)))
    {
        return -1;
    }
    switch (parity)
    {
    case 'N':
        cdc_parity = CDC_LINE_CODING_PARITY_NONE;
        break;
    case 'E':
        cdc_parity = CDC_LINE_CODING_PARITY_EVEN;
        break;
    case 'O':
        cdc_parity = CDC_LINE_CODING_PARITY_ODD;
        break;
    default:
        return -1;
    }
    s_frame = (cdc_line_coding_t){.bit_rate = baud,
                                  .stop_bits = (stop_bits == 2) ? CDC_LINE_CODING_STOP_BITS_2
                                                                : CDC_LINE_CODING_STOP_BITS_1,
                                  .parity = cdc_parity,
                                  .data_bits = (uint8_t)data_bits};
    if (usb_serial_is_open())
    {
        send_frame(s_line);
    }
    return 0;
}

/* DTR and RTS are set: the line is ready. */
static void connect_done(tuh_xfer_t *xfer)
{
    say((xfer->result == XFER_RESULT_SUCCESS) ? "usb: serial adapter open, DTR and RTS on"
                                              : "usb: serial adapter open, DTR/RTS refused");
}

/* The line format is set; now DTR and RTS. */
static void coding_done(tuh_xfer_t *xfer)
{
    const uint8_t idx = (uint8_t)xfer->user_data;

    say((xfer->result == XFER_RESULT_SUCCESS) ? "usb: serial adapter set to the line's frame"
                                              : "usb: serial adapter refused the line format");
    if (!tuh_cdc_connect(idx, connect_done, (uintptr_t)idx))
    {
        say("usb: serial adapter: DTR/RTS request not taken");
    }
}

/* A new adapter. Every request here passes a completion function: in TinyUSB a NULL one makes
 * the call wait (host/usbh.c, tuh_control_xfer), and waiting inside this callback, which runs
 * in tuh_task, ran TinyUSB inside itself; plugging an adapter in blacked out the screen (the
 * HDMI DMA stopped, 6 December 2026). So the format is set, then DTR and RTS, one after the
 * other. */
void tuh_cdc_mount_cb(uint8_t idx)
{
    if (s_line != NO_LINE)
    {
        say("usb: a second serial adapter is not used");
        return;
    }
    s_line = idx;
    say("usb: serial adapter came");
    send_frame(idx);
}

void tuh_cdc_umount_cb(uint8_t idx)
{
    if (idx == s_line)
    {
        s_line = NO_LINE;
        say("usb: serial adapter went");
    }
}

void tuh_cdc_rx_cb(uint8_t idx)
{
    uint8_t bytes[64];

    for (;;)
    {
        const uint32_t n = tuh_cdc_read(idx, bytes, sizeof bytes);

        if (n == 0u)
        {
            return;
        }
        if (idx == s_line)
        {
            s_in += n;
        }
        for (uint32_t i = 0u; (idx == s_line) && (i < n); i++)
        {
            if ((s_head - s_tail) < RING_BYTES)
            {
                s_ring[s_head & (RING_BYTES - 1u)] = bytes[i];
                s_head++;
            }
            else
            {
                s_lost++;
            }
        }
    }
}
