/*
 * main.c - ndterm: a TDV 2200 or VT100 terminal inside a terminal window of the operating
 * system, connected by telnet or a serial port.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * The screen of the emulated terminal is drawn with ANSI codes and UTF-8 (ansi_out.c), with a
 * status line on the row below it. Keys come as the bytes the window sends (keys_in.c); ESC and
 * a letter is ALT and that letter, so Alt+H is HJELP. F12 opens the menu (menu.c); what is
 * chosen there is kept in the settings file (settings.c). When the host closes the connection
 * the program stays, with the last screen, until F12 connects again or quits.
 */
#include <stdio.h>
#include <string.h>

#include "ansi_out.h"
#include "keys_in.h"
#include "menu.h"
#include "options.h"
#include "retroterm/rt_keys.h"
#include "retroterm/rt_screen.h"
#include "session.h"
#include "settings.h"
#include "tty.h"
#include "version.h"

#define PROGRAM        "ndterm"
#define EVENTS_MAX     64
#define WAIT_MS        500 /* longest sleep; the status line counts are drawn this often at least */
#define ESC_WAIT_MS    50  /* a lone ESC is the ESC key when nothing follows in this time */
#define TYPED_MAX      256u
#define WORDS_MAX      16
#define PATH_MAX_BYTES 512
#define MENU_BYTES     32768u
#define KEY_MENU       (RT_HOST_F1 + 11) /* F12 */

/* What the program is doing; one of it, used by its one thread. */
typedef struct
{
    Session session;
    Menu menu;
    KeysIn keys;
    char settings_file[PATH_MAX_BYTES]; /* empty: the settings are not kept */
    bool quit;
    bool redraw;    /* the menu changed: draw the box again */
    bool menu_seen; /* the box was on the screen at the last draw */
    MenuPage page;  /* page of the box at the last draw */
} App;

/* Large: kept out of the stack. */
static RtScreen s_screen;
static AnsiOut s_out;
static char s_frame[ANSI_FRAME_MAX];
static char s_menu[MENU_BYTES];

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

static void status_text(const App *app, char *text, size_t cap)
{
    static const char *const k_tdv_lamps[RT_LAMPS] = {"EXP", "APP", "BUSY", "MSG"};
    static const char *const k_vt_lamps[RT_LAMPS] = {"L1", "L2", "L3", "L4"};
    const bool vt100 = (app->session.settings.model == RT_MODEL_VT100);
    char lamps[32] = "";
    RtConnStatus status;

    for (int i = 0; i < RT_LAMPS; i++)
    {
        if (s_screen.lamps[i] != RT_LAMP_OFF)
        {
            const size_t used = strlen(lamps);

            (void)snprintf(&lamps[used], sizeof lamps - used, " %s",
                           vt100 ? k_vt_lamps[i] : k_tdv_lamps[i]);
        }
    }
    session_status(&app->session, &status);
    (void)snprintf(text, cap, " %s %s | %s | %s | tx %llu rx %llu |%s | F12 menu", PROGRAM,
                   APP_VERSION, vt100 ? "VT100" : "TDV 2200", status.text,
                   (unsigned long long)status.sent, (unsigned long long)status.received,
                   (lamps[0] != '\0') ? lamps : " -");
}

/* Keep the settings; a failure is shown in the menu, the program goes on. */
static void save_settings(App *app)
{
    if ((app->settings_file[0] != '\0') &&
        (settings_save(&app->session.settings, app->settings_file) != 0))
    {
        menu_message(&app->menu, "the settings could not be saved");
    }
}

/* Connect to what was typed on the connect page: the words of the command line. */
static void connect_typed(App *app)
{
    static char program[] = PROGRAM; /* options_parse takes the words as main gets them */
    char copy[MENU_LINE_MAX + 8u];
    char *words[WORDS_MAX];
    char error[RT_CONN_TEXT_MAX + 1u] = "";
    AppOptions options;
    int count = 1;

    words[0] = program;
    (void)snprintf(copy, sizeof copy, "%s", app->menu.line);
    for (char *word = strtok(copy, " "); (word != NULL) && (count < WORDS_MAX);
         word = strtok(NULL, " "))
    {
        words[count] = word;
        count++;
    }
    if ((options_parse(count, words, &options, error, sizeof error) != 0) || !options.has_address)
    {
        menu_message(&app->menu, (error[0] != '\0') ? error : "no address");
        return;
    }
    if (session_connect(&app->session, &options.address, error, sizeof error) != 0)
    {
        menu_message(&app->menu, error);
        return;
    }
    menu_last(&app->menu, app->menu.line);
    (void)snprintf(app->session.settings.last, sizeof app->session.settings.last, "%s",
                   app->menu.line);
    save_settings(app);
    app->menu.open = false;
}

