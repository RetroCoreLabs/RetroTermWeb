/*
 * ansi_out.c - a copied screen written as ANSI codes and UTF-8.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "ansi_out.h"

#include <stdio.h>
#include <string.h>

#define REPLACEMENT   0xFFFDu
#define PICTURE_FIRST 0x2400u /* SYMBOL FOR NULL; the pictures of 01 to 1F follow */
#define PICTURE_DEL   0x2421u
#define PEN_MAX       64u

/* Bytes that go into a buffer of fixed size; a write that does not fit leaves it unchanged. */
typedef struct
{
    char *buf;
    size_t cap;
    size_t used;
    bool full;
} Writer;

static void put_bytes(Writer *w, const char *bytes, size_t length)
{
    if (w->full || (length > (w->cap - w->used)))
    {
        w->full = true;
        return;
    }
    memcpy(&w->buf[w->used], bytes, length);
    w->used += length;
}

static void put_text(Writer *w, const char *text)
{
    put_bytes(w, text, strlen(text));
}

static void put_number(Writer *w, int value)
{
    char text[16];
    const int length = snprintf(text, sizeof text, "%d", value);

    put_bytes(w, text, (size_t)length);
}

static void put_utf8(Writer *w, uint32_t c)
{
    char bytes[4];
    size_t length = 1u;

    if (c < 0x80u)
    {
        bytes[0] = (char)c;
    }
    else if (c < 0x800u)
    {
        bytes[0] = (char)(0xC0u | (c >> 6u));
        bytes[1] = (char)(0x80u | (c & 0x3Fu));
        length = 2u;
    }
    else if (c < 0x10000u)
    {
        bytes[0] = (char)(0xE0u | (c >> 12u));
        bytes[1] = (char)(0x80u | ((c >> 6u) & 0x3Fu));
        bytes[2] = (char)(0x80u | (c & 0x3Fu));
        length = 3u;
    }
    else
    {
        bytes[0] = (char)(0xF0u | (c >> 18u));
        bytes[1] = (char)(0x80u | ((c >> 12u) & 0x3Fu));
        bytes[2] = (char)(0x80u | ((c >> 6u) & 0x3Fu));
        bytes[3] = (char)(0x80u | (c & 0x3Fu));
        length = 4u;
    }
    put_bytes(w, bytes, length);
}

/* CUP; row and col from 0. */
static void put_cursor(Writer *w, int row, int col)
{
    put_text(w, "\x1b[");
    put_number(w, row + 1);
    put_text(w, ";");
    put_number(w, col + 1);
    put_text(w, "H");
}

uint32_t ansi_out_char(const RtCell *cell)
{
    if ((cell == NULL) || (cell->codepoint == 0u))
    {
        return 0x20u;
    }
    const uint32_t c = rt_cell_unicode(cell);

    if (c == 0u)
    {
        return REPLACEMENT;
    }
    if (c < 0x20u)
    {
        return PICTURE_FIRST + c;
    }
    if (c == 0x7Fu)
    {
        return PICTURE_DEL;
    }
    if (((c >= 0x80u) && (c < 0xA0u)) || ((c >= 0xD800u) && (c <= 0xDFFFu)) || (c > 0x10FFFFu))
    {
        return REPLACEMENT;
    }
    return c;
}

/* The SGR parameters of a colour; base is 30 for the text, 40 for the background. */
static void put_color(Writer *w, RtColor color, int base)
{
    const unsigned kind = color & 0xFFu;
    const int index = (int)((color >> 8u) & 0xFFu);

    if ((kind == 1u) && (index < 8))
    {
        put_text(w, ";");
        put_number(w, base + index);
    }
    else if ((kind == 1u) && (index < 16))
    {
        put_text(w, ";");
        put_number(w, base + 60 + index - 8); /* 90 to 97, 100 to 107 */
    }
    else if (kind == 1u)
    {
        put_text(w, ";");
        put_number(w, base + 8);
        put_text(w, ";5;");
        put_number(w, index);
    }
    else if (kind == 2u)
    {
        put_text(w, ";");
        put_number(w, base + 8);
        put_text(w, ";2;");
        put_number(w, index);
        put_text(w, ";");
        put_number(w, (int)((color >> 16u) & 0xFFu));
        put_text(w, ";");
        put_number(w, (int)(color >> 24u));
    }
    else
    {
        /* the default colour: SGR 0 has set it */
    }
}

