/*
 * term.c - the screen grid, the public functions and the operations the models share.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "retroterm/rt_term.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "term_internal.h"

static const RtCell k_blank = {.codepoint = 0x20u};

RtCell *rt_cell_at(RtTerm *t, int row, int col)
{
    return &t->screens[t->screen][row][col];
}

void rt_touch(RtTerm *t, int row)
{
    t->dirty[row] = true;
}

void rt_touch_all(RtTerm *t)
{
    for (int row = 0; row < t->rows; row++)
    {
        t->dirty[row] = true;
    }
}

/* Erase the cells from to to of a row, both included. */
void rt_blank(RtTerm *t, int row, int from, int to)
{
    for (int col = from; col <= to; col++)
    {
        *rt_cell_at(t, row, col) = k_blank;
    }
    t->fields_dirty = true;
    rt_touch(t, row);
}

/* Erase whole rows; they become single width. */
void rt_blank_rows(RtTerm *t, int from, int to)
{
    for (int row = from; row <= to; row++)
    {
        rt_blank(t, row, 0, RT_MAX_COLS - 1);
        t->sizes[t->screen][row] = RT_LINE_SINGLE;
    }
}

void rt_roll_up(RtTerm *t, int top, int bottom)
{
    RtCell(*screen)[RT_MAX_COLS] = t->screens[t->screen];
    RtLineSize *sizes = t->sizes[t->screen];

    if (top == 0 && t->screen == 0 && t->cb.line_off != NULL)
    {
        t->cb.line_off(t->cb.ctx, screen[0], t->cols);
    }
    memmove(screen[top], screen[top + 1], (size_t)(bottom - top) * sizeof screen[0]);
    memmove(&sizes[top], &sizes[top + 1], (size_t)(bottom - top) * sizeof sizes[0]);
    rt_blank_rows(t, bottom, bottom);
    for (int row = top; row <= bottom; row++)
    {
        rt_touch(t, row);
    }
}

void rt_roll_down(RtTerm *t, int top, int bottom)
{
    RtCell(*screen)[RT_MAX_COLS] = t->screens[t->screen];
    RtLineSize *sizes = t->sizes[t->screen];

    memmove(screen[top + 1], screen[top], (size_t)(bottom - top) * sizeof screen[0]);
    memmove(&sizes[top + 1], &sizes[top], (size_t)(bottom - top) * sizeof sizes[0]);
    rt_blank_rows(t, top, top);
    for (int row = top; row <= bottom; row++)
    {
        rt_touch(t, row);
    }
}

/* Insert count erased cells at col; cells up to end, included, move right. */
void rt_insert_cells(RtTerm *t, int row, int col, int count, int end)
{
    RtCell *line = rt_cell_at(t, row, 0);
    int size = end - col + 1;

    if (count > size)
    {
        count = size;
    }
    memmove(&line[col + count], &line[col], (size_t)(size - count) * sizeof line[0]);
    rt_blank(t, row, col, col + count - 1);
}

/* Delete count cells at col; cells up to end, included, move left. */
void rt_delete_cells(RtTerm *t, int row, int col, int count, int end)
{
    RtCell *line = rt_cell_at(t, row, 0);
    int size = end - col + 1;

    if (count > size)
    {
        count = size;
    }
    memmove(&line[col], &line[col + count], (size_t)(size - count) * sizeof line[0]);
    rt_blank(t, row, end - count + 1, end);
}

/* The last column the cursor can be in. A wide TDV line has 39 positions (2215 7.8). */
int rt_last_col(const RtTerm *t, int row)
{
    if (t->sizes[t->screen][row] == RT_LINE_SINGLE)
    {
        return t->cols - 1;
    }
    return (t->model == RT_MODEL_TDV2200) ? 38 : (t->cols / 2) - 1;
}

void rt_move_to(RtTerm *t, int row, int col)
{
    if (row < 0)
    {
        row = 0;
    }
    if (row >= t->rows)
    {
        row = t->rows - 1;
    }
    if (col > rt_last_col(t, row))
    {
        col = rt_last_col(t, row);
    }
    if (col < 0)
    {
        col = 0;
    }
    t->row = row;
    t->col = col;
    t->wrap_pending = false;
}

void rt_tab_forward(RtTerm *t)
{
    int col = t->col + 1;

    while (col < t->cols && !t->tabs[col])
    {
        col++;
    }
    rt_move_to(t, t->row, (col < t->cols) ? col : t->cols - 1);
}