/* Connect to a host of the list: its model and language first, then its address, as typed. */
static void connect_host(App *app, int number)
{
    Session *session = &app->session;

    if ((number < 0) || (number >= session->settings.host_count))
    {
        return;
    }
    const SettingsHost *host = &session->settings.hosts[number];
    if ((host->model != session->settings.model) && (session_set_model(session, host->model) == 0))
    {
        memset(&s_screen, 0, sizeof s_screen); /* another terminal: copy all again */
    }
    session->settings.language = host->language;
    (void)snprintf(app->menu.line, sizeof app->menu.line, "%s", host->address);
    connect_typed(app);
    if (!session_connected(session))
    {
        app->menu.open = true; /* the reason is shown on the connect page */
        app->menu.page = MENU_PAGE_CONNECT;
    }
}

/* The address of the command line as words for the connect page: "host port" as telnet takes
 * it, the other kinds as rt_conn_describe writes them. */
static void remember_address(App *app, const RtConnAddress *address)
{
    char text[RT_CONN_TEXT_MAX + 1u];

    if (address->kind == RT_CONN_TELNET)
    {
        (void)snprintf(text, sizeof text, "%.100s %d", address->host, address->port);
    }
    else
    {
        (void)rt_conn_describe(address, text, sizeof text);
    }
    /* An address too long for the connect page is not kept: cut, it would be another one. */
    if (strlen(text) > SETTINGS_LAST_MAX)
    {
        return;
    }
    menu_last(&app->menu, text);
    memcpy(app->session.settings.last, text, strlen(text) + 1u);
    save_settings(app);
}

/* Carry out what the menu gave back. */
static void menu_action(App *app, MenuAction action)
{
    Session *session = &app->session;

    switch (action)
    {
    case MENU_CONNECT:
        connect_typed(app);
        break;
    case MENU_DISCONNECT:
        session_disconnect(session);
        break;
    case MENU_SET_MODEL:
        if (session_set_model(session, app->menu.model) != 0)
        {
            menu_message(&app->menu, "out of memory");
        }
        memset(&s_screen, 0, sizeof s_screen); /* another terminal: copy all again */
        save_settings(app);
        break;
    case MENU_SET_LANGUAGE:
        session->settings.language = app->menu.language;
        save_settings(app);
        break;
    case MENU_SET_ALT:
        session->settings.alt[app->menu.slot] = app->menu.key;
        save_settings(app);
        break;
    case MENU_SAVE_HOSTS:
        memcpy(session->settings.hosts, app->menu.settings.hosts, sizeof session->settings.hosts);
        session->settings.host_count = app->menu.settings.host_count;
        save_settings(app);
        break;
    case MENU_CONNECT_HOST:
        connect_host(app, app->menu.slot);
        break;
    case MENU_PRESS:
        session_press(session, app->menu.key, 0u);
        break;
    case MENU_BREAK:
        session_break(session);
        break;
    case MENU_QUIT:
        app->quit = true;
        break;
    case MENU_NONE:
    case MENU_CLOSE:
    default:
        break;
    }
    app->redraw = true;
}

/* One key event. */
static void handle_event(App *app, const KeyEvent *event)
{
    const bool f12 = (event->kind == KEY_EVENT_KEY) && (event->host == KEY_MENU);

    if (app->menu.open)
    {
        menu_sync(&app->menu, &app->session.settings, session_connected(&app->session));
        menu_action(app, menu_event(&app->menu, event));
    }
    else if (f12)
    {
        menu_open(&app->menu, MENU_PAGE_MAIN);
        app->redraw = true;
    }
    else if (event->kind == KEY_EVENT_TEXT)
    {
        session_text(&app->session, event->codepoint, event->mods);
    }
    else if (session_key(&app->session, event->host, event->mods) && (typed_char(event) != 0u))
    {
        session_text(&app->session, typed_char(event), event->mods);
    }
    else
    {
        /* dealt with by session_key, or a key that types nothing */
    }
}