/* The whole pen of a cell as one SGR, starting from 0, so that nothing is left of the last. */
static void put_pen(Writer *w, const RtCell *cell, bool reverse_screen)
{
    static const struct
    {
        uint16_t attr;
        const char *sgr;
    } k_attrs[] = {
        {RT_ATTR_BOLD, ";1"},      {RT_ATTR_DIM, ";2"},   {RT_ATTR_ITALIC, ";3"},
        {RT_ATTR_UNDERLINE, ";4"}, {RT_ATTR_BLINK, ";5"}, {RT_ATTR_HIDDEN, ";8"},
        {RT_ATTR_STRIKE, ";9"},
    };
    const bool reverse = ((cell->attrs & RT_ATTR_REVERSE) != 0u) != reverse_screen;

    put_text(w, "\x1b[0");
    for (size_t i = 0u; i < (sizeof k_attrs / sizeof k_attrs[0]); i++)
    {
        if ((cell->attrs & k_attrs[i].attr) != 0u)
        {
            put_text(w, k_attrs[i].sgr);
        }
    }
    if (reverse)
    {
        put_text(w, ";7");
    }
    put_color(w, cell->fg, 30);
    put_color(w, cell->bg, 40);
    put_text(w, "m");
}

static void put_line_size(Writer *w, RtLineSize size)
{
    static const char *const k_sizes[] = {"\x1b#5", "\x1b#6", "\x1b#3", "\x1b#4"};

    put_text(w, k_sizes[((unsigned)size < 4u) ? (unsigned)size : 0u]);
}

/* One row, from its first column, into its own writer. */
static void write_row(Writer *w, const RtScreen *screen, int row, int win_cols)
{
    static const RtCell k_blank = {.codepoint = 0x20u};
    char pen[PEN_MAX] = "";
    const bool single = (screen->sizes[row] == RT_LINE_SINGLE);
    const int cells = single ? screen->cols : (screen->cols / 2);
    const int shown = single ? win_cols : (win_cols / 2);

    put_cursor(w, row, 0);
    put_line_size(w, screen->sizes[row]);
    for (int col = 0; (col < cells) && (col < shown); col++)
    {
        /* With the video off (STX and ETX of the TDV) the window shows only the background. */
        const RtCell *cell = screen->state.video_on ? &screen->cells[row][col] : &k_blank;
        char next[PEN_MAX];
        Writer p = {next, sizeof next - 1u, 0u, false};

        put_pen(&p, cell, screen->state.reverse_screen);
        next[p.used] = '\0';
        if (strcmp(next, pen) != 0)
        {
            put_text(w, next);
            memcpy(pen, next, sizeof pen);
        }
        put_utf8(w, ansi_out_char(cell));
    }
    put_text(w, "\x1b[0m");
    if (cells < shown)
    {
        put_text(w, "\x1b[K"); /* what an earlier, longer row left */
    }
}

static void write_status(Writer *w, const char *status, int row, int win_cols)
{
    int col = 0;

    put_cursor(w, row, 0);
    put_text(w, "\x1b#5\x1b[0;7m");
    for (; (status[col] != '\0') && (col < win_cols); col++)
    {
        const char c = status[col];

        put_utf8(w, ((c >= 0x20) && (c <= 0x7E)) ? (uint32_t)c : (uint32_t)'?');
    }
    for (; col < win_cols; col++)
    {
        put_text(w, " ");
    }
    put_text(w, "\x1b[0m");
}