/* A stop every eighth column, as in TS. */
void rt_default_tabs(RtTerm *t)
{
    for (int col = 0; col < RT_MAX_COLS; col++)
    {
        t->tabs[col] = (col > 0) && ((col % 8) == 0);
    }
}

void rt_set_lamp(RtTerm *t, int lamp, RtLampState state)
{
    if (t->lamps[lamp] != state)
    {
        t->lamps[lamp] = state;
        if (t->cb.lamps != NULL)
        {
            t->cb.lamps(t->cb.ctx);
        }
    }
}

void rt_send(RtTerm *t, const char *text)
{
    if (t->cb.send != NULL)
    {
        t->cb.send(t->cb.ctx, (const uint8_t *)text, strlen(text));
    }
}

void rt_report(RtTerm *t, const char *name)
{
    t->unhandled++;
    if (t->cb.unhandled != NULL)
    {
        t->cb.unhandled(t->cb.ctx, name);
    }
}

/* Report a sequence as lead, marker, parameters, intermediates and final byte. */
void rt_report_sequence(RtTerm *t, const char *lead, uint8_t final)
{
    char name[96];
    int used = snprintf(name, sizeof name, "%s ", lead);

    if (t->p.marker != 0u)
    {
        used += snprintf(&name[used], sizeof name - (size_t)used, "%c", t->p.marker);
    }
    for (int i = 0; i < t->p.count && used < 64; i++)
    {
        used += snprintf(&name[used], sizeof name - (size_t)used, "%s%d", (i > 0) ? ";" : "",
                         t->p.params[i]);
    }
    for (int i = 0; i < t->p.inter_count; i++)
    {
        used += snprintf(&name[used], sizeof name - (size_t)used, "%c", t->p.inter[i]);
    }
    /* A truncated name is still a name, so the result is not needed. */
    (void)snprintf(&name[used], sizeof name - (size_t)used, "%c", final);
    rt_report(t, name);
}

void rt_report_mode(RtTerm *t, int mode, bool set)
{
    char name[32];

    /* The longest text is shorter than the array. */
    (void)snprintf(name, sizeof name, "mode %s%d %s", (t->p.marker == '?') ? "?" : "", mode,
                   set ? "set" : "reset");
    rt_report(t, name);
}

RtSwitches rt_term_default_switches(RtModel model)
{
    RtSwitches switches = {.extended = true, .grm = RT_GRM_SGR};

    switches.end_wrap = (model == RT_MODEL_VT100);
    return switches;
}

RtTerm *rt_term_create(RtModel model, const RtSwitches *switches, const RtCallbacks *callbacks)
{
    RtTerm *t = calloc(1, sizeof *t);

    if (t == NULL)
    {
        return NULL;
    }
    t->model = model;
    t->initial = (switches != NULL) ? *switches : rt_term_default_switches(model);
    if (callbacks != NULL)
    {
        t->cb = *callbacks;
    }
    rt_term_reset(t);
    return t;
}

void rt_term_destroy(RtTerm *term)
{
    free(term);
}

/* Everything that is neither a screen, a setting nor a callback goes to its power-on value. */
void rt_term_reset(RtTerm *term)
{
    RtTerm *t = term;

    t->rows = (t->model == RT_MODEL_TDV2200) ? 25 : 24;
    t->cols = 80;
    t->sw = t->initial;
    t->screen = 1;
    rt_blank_rows(t, 0, RT_MAX_ROWS - 1);
    t->screen = 0;
    rt_blank_rows(t, 0, RT_MAX_ROWS - 1);
    memset(&t->p, 0, sizeof t->p);
    memset(&t->saved, 0, sizeof t->saved);
    t->row = 0;
    t->col = 0;
    t->wrap_pending = false;
    t->cursor_visible = true;
    t->cursor_style = RT_CURSOR_BLOCK;
    t->attrs = 0u;
    t->fg = 0u;
    t->bg = 0u;
    t->top = 0;
    t->bottom = t->rows - 1;
    rt_default_tabs(t);
    t->app_cursor = false;
    t->app_keypad = false;
    t->insert = false;
    t->new_line = false;
    t->origin = false;
    t->reverse_screen = false;
    t->video_on = true;
    t->auto_repeat = true;
    t->smooth_scroll = false;
    memset(t->sets, 0, sizeof t->sets);
    if (t->model == RT_MODEL_TDV2200)
    {
        t->sets[2] = 1; /* GraphicsI and GraphicsII, as TDV2200Emulator.ts */
        t->sets[3] = 2;
    }
    t->active_set = 0;
    t->single_shift = 0;
    memset(t->lamps, 0, sizeof t->lamps);
    memset(t->push_length, 0, sizeof t->push_length);
    memset(&t->tdv, 0, sizeof t->tdv);
    t->so_active = false;
    t->dle_left = 0;
    t->has_work = false;
    t->has_rect = false;
    t->message_shown = false;
    t->waiting_count = 0u;
    t->unhandled = 0u;
    rt_touch_all(t);
}

