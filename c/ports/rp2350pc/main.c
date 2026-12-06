/*
 * main.c - ndtermx on the Olimex RP2350pc. First step of PLAN.md phase 9 item 5: the terminal
 * library built for the RP2350 and a terminal made in fixed memory, with the user LED blinking
 * to show the program runs. HDMI, the keyboard and the serial lines come next.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include <stdalign.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "pico/stdlib.h"
#include "retroterm/rt_term.h"

/* Memory of the terminal: rt_term_size() at 80 columns is about 122 KB (port-analysis.md
 * section 1.3); the check in main says if it ever grows past this. */
#define TERM_BYTES (160u * 1024u)

static alignas(max_align_t) uint8_t s_term_memory[TERM_BYTES];

int main(void)
{
    static const char k_hello[] = "ndtermx on the Olimex RP2350pc\r\n";

    stdio_init_all();
    gpio_init(PICO_DEFAULT_LED_PIN);
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);

    RtTerm *const term = rt_term_init(s_term_memory, sizeof s_term_memory, RT_MODEL_TDV2200,
                                      NULL, NULL);

    /* The line is printed again every 2 seconds below, so that a COM port opened after the
       start of the program (USB serial) still sees it. */
    if (term == NULL)
    {
        printf("terminal needs %u bytes, has %u\n", (unsigned)rt_term_size(),
               (unsigned)sizeof s_term_memory);
    }
    else
    {
        rt_term_feed(term, (const uint8_t *)k_hello, sizeof k_hello - 1u);
        printf("terminal %u bytes, %d x %d\n", (unsigned)rt_term_size(), rt_term_cols(term),
               rt_term_rows(term));
    }
    /* Fast blink: no terminal; slow blink: running. */
    const uint32_t half_ms = (term == NULL) ? 100u : 500u;

    for (uint32_t blink = 0u;; blink++)
    {
        gpio_put(PICO_DEFAULT_LED_PIN, true);
        sleep_ms(half_ms);
        gpio_put(PICO_DEFAULT_LED_PIN, false);
        sleep_ms(half_ms);
        if ((blink % 2u) == 1u)
        {
            printf("terminal %u bytes needed, %u given: %s\n", (unsigned)rt_term_size(),
                   (unsigned)sizeof s_term_memory, (term != NULL) ? "running" : "too small");
        }
    }
}
