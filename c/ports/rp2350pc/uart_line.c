/*
 * uart_line.c - UART1 on UEXT2 as the terminal's line (uart_line.h).
 *
 * Pins: GPIO38 TX and GPIO39 RX are UART1 through the UART_AUX pin function, not the plain UART
 * one: the pico-sdk picks UART_AUX for a GPIO whose bit 1 is set (UART_FUNCSEL_NUM,
 * hardware/uart.h of pico-sdk 2.3.1), and 38 and 39 have it.
 *
 * The send side: the PL011 raises its transmit interrupt when the FIFO level falls through the
 * set level, not because it is low when the interrupt is switched on (unverified on the RP2350,
 * taken as the safe reading). So kick() first fills the FIFO by hand and then switches the
 * interrupt on, and the interrupt keeps it filled until the buffer is empty.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "uart_line.h"

#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/uart.h"
#include "pico/time.h"

#define LINE_UART   uart1
#define TX_PIN      38u
#define RX_PIN      39u
#define RING_BYTES  1024u /* a power of two: the indices wrap with a mask */
#define BREAK_MS    250u  /* longer than one character at 300 baud (33 ms): a choice */

/* The log (stdio, debug_log.c) must never share the line's UART or pins (Ronny, 7 December
   2026). It is on UART0, GPIO0/1 on UEXT1 (boards/olimex_rp2350pc.h); a board header that moved
   it onto UART1 or these pins stops the build here. */
#if defined(PICO_DEFAULT_UART) && (PICO_DEFAULT_UART == 1)
#error "stdio (the log) is on UART1, the terminal's line: put it back on UART0"
#endif
#if (PICO_DEFAULT_UART_TX_PIN == 38) || (PICO_DEFAULT_UART_TX_PIN == 39) || \
    (PICO_DEFAULT_UART_RX_PIN == 38) || (PICO_DEFAULT_UART_RX_PIN == 39)
#error "stdio (the log) uses GPIO38 or GPIO39, the terminal's line pins"
#endif

typedef struct
{
    uint8_t data[RING_BYTES];
    volatile uint32_t head; /* written by the producer only */
    volatile uint32_t tail; /* written by the consumer only */
} Ring;

static Ring s_rx; /* producer: the interrupt; consumer: uart_line_read */
static Ring s_tx; /* producer: uart_line_write; consumer: the interrupt and kick() */
static volatile uint32_t s_lost;
static bool s_open;

static uint32_t ring_used(const Ring *ring)
{
    return ring->head - ring->tail;
}

/* Bytes from the send buffer into the FIFO while it has room; the transmit interrupt on while
   bytes are left. Called with the UART interrupt off, or from it. */
static void fill_fifo(void)
{
    while ((ring_used(&s_tx) > 0u) && uart_is_writable(LINE_UART))
    {
        uart_get_hw(LINE_UART)->dr = s_tx.data[s_tx.tail & (RING_BYTES - 1u)];
        s_tx.tail++;
    }
    uart_set_irqs_enabled(LINE_UART, true, ring_used(&s_tx) > 0u);
}

static void on_uart_irq(void)
{
    while (uart_is_readable(LINE_UART))
    {
        const uint32_t word = uart_get_hw(LINE_UART)->dr;

        if ((word & UART_UARTDR_OE_BITS) != 0u)
        {
            s_lost++; /* the FIFO overflowed before this byte */
        }
        if (ring_used(&s_rx) < RING_BYTES)
        {
            s_rx.data[s_rx.head & (RING_BYTES - 1u)] = (uint8_t)(word & 0xFFu);
            s_rx.head++;
        }
        else
        {
            s_lost++;
        }
    }
    fill_fifo();
}

static void kick(void)
{
    irq_set_enabled(UART_IRQ_NUM(LINE_UART), false);
    fill_fifo();
    irq_set_enabled(UART_IRQ_NUM(LINE_UART), true);
}

int uart_line_open(uint32_t baud, int data_bits, char parity, int stop_bits)
{
    uart_parity_t sdk_parity = UART_PARITY_NONE;

    if ((baud < 300u) || (baud > 921600u) || (data_bits < 5) || (data_bits > 8) ||
        ((stop_bits != 1) && (stop_bits != 2)))
    {
        return -1;
    }
    switch (parity)
    {
    case 'N':
        sdk_parity = UART_PARITY_NONE;
        break;
    case 'E':
        sdk_parity = UART_PARITY_EVEN;
        break;
    case 'O':
        sdk_parity = UART_PARITY_ODD;
        break;
    default:
        return -1;
    }
    uart_line_close();
    (void)uart_init(LINE_UART, baud); /* the speed it gives can differ a little: not reported */
    uart_set_format(LINE_UART, (uint)data_bits, (uint)stop_bits, sdk_parity);
    uart_set_hw_flow(LINE_UART, false, false);
    uart_set_fifo_enabled(LINE_UART, true);
    gpio_set_function(TX_PIN, UART_FUNCSEL_NUM(LINE_UART, TX_PIN));
    gpio_set_function(RX_PIN, UART_FUNCSEL_NUM(LINE_UART, RX_PIN));
    gpio_pull_up(RX_PIN); /* an open RX pin reads as an idle line, not as noise */
    irq_set_exclusive_handler(UART_IRQ_NUM(LINE_UART), on_uart_irq);
    uart_set_irqs_enabled(LINE_UART, true, false);
    irq_set_enabled(UART_IRQ_NUM(LINE_UART), true);
    s_open = true;
    return 0;
}

void uart_line_close(void)
{
    if (!s_open)
    {
        return;
    }
    irq_set_enabled(UART_IRQ_NUM(LINE_UART), false);
    uart_set_irqs_enabled(LINE_UART, false, false);
    irq_remove_handler(UART_IRQ_NUM(LINE_UART), on_uart_irq);
    uart_deinit(LINE_UART);
    s_rx.head = 0u;
    s_rx.tail = 0u;
    s_tx.head = 0u;
    s_tx.tail = 0u;
    s_lost = 0u;
    s_open = false;
}

size_t uart_line_read(uint8_t *data, size_t cap)
{
    size_t n = 0u;

    while ((data != NULL) && (n < cap) && (ring_used(&s_rx) > 0u))
    {
        data[n] = s_rx.data[s_rx.tail & (RING_BYTES - 1u)];
        s_rx.tail++;
        n++;
    }
    return n;
}

size_t uart_line_write(const uint8_t *data, size_t length)
{
    size_t n = 0u;

    if (!s_open || (data == NULL))
    {
        return 0u;
    }
    while ((n < length) && (ring_used(&s_tx) < RING_BYTES))
    {
        s_tx.data[s_tx.head & (RING_BYTES - 1u)] = data[n];
        s_tx.head++;
        n++;
    }
    kick();
    return n;
}

int uart_line_break(void)
{
    if (!s_open)
    {
        return -1;
    }
    uart_set_break(LINE_UART, true);
    sleep_ms(BREAK_MS); /* under the 2 s watchdog */
    uart_set_break(LINE_UART, false);
    return 0;
}

uint32_t uart_line_lost(void)
{
    return s_lost;
}
