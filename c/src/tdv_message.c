/*
 * tdv_message.c - the privacy message of the TDV, 2215 8.5 and 7.9.2.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include <string.h>

#include "term_internal.h"

void rt_tdv_message_start(RtTerm *t)
{
    int last = t->rows - 1;

    memcpy(t->message_under, rt_cell_at(t, last, 0), sizeof t->message_under);
    t->message_size = t->sizes[t->screen][last];
    rt_blank_rows(t, last, last);
}

/* Characters outside 20 to 7E are ignored; past the end the last position is overwritten. */
void rt_tdv_message_byte(RtTerm *t, uint8_t byte)
{
    int col = (int)t->p.text_length;

    if ((byte < 0x20u) || (byte > 0x7Eu))
    {
        return;
    }
    rt_cell_at(t, t->rows - 1, (col < t->cols) ? col : t->cols - 1)->codepoint = byte;
    rt_touch(t, t->rows - 1);
    if (col < t->cols)
    {
        t->p.text_length++;
    }
}

/* Put the last line back. */
void rt_tdv_message_end(RtTerm *t)
{
    int last = t->rows - 1;

    memcpy(rt_cell_at(t, last, 0), t->message_under, sizeof t->message_under);
    t->sizes[t->screen][last] = t->message_size;
    t->fields_dirty = true;
    rt_touch(t, last);
}

/* The CLEAR key: the line comes back and the bytes that waited are carried out. */
void rt_tdv_message_clear(RtTerm *t)
{
    uint8_t bytes[RT_RECEIVE_BUFFER];
    size_t count = t->waiting_count;

    if (!t->message_shown)
    {
        return;
    }
    rt_tdv_message_end(t);
    t->message_shown = false;
    memcpy(bytes, t->waiting, count);
    t->waiting_count = 0u;
    rt_term_feed(t, bytes, count);
}