/* DECSCUSR: 1 blinking block, 2 block, 3 blinking underline, 4 underline, 5 and 6 the bar. */
static int cursor_shape(RtCursorStyle style)
{
    static const int k_shapes[] = {2, 4, 6, 1, 3, 5};

    return k_shapes[((unsigned)style < 6u) ? (unsigned)style : 0u];
}

void ansi_out_reset(AnsiOut *out)
{
    if (out != NULL)
    {
        out->valid = false;
    }
}

/* Write the rows that changed; a row that does not fit is left for the next frame. */
static bool write_rows(AnsiOut *out, Writer *w, const RtScreen *screen, int rows, int win_cols)
{
    bool any = false;

    for (int row = 0; row < rows; row++)
    {
        if (out->row_written[row] && (out->row_version[row] == screen->row_version[row]))
        {
            continue;
        }
        Writer r = {out->row_bytes, sizeof out->row_bytes, 0u, false};

        write_row(&r, screen, row, win_cols);
        put_bytes(w, out->row_bytes, r.used);
        if (w->full)
        {
            return any;
        }
        out->row_written[row] = true;
        out->row_version[row] = screen->row_version[row];
        any = true;
    }
    return any;
}

static bool write_cursor(AnsiOut *out, Writer *w, const RtScreen *screen, int rows, bool moved)
{
    const RtState *state = &screen->state;
    const bool shown = state->cursor_visible && state->video_on && (state->row < rows) &&
                       (state->col < out->win_cols);
    const int row = shown ? state->row : -1;
    const int col = shown ? state->col : -1;
    const int style = (int)state->cursor_style;

    if (!moved && (row == out->cursor_row) && (col == out->cursor_col) &&
        (style == out->cursor_style))
    {
        return false;
    }
    if (style != out->cursor_style)
    {
        put_text(w, "\x1b[");
        put_number(w, cursor_shape(state->cursor_style));
        put_text(w, " q");
    }
    if (shown)
    {
        put_cursor(w, row, col);
        put_text(w, "\x1b[?25h");
    }
    out->cursor_row = row;
    out->cursor_col = col;
    out->cursor_style = style;
    return true;
}

size_t ansi_out_frame(AnsiOut *out, const RtScreen *screen, const char *status, int win_rows,
                      int win_cols, char *buf, size_t cap)
{
    if ((out == NULL) || (screen == NULL) || (buf == NULL) || (win_rows < 1) || (win_cols < 1))
    {
        return 0u;
    }
    Writer w = {buf, cap, 0u, false};
    const int rows = (screen->rows < win_rows) ? screen->rows : win_rows;
    const bool has_status = (status != NULL) && (win_rows > screen->rows);

    if (!out->valid || (out->win_rows != win_rows) || (out->win_cols != win_cols))
    {
        out->valid = false;
        out->win_rows = win_rows;
        out->win_cols = win_cols;
        out->status[0] = '\0';
        out->cursor_row = -1;
        out->cursor_style = -1;
        memset(out->row_written, 0, sizeof out->row_written);
        put_text(&w, "\x1b[?25l\x1b[0m\x1b[H\x1b[2J");
    }
    const size_t start = w.used;

    put_text(&w, "\x1b[?25l"); /* no cursor jumping about while rows are written */
    bool any = write_rows(out, &w, screen, rows, win_cols);

    out->valid = true;
    if (has_status && (strncmp(status, out->status, ANSI_STATUS_MAX) != 0) && !w.full)
    {
        write_status(&w, status, screen->rows, win_cols);
        if (!w.full)
        {
            (void)snprintf(out->status, sizeof out->status, "%s", status);
            any = true;
        }
    }
    /* A cursor that is to stay hidden needs only the DECTCEM written above. */
    const bool cursor = write_cursor(out, &w, screen, rows, any);

    if (!any && !cursor)
    {
        w.used = start; /* nothing changed: not even the hiding of the cursor is sent */
    }
    return w.used;
}
