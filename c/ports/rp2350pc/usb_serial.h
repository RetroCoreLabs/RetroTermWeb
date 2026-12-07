/*
 * usb_serial.h - a USB serial adapter (USB to RS-232 or TTL) on the RP2350pc's USB-A sockets as
 * the terminal's line: CDC-ACM, FTDI, CP210x, CH34x or PL2303 (TinyUSB host drivers). Uses the
 * USB host started by usb_keyboard_start.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef USB_SERIAL_H
#define USB_SERIAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** Called with a line of text about the adapter, for a test screen. */
typedef void (*UsbSerialLog)(const char *line, void *context);

/** Called from usb_keyboard_poll with bytes that came in on the line. */
typedef void (*UsbSerialReceive)(const uint8_t *bytes, size_t length, void *context);

/**
 * @brief Where incoming bytes go, and the line's speed. The first adapter that connects is the
 *        line; it is set to baud, 8 data bits, no parity, 1 stop bit, DTR and RTS on.
 * @param receive Called with incoming bytes.
 * @param context Given to it.
 * @param baud    Bits a second.
 */
void usb_serial_setup(UsbSerialReceive receive, void *context, uint32_t baud);

/**
 * @brief Where the lines about the adapter go; NULL for nowhere.
 * @param log     The function.
 * @param context Given to it.
 */
void usb_serial_set_log(UsbSerialLog log, void *context);

/**
 * @brief Is an adapter connected?
 * @return true when there is a line.
 */
bool usb_serial_is_open(void);

/**
 * @brief Send bytes on the line.
 * @param bytes  The bytes.
 * @param length How many.
 * @return Bytes taken (the rest did not fit the adapter's send buffer), 0 with no line.
 */
size_t usb_serial_write(const uint8_t *bytes, size_t length);

/**
 * @brief Bytes received from and taken for sending on the line since start.
 * @param in  Set when not NULL.
 * @param out Set when not NULL.
 */
void usb_serial_counts(uint32_t *in, uint32_t *out);

#endif