/* Take what was typed. Returns false when the window is gone. */
static bool read_keys(App *app)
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
        count = keys_in_feed(&app->keys, typed, (size_t)got, events, EVENTS_MAX);
    }
    else if (keys_in_waiting(&app->keys))
    {
        count = keys_in_flush(&app->keys, events, EVENTS_MAX); /* nothing came after an ESC */
    }
    else
    {
        /* nothing typed */
    }
    for (int i = 0; (i < count) && !app->quit; i++)
    {
        handle_event(app, &events[i]);
    }
    return true;
}

static void draw(App *app)
{
    char status[ANSI_STATUS_MAX + 1u];
    int rows = 0;
    int cols = 0;

    (void)rt_term_copy(app->session.term, &s_screen);
    status_text(app, status, sizeof status);
    tty_size(&rows, &cols);
    /* The box covered rows of the screen: when it closes, all are written again. */
    /* A page of another size leaves parts of the last box: the screen is written again
       under the new one. */
    const bool new_page = app->menu_seen && app->menu.open && (app->menu.page != app->page);

    if (tty_resized() || (app->menu_seen && !app->menu.open) || new_page)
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
    if (app->menu.open && ((length > 0u) || app->redraw || new_page))
    {
        /* The box goes over what was just written, and the cursor stays hidden under it. */
        menu_sync(&app->menu, &app->session.settings, session_connected(&app->session));
        const int area = (s_screen.rows < rows) ? s_screen.rows : rows;

        (void)tty_write(s_menu, menu_draw(&app->menu, area, cols, s_menu, sizeof s_menu));
    }
    app->menu_seen = app->menu.open;
    app->page = app->menu.page;
    app->redraw = false;
}

static void run(App *app)
{
    while (!app->quit)
    {
        draw(app);
        tty_wait(rt_conn_handle(app->session.conn),
                 keys_in_waiting(&app->keys) ? ESC_WAIT_MS : WAIT_MS);
        (void)session_pump(&app->session); /* a lost connection shows on the status line */
        if (!read_keys(app))
        {
            return;
        }
    }
}

/* Settings of the file, then those of the command line over them. */
static void load_settings(App *app, const AppOptions *options, AppSettings *settings)
{
    char error[PATH_MAX_BYTES + 64] = "";

    settings_defaults(settings);
    if (settings_path(PROGRAM, app->settings_file, sizeof app->settings_file) != 0)
    {
        app->settings_file[0] = '\0';
    }
    else if (settings_load(settings, app->settings_file, error, sizeof error) != 0)
    {
        (void)fprintf(stderr, "%s: %s; the line is left out\n", PROGRAM, error);
    }
    else
    {
        /* read, or no file yet */
    }
    settings->model = options->model_given ? options->model : settings->model;
    settings->language = options->language_given ? options->language : settings->language;
}

int main(int argc, char **argv)
{
    static App app;
    AppOptions options;
    AppSettings settings;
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
    load_settings(&app, &options, &settings);
    if (session_create(&app.session, &settings) != 0)
    {
        (void)fprintf(stderr, "%s: out of memory\n", PROGRAM);
        return 1;
    }
    /* An address on the command line that does not answer ends the program, as telnet does. */
    if (options.has_address &&
        (session_connect(&app.session, &options.address, error, sizeof error) != 0))
    {
        (void)fprintf(stderr, "%s: %s\n", PROGRAM, error);
        session_destroy(&app.session);
        return 1;
    }
    /* The connect page starts with the address of the last connect, also of an earlier run. */
    menu_last(&app.menu, app.session.settings.last);
    if (options.has_address)
    {
        remember_address(&app, &options.address);
    }
    if (tty_start() != 0)
    {
        (void)fprintf(stderr, "%s: standard input is not a terminal window\n", PROGRAM);
        session_destroy(&app.session);
        return 1;
    }
    if (!options.has_address)
    {
        menu_open(&app.menu, MENU_PAGE_CONNECT);
        app.redraw = true;
    }
    run(&app);
    tty_stop();
    session_destroy(&app.session);
    return 0;
}
