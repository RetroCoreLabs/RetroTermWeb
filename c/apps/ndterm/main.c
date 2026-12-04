/*
 * main.c - ndterm: a TDV 2200 or VT100 terminal inside a terminal window of the operating
 * system, connected by telnet or a serial port.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The screen of the emulated terminal is drawn with ANSI codes and UTF-8 (ansi_out.c), with a
 * status line on the row below it. Keys come as the bytes the window sends (keys_in.c); ESC and
 * a letter is ALT and that letter, so Alt+H is HJELP. What the program does with the keys, the
 * menu and the settings is in app.c, shared with ndtermx. When the host closes the connection
 * the program stays, with the last screen, until F12 connects again or quits.
 */
#include <stdio.h>
#include <string.h>

#include "ansi_out.h"
#include "app.h"
#include "keys_in.h"
#include "retroterm/rt_screen.h"
#include "tty.h"
#include "version.h"

#define PROGRAM     "ndterm"
#define EVENTS_MAX  64
#define WAIT_MS     500 /* longest sleep; the statistics are drawn this often at least */
#define ESC_WAIT_MS 50  /* a lone ESC is the ESC key when nothing follows in this time */
#define MCP_WAIT_MS                                                                                \
    10 /* with --mcp: the MCP socket is not waited on, so it is looked at this often */
#define TYPED_MAX  256u
#define MENU_BYTES 32768u

/* The window side of the program; one of it, used by its one thread. */
typedef struct
{
    App app;
    KeysIn keys;
    bool menu_seen; /* the box was on the screen at the last draw */
    MenuPage page;  /* page of the box at the last draw */
} Shell;

/* Large: kept out of the stack. */
static RtScreen s_screen;
static AnsiOut s_out;
static char s_frame[ANSI_FRAME_MAX];
static char s_menu[MENU_BYTES];

/* Take what was typed. Returns false when the window is gone. */
static bool read_keys(Shell *shell)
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
        count = keys_in_feed(&shell->keys, typed, (size_t)got, events, EVENTS_MAX);
    }
    else if (keys_in_waiting(&shell->keys))
    {
        count = keys_in_flush(&shell->keys, events, EVENTS_MAX); /* nothing came after an ESC */
    }
    else
    {
        /* nothing typed */
    }
    for (int i = 0; (i < count) && !shell->app.quit; i++)
    {
        (void)app_event(&shell->app, &events[i]); /* the window gives no text of its own */
    }
    return true;
}

static void draw(Shell *shell)
{
    App *app = &shell->app;
    char status[ANSI_STATUS_MAX + 1u];
    int rows = 0;
    int cols = 0;

    if (app->model_changed)
    {
        memset(&s_screen, 0, sizeof s_screen); /* another terminal: copy all again */
        app->model_changed = false;
    }
    (void)rt_term_copy(app->session.term, &s_screen);
    tty_size(&rows, &cols);
    app_status(app, s_screen.lamps, NULL, cols, status, sizeof status);
    /* The box covered rows of the screen: when it closes, or a page of another size comes,
       all are written again under it. */
    const bool new_page = shell->menu_seen && app->menu.open && (app->menu.page != shell->page);

    if (tty_resized() || (shell->menu_seen && !app->menu.open) || new_page)
    {
        ansi_out_reset(&s_out);
    }
    const size_t length =
        ansi_out_frame(&s_out, &s_screen, status, rows, cols, s_frame, sizeof s_frame);

    if (app->session.bells > 0u)
    {
        app->session.bells = 0u;
        (void)tty_write("\a", 1u); /* a window without a bell ignores it */
    }
    (void)tty_write(s_frame, length); /* a window that takes nothing more ends with the read */
    /* The statistics change by the second: that page is drawn on each pass. */
    const bool stats = (app->menu.page == MENU_PAGE_STATS);

    if (app->menu.open && ((length > 0u) || app->menu_changed || new_page || stats))
    {
        /* The box goes over what was just written, and the cursor stays hidden under it. */
        const int area = (s_screen.rows < rows) ? s_screen.rows : rows;

        app_prepare_menu(app);
        (void)tty_write(s_menu, menu_draw(&app->menu, area, cols, s_menu, sizeof s_menu));
    }
    shell->menu_seen = app->menu.open;
    shell->page = app->menu.page;
    app->menu_changed = false;
}

static void run(Shell *shell)
{
    App *app = &shell->app;

    while (!app->quit)
    {
        draw(shell);
        /* A lit lamp must go out on time, and a lone ESC be taken: then the wait is short. */
        const bool short_wait = keys_in_waiting(&shell->keys) || app_lamps_lit(app);

        const int wait_ms = (app->mcp != NULL) ? MCP_WAIT_MS : (short_wait ? ESC_WAIT_MS : WAIT_MS);

        tty_wait(rt_conn_handle(app->session.conn), wait_ms);
        app_tick(app, tty_now_ms());
        if (!read_keys(shell))
        {
            return;
        }
    }
}

int main(int argc, char **argv)
{
    static Shell shell;
    AppOptions options;
    char error[APP_PATH_MAX + 64u];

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
    if (options.shot != NULL)
    {
        /* A picture needs pixels: ndterm draws with characters in a shell window. */
        (void)fprintf(stderr, "%s: --shot needs ndtermx\n", PROGRAM);
        return 2;
    }
    if (app_start(&shell.app, PROGRAM, &options, error, sizeof error) != 0)
    {
        (void)fprintf(stderr, "%s: %s\n", PROGRAM, error);
        return 1;
    }
    if (error[0] != '\0')
    {
        (void)fprintf(stderr, "%s: %s; the line is left out\n", PROGRAM, error);
    }
    if (tty_start() != 0)
    {
        (void)fprintf(stderr, "%s: standard input is not a terminal window\n", PROGRAM);
        app_stop(&shell.app);
        return 1;
    }
    run(&shell);
    tty_stop();
    app_stop(&shell.app);
    return 0;
}