void rt_term_feed(RtTerm *term, const uint8_t *data, size_t length)
{
    for (size_t i = 0; i < length; i++)
    {
        rt_parse(term, data[i]);
    }
    if (term->fields_dirty && term->model == RT_MODEL_TDV2200 && term->sw.grm == RT_GRM_ATTR)
    {
        rt_tdv_refresh_fields(term);
    }
    term->fields_dirty = false;
}

int rt_term_rows(const RtTerm *term)
{
    return term->rows;
}

int rt_term_cols(const RtTerm *term)
{
    return term->cols;
}

const RtCell *rt_term_row(const RtTerm *term, int row)
{
    if (row < 0 || row >= term->rows)
    {
        return NULL;
    }
    return term->screens[term->screen][row];
}

RtLineSize rt_term_line_size(const RtTerm *term, int row)
{
    if (row < 0 || row >= term->rows)
    {
        return RT_LINE_SINGLE;
    }
    return term->sizes[term->screen][row];
}

bool rt_term_row_is_dirty(const RtTerm *term, int row)
{
    return row >= 0 && row < term->rows && term->dirty[row];
}

void rt_term_clear_dirty(RtTerm *term)
{
    memset(term->dirty, 0, sizeof term->dirty);
}

void rt_term_state(const RtTerm *term, RtState *state)
{
    state->row = term->row;
    state->col = term->col;
    state->cursor_visible = term->cursor_visible;
    state->cursor_style = term->cursor_style;
    state->reverse_screen = term->reverse_screen;
    state->video_on = term->video_on;
    state->app_cursor = term->app_cursor;
    state->app_keypad = term->app_keypad;
    state->new_line = term->new_line;
    state->extended = term->sw.extended;
    state->auto_repeat = term->auto_repeat;
    state->smooth_scroll = term->smooth_scroll;
    state->grm = term->sw.grm;
    state->national = term->sw.national;
}

RtLampState rt_term_lamp(const RtTerm *term, int lamp)
{
    if (lamp < 0 || lamp >= RT_LAMPS)
    {
        return RT_LAMP_OFF;
    }
    return term->lamps[lamp];
}

void rt_term_clear_key(RtTerm *term)
{
    if (term->model != RT_MODEL_TDV2200)
    {
        return;
    }
    for (int lamp = 0; term->tdv.cll != 2 && lamp < 3; lamp++)
    {
        rt_set_lamp(term, lamp, RT_LAMP_OFF); /* with CLL on SYN only the SYN code does this */
    }
    rt_tdv_message_clear(term);
}

const uint8_t *rt_term_push_key(const RtTerm *term, int key, size_t *length)
{
    *length = 0u;
    if (key < 1 || key > RT_PUSH_KEYS || term->push_length[key - 1] == 0u)
    {
        return NULL;
    }
    *length = term->push_length[key - 1];
    return term->push[key - 1];
}

uint32_t rt_term_unhandled(const RtTerm *term)
{
    return term->unhandled;
}

uint32_t rt_cell_unicode(const RtCell *cell)
{
    /* 2215 9.1.2 to 9.1.4: the positions [ \ ] ^ { | } ~ of each national set. */
    static const uint16_t k_national[3][8] = {
        {0xC6u, 0xD8u, 0xC5u, 0x5Eu, 0xE6u, 0xF8u, 0xE5u, 0xA6u}, /* Norwegian */
        {0xC4u, 0xD6u, 0xC5u, 0x5Eu, 0xE4u, 0xF6u, 0xE5u, 0xA6u}, /* Swedish */
        {0xC4u, 0xD6u, 0xDCu, 0xA6u, 0xE4u, 0xF6u, 0xFCu, 0xDFu}, /* German */
    };
    uint32_t cp = cell->codepoint;

    if (cell->alt_set != 0u || (cell->font >= 2u && cell->font <= 4u))
    {
        return 0u;
    }
    if (cell->font >= 5u && cell->font <= 7u)
    {
        if (cp >= 0x5Bu && cp <= 0x5Eu)
        {
            return k_national[cell->font - 5u][cp - 0x5Bu];
        }
        if (cp >= 0x7Bu && cp <= 0x7Eu)
        {
            return k_national[cell->font - 5u][4u + (cp - 0x7Bu)];
        }
    }
    return cp;
}
