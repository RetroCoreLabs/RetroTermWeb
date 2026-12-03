/*
 * main.c - rt_shell: a TDV 2200 or VT100 terminal inside a terminal window of the operating
 * system, connected by telnet or a serial port.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The screen of the emulated terminal is drawn with ANSI codes and UTF-8 (ansi_out.c), with a
 * status line on the row below it. Keys come as the bytes the window sends (keys_in.c); ESC and
 * a letter is ALT and that letter, so Alt+H is HJELP as in the window program. Ctrl+] opens a
 * menu of the TDV keys by name (keymenu.c).
 */
#include <stdio.h>
#include <string.h>

#include "ansi_out.h"
#include "keymenu.h"
#include "keys_in.h"
#include "options.h"
#include "retroterm/rt_keys.h"
#include "retroterm/rt_screen.h"
#include "session.h"
#include "tty.h"
#include "version.h"

#define PROGRAM     "rt_shell"
#define EVENTS_MAX  64
#define WAIT_MS     500 /* longest sleep; the status line counts are drawn this often at least */
#define ESC_WAIT_MS 50  /* a lone ESC is the ESC key when nothing follows in this time */
#define TYPED_MAX   256u
#define ADDRESS_MAX 300

/* Large: kept out of the stack. Used by the one thread of the program. */
static RtScreen s_screen;
static AnsiOut s_out;
static char s_frame[ANSI_FRAME_MAX];

/* The character a key types when the terminal's keyboard gives it no code of its own. */
static uint32_t typed_char(const KeyEvent *event)
{
    const bool shift = ((event->mods & RT_MOD_SHIFT) != 0u);

    if ((event->host >= 'A') && (event->host <= 'Z'))
    {
        return shift ? (uint32_t)event->host : (uint32_t)(event->host + 0x20);
    }
    if (((event->host >= '0') && (event->host <= '9')) || (event->host == RT_HOST_SPACE))
    {
        return (uint32_t)event->host;
    }
    return 0u;
}

static void status_text(const Session *session, const Keymenu *menu, char *text, size_t cap)
{
    static const char *const k_tdv_lamps[RT_LAMPS] = {"EXP", "APP", "BUSY", "MSG"};
    static const char *const k_vt_lamps[RT_LAMPS] = {"L1", "L2", "L3", "L4"};
    char lamps[32] = "";
    RtConnStatus status;

    if (menu->open)
    {
        keymenu_prompt(menu, text, cap);
        return;
    }
    for (int i = 0; i < RT_LAMPS; i++)
    {
        if (s_screen.lamps[i] != RT_LAMP_OFF)
        {
            const char *name = (session->model == RT_MODEL_VT100) ? k_vt_lamps[i] : k_tdv_lamps[i];
            const size_t used = strlen(lamps);

            (void)snprintf(&lamps[used], sizeof lamps - used, " %s", name);
        }
    }
    session_status(session, &status);
    (void)snprintf(text, cap, " %s %s | %s | tx %llu rx %llu |%s | Ctrl+] keys", PROGRAM,
                   APP_VERSION, status.text, (unsigned long long)status.sent,
                   (unsigned long long)status.received, (lamps[0] != '\0') ? lamps : " -");
}

/* One key event outside the menu. Returns false when the program is to end. */
static bool handle_event(Session *session, Keymenu *menu, const KeyEvent *event)
{
    if (menu->open)
    {
        const KeymenuAction action = keymenu_event(menu, event);

        if (action == KEYMENU_PRESS)
        {
            session_press(session, menu->key, menu->mods);
        }
        else if (action == KEYMENU_BREAK)
        {
            session_break(session);
        }
        else
        {
            /* KEYMENU_QUIT is checked below; NONE and CLOSE change nothing more */
        }
        return action != KEYMENU_QUIT;
    }
    if (event->kind == KEY_EVENT_MENU)
    {
        keymenu_open(menu);
    }
    else if (event->kind == KEY_EVENT_TEXT)
    {
        session_text(session, event->codepoint, event->mods);
    }
    else if (session_key(session, event->host, event->mods) && (typed_char(event) != 0u))
    {
        session_text(session, typed_char(event), event->mods);
    }
    else
    {
        /* dealt with by session_key, or a key that types nothing */
    }
    return true;
}

