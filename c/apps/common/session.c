/*
 * session.c - a terminal connected to a host.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "session.h"

#include <stdio.h>
#include <string.h>

#include "retroterm/rt_keys.h"

#define READ_CHUNK 4096u
#define READS_MAX  16 /* chunks taken at a time, so that keys and drawing are not held up */

static void send_bytes(Session *session, const uint8_t *data, size_t length)
{
    if (!session->lost && (length > 0u) && (rt_conn_write(session->conn, data, length) != 0))
    {
        session->lost = true;
    }
}

/* The terminal's answers to the host. */
static void on_send(void *ctx, const uint8_t *data, size_t length)
{
    send_bytes(ctx, data, length);
}

static void on_bell(void *ctx)
{
    ((Session *)ctx)->bells++;
}

static void set_error(char *error, size_t cap, const char *text)
{
    if ((error != NULL) && (cap > 0u))
    {
        (void)snprintf(error, cap, "%s", text);
    }
}

int session_open(Session *session, const AppOptions *options, char *error, size_t cap)
{
    if ((session == NULL) || (options == NULL) || !options->has_address)
    {
        set_error(error, cap, "no address given");
        return -1;
    }
    memset(session, 0, sizeof *session);
    session->model = options->model;
    session->language = options->language;
    const RtCallbacks callbacks = {.ctx = session, .send = on_send, .bell = on_bell};

    session->term = rt_term_create(options->model, NULL, &callbacks);
    if (session->term == NULL)
    {
        set_error(error, cap, "out of memory");
        return -1;
    }
    const RtConnOptions conn_options = {.terminal_type = options_terminal_type(options->model),
                                        .cols = rt_term_cols(session->term),
                                        .rows = rt_term_rows(session->term)};

    session->conn = rt_conn_open(&options->address, &conn_options, error, cap);
    if (session->conn == NULL)
    {
        rt_term_destroy(session->term);
        session->term = NULL;
        return -1;
    }
    return 0;
}

int session_pump(Session *session)
{
    uint8_t buffer[READ_CHUNK];
    int came = 0;

    if ((session == NULL) || session->lost)
    {
        return -1;
    }
    for (int i = 0; i < READS_MAX; i++)
    {
        const int got = rt_conn_read(session->conn, buffer, sizeof buffer);

        if (got < 0)
        {
            session->lost = true;
            return -1;
        }
        if (got == 0)
        {
            break;
        }
        rt_term_feed(session->term, buffer, (size_t)got);
        came = 1;
    }
    return session->lost ? -1 : came;
}

/* Carry out the answer to a key: bytes, the text of a PUSH key, or a thing the TDV does itself. */
static void carry_out(Session *session, const RtKeyPress *press, const uint8_t *bytes)
{
    size_t length = 0u;

    if (press->bytes > 0)
    {
        send_bytes(session, bytes, (size_t)press->bytes);
    }
    else if (press->push > 0)
    {
        const uint8_t *text = rt_term_push_key(session->term, press->push, &length);

        send_bytes(session, text, (text != NULL) ? length : 0u);
    }
    else if ((press->bytes == RT_KEYS_E_LOCAL) && (press->local == RT_LOCAL_CLEAR))
    {
        rt_term_clear_key(session->term);
    }
    else if ((press->bytes == RT_KEYS_E_LOCAL) && (press->local == RT_LOCAL_BREAK))
    {
        session_break(session);
    }
    else
    {
        /* nothing to send: a key without a code in this mode, or one the window deals with */
    }
}

static RtKeyModes modes_of(const Session *session)
{
    RtState state;

    rt_term_state(session->term, &state);
    return rt_keys_modes(&state, session->language);
}

bool session_key(Session *session, int host, unsigned mods)
{
    uint8_t bytes[RT_KEYS_MAX];
    RtKeyPress press = {.bytes = RT_KEYS_E_UNKNOWN};

    if ((session == NULL) || (session->term == NULL))
    {
        return false;
    }
    const RtKeyModes modes = modes_of(session);

    if (session->model == RT_MODEL_VT100)
    {
        press.bytes = rt_keys_vt100_host(host, mods, &modes, bytes, sizeof bytes);
    }
    else
    {
        press = rt_keys_tdv_host(host, mods, &modes, bytes, sizeof bytes);
    }
    if (press.bytes == RT_KEYS_E_TEXT)
    {
        return true;
    }
    carry_out(session, &press, bytes);
    return false;
}

void session_text(Session *session, uint32_t codepoint, unsigned mods)
{
    uint8_t bytes[RT_KEYS_MAX];

    if ((session == NULL) || (session->term == NULL))
    {
        return;
    }
    const int length = rt_keys_char(codepoint, mods, session->language,
                                    rt_keys_encoding(session->model), bytes, sizeof bytes);

    if (length > 0)
    {
        send_bytes(session, bytes, (size_t)length);
    }
}

void session_press(Session *session, int key, unsigned mods)
{
    uint8_t bytes[RT_KEYS_MAX];

    if ((session == NULL) || (session->term == NULL) || (session->model != RT_MODEL_TDV2200))
    {
        return;
    }
    const RtKeyModes modes = modes_of(session);
    RtKeyPress press = {.key = key, .mods = mods};

    press.bytes = rt_keys_tdv_press(key, mods, &modes, bytes, sizeof bytes);
    if (press.bytes == RT_KEYS_E_PUSH)
    {
        press.push = rt_keys_push_number(key, mods);
    }
    else if (press.bytes == RT_KEYS_E_LOCAL)
    {
        press.local = rt_keys_local(key, mods);
    }
    else
    {
        /* bytes, or nothing to send */
    }
    carry_out(session, &press, bytes);
}

void session_break(Session *session)
{
    if ((session != NULL) && !session->lost && (rt_conn_break(session->conn) != 0))
    {
        session->lost = true;
    }
}

void session_resize(Session *session, int cols, int rows)
{
    if ((session != NULL) && !session->lost &&
        (rt_conn_resize(session->conn, cols, rows) == RT_CONN_E_IO))
    {
        session->lost = true;
    }
}

void session_status(const Session *session, RtConnStatus *status)
{
    if (status == NULL)
    {
        return;
    }
    rt_conn_status((session != NULL) ? session->conn : NULL, status);
}

void session_close(Session *session)
{
    if (session == NULL)
    {
        return;
    }
    rt_conn_close(session->conn);
    rt_term_destroy(session->term);
    session->conn = NULL;
    session->term = NULL;
}