/* Take what was typed. Returns false when the program is to end. */
static bool read_keys(Session *session, KeysIn *keys, Keymenu *menu)
{
    uint8_t typed[TYPED_MAX];
    KeyEvent events[EVENTS_MAX];
    const int got = tty_read(typed, sizeof typed);
    int count = 0;

    if (got < 0)
    {
        return false;
    }
    if (got > 0)
    {
        count = keys_in_feed(keys, typed, (size_t)got, events, EVENTS_MAX);
    }
    else if (keys_in_waiting(keys))
    {
        count = keys_in_flush(keys, events, EVENTS_MAX); /* nothing came after an ESC */
    }
    else
    {
        /* nothing typed */
    }
    for (int i = 0; i < count; i++)
    {
        if (!handle_event(session, menu, &events[i]))
        {
            return false;
        }
    }
    return true;
}

static void draw(Session *session, const Keymenu *menu)
{
    char status[ANSI_STATUS_MAX + 1u];
    int rows = 0;
    int cols = 0;

    (void)rt_term_copy(session->term, &s_screen);
    status_text(session, menu, status, sizeof status);
    tty_size(&rows, &cols);
    if (tty_resized())
    {
        ansi_out_reset(&s_out);
    }
    const size_t length =
        ansi_out_frame(&s_out, &s_screen, status, rows, cols, s_frame, sizeof s_frame);

    if (session->bells > 0u)
    {
        session->bells = 0u;
        (void)tty_write("\a", 1u); /* a window without a bell ignores it */
    }
    (void)tty_write(s_frame, length); /* a window that takes nothing more ends with the read */
}

/* The run of the program with the window raw. Returns the text of why it ended. */
static const char *run(Session *session)
{
    KeysIn keys = {0};
    Keymenu menu = {0};

    while (true)
    {
        draw(session, &menu);
        tty_wait(rt_conn_handle(session->conn), keys_in_waiting(&keys) ? ESC_WAIT_MS : WAIT_MS);
        if (session_pump(session) < 0)
        {
            return "the connection was closed";
        }
        if (!read_keys(session, &keys, &menu))
        {
            return NULL;
        }
        if (session->lost)
        {
            return "the connection was lost";
        }
    }
}

/* Ask for an address on the line, before the window is set raw. */
static int ask_address(AppOptions *options)
{
    char line[ADDRESS_MAX];

    (void)printf("Address (host:port, telnet://host:port, serial:/dev/ttyS0,9600,8N1): ");
    (void)fflush(stdout);
    if (fgets(line, sizeof line, stdin) == NULL)
    {
        return -1;
    }
    line[strcspn(line, "\r\n")] = '\0';
    if (rt_conn_parse(line, RT_CONN_TELNET, &options->address) != 0)
    {
        (void)fprintf(stderr, "%s: the address can not be read: %s\n", PROGRAM, line);
        return -1;
    }
    options->has_address = true;
    return 0;
}

int main(int argc, char **argv)
{
    AppOptions options;
    Session session;
    char error[RT_CONN_TEXT_MAX + 1u];

    if (options_parse(argc, argv, &options, error, sizeof error) != 0)
    {
        (void)fprintf(stderr, "%s: %s\nusage: %s %s\n", PROGRAM, error, PROGRAM, options_usage());
        return 2;
    }
    if (options.help || options.version)
    {
        (void)printf(options.help ? "usage: %s %s\n" : "%s %s\n", PROGRAM,
                     options.help ? options_usage()
                                  : APP_VERSION " (" APP_COMMIT ", " APP_BUILD_DATE ")");
        return 0;
    }
    if (!options.has_address && (ask_address(&options) != 0))
    {
        return 2;
    }
    if (session_open(&session, &options, error, sizeof error) != 0)
    {
        (void)fprintf(stderr, "%s: %s\n", PROGRAM, error);
        return 1;
    }
    if (tty_start() != 0)
    {
        (void)fprintf(stderr, "%s: standard input is not a terminal window\n", PROGRAM);
        session_close(&session);
        return 1;
    }
    const char *reason = run(&session);

    tty_stop();
    session_close(&session);
    if (reason != NULL)
    {
        (void)printf("%s: %s\n", PROGRAM, reason);
    }
    return 0;
}
