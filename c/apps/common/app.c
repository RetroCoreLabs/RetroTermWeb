/*
 * app.c - what ndterm and ndtermx do between the window and the terminal.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "mcp.h"
#include "settings_file.h"
#include "retroterm/rt_keys.h"
#include "version.h"

#define WORDS_MAX 16
#define KEY_MENU  (RT_HOST_F1 + 11) /* F12 */
#define LAMP_MS   250u              /* the tx and rx lamps stay lit this long after the last byte */

static void set_error(char *error, size_t cap, const char *text)
{
    if ((error != NULL) && (cap > 0u))
    {
        (void)snprintf(error, cap, "%s", text);
    }
}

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

static bool lamp_lit(const App *app, uint64_t last_ms)
{
    return (last_ms != 0u) && ((app->now_ms - last_ms) < (uint64_t)LAMP_MS);
}

/* Keep the settings: those in use, but the model and language of the file (settings_keep).
 * A failure is shown in the menu; the program goes on. */
static void save_settings(App *app)
{
    settings_keep(&app->session.settings, &app->saved);
    if ((app->settings_file[0] != '\0') && (settings_save(&app->saved, app->settings_file) != 0))
    {
        menu_message(&app->menu, "the settings could not be saved");
    }
}

/* Use a model and a language; another model makes the terminal again. */
static void use_model(App *app, RtModel model, RtLanguage language)
{
    Session *session = &app->session;

    if ((model != session->settings.model) && (session_set_model(session, model) == 0))
    {
        app->model_changed = true;
    }
    session->settings.language = language;
}

/* Back to the model and language that are not those of a host. */
static void use_base(App *app)
{
    use_model(app, app->base_model, app->base_language);
}

/* An address from the words of the command line ("nd100 2323", "--serial /dev/ttyS0 9600"). */
static int address_of_words(const char *line, RtConnAddress *address, char *error, size_t cap)
{
    static char program[] = "program"; /* options_parse takes the words as main gets them */
    char copy[MENU_LINE_MAX + 8u];
    char *words[WORDS_MAX];
    AppOptions options;
    int count = 1;

    words[0] = program;
    (void)snprintf(copy, sizeof copy, "%s", line);
    for (char *word = strtok(copy, " "); (word != NULL) && (count < WORDS_MAX);
         word = strtok(NULL, " "))
    {
        words[count] = word;
        count++;
    }
    if ((options_parse(count, words, &options, error, cap) != 0) || !options.has_address)
    {
        if ((error != NULL) && (cap > 0u) && (error[0] == '\0'))
        {
            (void)snprintf(error, cap, "no address");
        }
        return -1;
    }
    *address = options.address;
    return 0;
}

/* Connect to the address in the menu's line: the words of the command line. */
static void connect_line(App *app)
{
    char error[RT_CONN_TEXT_MAX + 1u] = "";
    RtConnAddress address;

    if (address_of_words(app->menu.line, &address, error, sizeof error) != 0)
    {
        menu_message(&app->menu, error);
        return;
    }
    if (session_connect(&app->session, &address, error, sizeof error) != 0)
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

    session_disconnect(session);
    use_model(app, host->model, host->language);
    (void)snprintf(app->menu.line, sizeof app->menu.line, "%s", host->address);
    connect_line(app);
    if (!session_connected(session))
    {
        use_base(app);
        app->menu.open = true; /* the reason is shown on the connect page */
        app->menu.page = MENU_PAGE_CONNECT;
    }
}

/* The address as the words of the command line, for the connect page. */
static void remember_address(App *app, const RtConnAddress *address)
{
    char text[RT_CONN_TEXT_MAX + 1u];

    (void)rt_conn_describe(address, text, sizeof text);
    /* An address too long for the connect page is not kept: cut, it would be another one. */
    if (strlen(text) > SETTINGS_LAST_MAX)
    {
        return;
    }
    menu_last(&app->menu, text);
    memcpy(app->session.settings.last, text, strlen(text) + 1u);
    save_settings(app);
}

int app_connect(App *app, const RtConnAddress *address, char *error, size_t cap)
{
    if ((app == NULL) || (address == NULL))
    {
        return -1;
    }
    session_disconnect(&app->session);
    use_base(app); /* an address alone has no model of its own */
    if (session_connect(&app->session, address, error, cap) != 0)
    {
        return -1;
    }
    remember_address(app, address);
    return 0;
}

int app_connect_host(App *app, const char *name, char *error, size_t cap)
{
    RtConnAddress address;

    if ((app == NULL) || (name == NULL))
    {
        return -1;
    }
    Session *session = &app->session;

    for (int i = 0; i < session->settings.host_count; i++)
    {
        const SettingsHost *host = &session->settings.hosts[i];

        if (strcmp(host->name, name) != 0)
        {
            continue;
        }
        if (address_of_words(host->address, &address, error, cap) != 0)
        {
            return -1;
        }
        session_disconnect(session);
        use_model(app, host->model, host->language);
        if (session_connect(session, &address, error, cap) != 0)
        {
            use_base(app);
            return -1;
        }
        remember_address(app, &address);
        return 0;
    }
    (void)snprintf(error, cap, "no host named %s in the hosts list", name);
    return -1;
}

/* Carry out what the menu gave back. */
static void menu_action(App *app, MenuAction action)
{
    Session *session = &app->session;

    switch (action)
    {
    case MENU_CONNECT:
        session_disconnect(session);
        use_base(app); /* a typed address has no model of its own */
        connect_line(app);
        break;
    case MENU_DISCONNECT:
        session_disconnect(session);
        use_base(app);
        break;
    case MENU_SET_MODEL:
        /* The first page: the model in use, and the one of the file and of a disconnect. */
        use_model(app, app->menu.model, session->settings.language);
        app->saved.model = app->menu.model;
        app->base_model = app->menu.model;
        save_settings(app);
        break;
    case MENU_SET_LANGUAGE:
        session->settings.language = app->menu.language;
        app->saved.language = app->menu.language;
        app->base_language = app->menu.language;
        save_settings(app);
        break;
    case MENU_SET_ALT:
        session->settings.keys.key[app->menu.slot] = app->menu.key;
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
    case MENU_SET_FONT:
        /* The file's font too: --font was for this run, a menu choice is kept (settings_keep). */
        memcpy(session->settings.font, app->menu.font, sizeof session->settings.font);
        memcpy(app->saved.font, app->menu.font, sizeof app->saved.font);
        save_settings(app);
        break;
    case MENU_SET_COLOURS:
        /* The program draws with session->settings.colours (rt_colours_apply). */
        session->settings.colours = app->menu.colours;
        save_settings(app);
        break;
    case MENU_PRESS:
        session_press(session, app->menu.key, 0u);
        break;
    case MENU_BREAK:
        session_break(session);
        break;
    case MENU_CLEAR:
        rt_term_clear_screen(session->term);
        break;
    case MENU_QUIT:
        app->quit = true;
        break;
    case MENU_NONE:
    case MENU_CLOSE:
    default:
        break;
    }
    app->menu_changed = true;
}

/* Settings of the file, then those of the command line over them. */
static void load_settings(App *app, const AppOptions *options, AppSettings *settings, char *error,
                          size_t cap)
{
    settings_defaults(settings);
    if (settings_path(app->program, app->settings_file, sizeof app->settings_file) != 0)
    {
        app->settings_file[0] = '\0';
    }
    else
    {
        (void)settings_load(settings, app->settings_file, error, cap); /* bad lines left out */
    }
    app->saved = *settings; /* the file: -m and -l of this run are not written into it */
    settings->model = options->model_given ? options->model : settings->model;
    settings->language = options->language_given ? options->language : settings->language;
    if ((options->font != NULL) && (options->font[0] != '\0'))
    {
        (void)snprintf(settings->font, sizeof settings->font, "%s", options->font);
    }
    app->base_model = settings->model;
    app->base_language = settings->language;
}

/* --feed: the bytes of a file into the terminal, as if a host had sent them. A file that can
   not be read ends the program: a picture of an empty screen would look like a result. */
static int feed_file(App *app, const char *path, char *error, size_t cap)
{
    uint8_t buf[4096];
    size_t got = 0u;
    FILE *file = fopen(path, "rb");

    if (file == NULL)
    {
        (void)snprintf(error, cap, "--feed: %s can not be read", path);
        return -1;
    }
    do
    {
        got = fread(buf, 1u, sizeof buf, file);
        rt_term_feed(app->session.term, buf, got);
    } while (got == sizeof buf);
    const bool failed = (ferror(file) != 0);

    (void)fclose(file); /* read only: nothing is lost if this fails */
    if (failed)
    {
        (void)snprintf(error, cap, "--feed: reading %s failed", path);
        return -1;
    }
    return 0;
}

/* The MCP server of --mcp; a port that is taken ends the program, so the AI is not quietly
   left talking to another program on that port. */
static int start_mcp(App *app, const AppOptions *options, char *error, size_t cap)
{
    if (options->mcp_port == 0)
    {
        return 0;
    }
    app->mcp = malloc(sizeof *app->mcp);
    if ((app->mcp == NULL) || (mcp_open(app->mcp, options->mcp_port, error, cap) != 0))
    {
        if (app->mcp == NULL)
        {
            set_error(error, cap, "out of memory");
        }
        free(app->mcp);
        app->mcp = NULL;
        session_destroy(&app->session);
        return -1;
    }
    return 0;
}

void app_set_ask(App *app, RtConnAskFn ask, void *ctx)
{
    if (app != NULL)
    {
        app->ask = ask;
        app->ask_ctx = ctx;
    }
}

int app_start(App *app, const char *program, const AppOptions *options, char *error, size_t cap)
{
    AppSettings settings;

    if ((app == NULL) || (program == NULL) || (options == NULL))
    {
        set_error(error, cap, "no program or no options");
        return -1;
    }
    set_error(error, cap, "");
    app->program = program;
    load_settings(app, options, &settings, error, cap);
    if (session_create(&app->session, &settings) != 0)
    {
        set_error(error, cap, "out of memory");
        return -1;
    }
    app->session.ask = app->ask;
    app->session.ask_ctx = app->ask_ctx;
    /* An address on the command line that does not answer ends the program, as telnet does. */
    if (options->has_address &&
        (session_connect(&app->session, &options->address, error, cap) != 0))
    {
        session_destroy(&app->session);
        return -1;
    }
    if ((options->feed != NULL) && (feed_file(app, options->feed, error, cap) != 0))
    {
        session_disconnect(&app->session);
        session_destroy(&app->session);
        return -1;
    }
    /* The connect page starts with the address of the last connect, also of an earlier run. A
       start with --feed shows the fed screen, not the connect page over it. */
    menu_last(&app->menu, app->session.settings.last);
    if (options->has_address)
    {
        remember_address(app, &options->address);
    }
    else if (options->feed == NULL)
    {
        menu_open(&app->menu, MENU_PAGE_CONNECT);
    }
    else
    {
        /* the fed screen, no connection */
    }
    app->menu_changed = true;
    return start_mcp(app, options, error, cap);
}

/* A key outside the menu: to the terminal. Returns true when the window's text for it is to be
 * left out. */
static bool terminal_key(App *app, const KeyEvent *event)
{
    if (!session_key(&app->session, event->host, event->mods))
    {
        return true; /* carried out, or a key that types nothing */
    }
    /* The key types a character. A window that gives the text itself (SDL) does so, except
       with CTRL or ALT held, when it gives none. */
    const bool held = ((event->mods & (RT_MOD_CTRL | RT_MOD_ALT)) != 0u);

    if (app->text_from_window && !held)
    {
        return false;
    }
    if (typed_char(event) != 0u)
    {
        session_text(&app->session, typed_char(event), event->mods);
    }
    return true;
}

bool app_event(App *app, const KeyEvent *event)
{
    if ((app == NULL) || (event == NULL))
    {
        return true;
    }
    const bool is_key = (event->kind == KEY_EVENT_KEY);
    const bool f12 = is_key && (event->host == KEY_MENU);

    if (f12 && ((event->mods & RT_MOD_CTRL) != 0u))
    {
        app->quit = true; /* Ctrl+F12: disconnect and end at once, also from the menu */
        return true;
    }
    if (app->menu.open)
    {
        menu_sync(&app->menu, &app->session.settings, session_connected(&app->session));
        menu_action(app, menu_event(&app->menu, event));
        /* Text for a key the menu took (Return, Esc, arrows) is left out; letters come as text. */
        return is_key && (typed_char(event) == 0u);
    }
    if (f12)
    {
        menu_open(&app->menu, MENU_PAGE_MAIN);
        app->menu_changed = true;
        return true;
    }
    if (!is_key)
    {
        session_text(&app->session, event->codepoint, event->mods);
        return true;
    }
    return terminal_key(app, event);
}

void app_tick(App *app, uint64_t now_ms)
{
    RtConnStatus status;

    if (app == NULL)
    {
        return;
    }
    app->now_ms = now_ms;
    (void)session_pump(&app->session); /* a lost connection shows on the status line */
    mcp_poll(app->mcp, app, now_ms);   /* after the pump: a wait sees the newest screen */
    session_status(&app->session, &status);
    if (status.sent != app->sent)
    {
        app->sent_ms = now_ms;
    }
    if (status.received != app->received)
    {
        app->received_ms = now_ms;
    }
    app->sent = status.sent;
    app->received = status.received;
}

bool app_lamps_lit(const App *app)
{
    return (app != NULL) && (lamp_lit(app, app->sent_ms) || lamp_lit(app, app->received_ms));
}

/* One part of the status line, put together before it is known whether it fits. */
typedef struct
{
    char text[APP_STATUS_MAX + 1u];
    AppLeds leds; /* columns from the start of the part */
} StatusPart;

/* Add " NAME" to a part; with lamps, three blanks with the lamp in the middle one first. */
static void part_lamp(StatusPart *part, bool lamps, const char *name, RtLampState state)
{
    const size_t used = strlen(part->text);
    const size_t room = sizeof part->text - used;

    if (lamps && (part->leds.count < APP_LEDS_MAX))
    {
        part->leds.col[part->leds.count] = (int)used + 1;
        part->leds.state[part->leds.count] = state;
        part->leds.count++;
        (void)snprintf(&part->text[used], room, "   %s", name);
        return;
    }
    (void)snprintf(&part->text[used], room, " %s", name);
}

/* Put a part at the end of the line, with " |" before it unless it is the first, when the whole
 * part fits in width columns; a part that does not fit is left out whole, never cut. */
static void add_part(char *text, int width, AppLeds *leds, const StatusPart *part)
{
    const size_t used = strlen(text);
    const char *bar = (used > 0u) ? " |" : "";
    const size_t length = strlen(bar) + strlen(part->text);

    if ((part->text[0] == '\0') || ((used + length) > (size_t)width) ||
        ((used + length) > APP_STATUS_MAX))
    {
        return;
    }
    (void)snprintf(&text[used], (APP_STATUS_MAX + 1u) - used, "%s%s", bar, part->text);
    for (int i = 0; (leds != NULL) && (i < part->leds.count) && (leds->count < APP_LEDS_MAX); i++)
    {
        leds->col[leds->count] = (int)(used + strlen(bar)) + part->leds.col[i];
        leds->state[leds->count] = part->leds.state[i];
        leds->count++;
    }
}

void app_status(const App *app, const RtLampState lamps[RT_LAMPS], AppLeds *leds, int width,
                char *text, size_t cap)
{
    static const char *const k_tdv_lamps[RT_LAMPS] = {"EXP", "APP", "BUSY", "MSG"};
    static const char *const k_vt_lamps[RT_LAMPS] = {"L1", "L2", "L3", "L4"};
    char line[APP_STATUS_MAX + 1u] = "";
    StatusPart part;
    RtConnStatus status;

    if ((app == NULL) || (lamps == NULL) || (text == NULL) || (cap == 0u))
    {
        return;
    }
    const bool vt100 = (app->session.settings.model == RT_MODEL_VT100);
    const bool sent = lamp_lit(app, app->sent_ms);
    const bool received = lamp_lit(app, app->received_ms);

    if (leds != NULL)
    {
        leds->count = 0;
    }
    session_status(&app->session, &status);
    /* In order; when the window is narrow the parts that do not fit drop out whole. */
    memset(&part, 0, sizeof part);
    (void)snprintf(part.text, sizeof part.text, " %s %s", app->program, APP_VERSION);
    add_part(line, width, leds, &part);
    (void)snprintf(part.text, sizeof part.text, " %s", vt100 ? "VT100" : "TDV 2200");
    add_part(line, width, leds, &part);
    /* the address, "not connected" or "closed: ..." (session_status): one word for the state */
    (void)snprintf(part.text, sizeof part.text, " %.150s", status.text);
    add_part(line, width, leds, &part);
    memset(&part, 0, sizeof part);
    if (leds != NULL)
    {
        part_lamp(&part, true, "tx", sent ? RT_LAMP_ON : RT_LAMP_OFF);
        part_lamp(&part, true, "rx", received ? RT_LAMP_ON : RT_LAMP_OFF);
    }
    else
    {
        (void)snprintf(part.text, sizeof part.text, " tx (%c) rx (%c)", sent ? 'x' : ' ',
                       received ? 'x' : ' ');
    }
    add_part(line, width, leds, &part);
    /* The lamps of the keyboard, in text (ndterm) only those lit and no part when none is. A
       window shows them only on its drawn keyboard (Ronny, 4 December 2026). */
    memset(&part, 0, sizeof part);
    for (int i = 0; (leds == NULL) && (i < RT_LAMPS); i++)
    {
        if (lamps[i] != RT_LAMP_OFF)
        {
            part_lamp(&part, false, vt100 ? k_vt_lamps[i] : k_tdv_lamps[i], lamps[i]);
        }
    }
    add_part(line, width, leds, &part);
    memset(&part, 0, sizeof part);
    (void)snprintf(part.text, sizeof part.text, " F12 menu");
    add_part(line, width, leds, &part);
    (void)snprintf(text, cap, "%s", line);
}

/* "1h 02m 03s" */
static void duration_text(time_t seconds, char *text, size_t cap)
{
    const long s = (long)seconds;

    (void)snprintf(text, cap, "%ldh %02ldm %02lds", s / 3600L, (s / 60L) % 60L, s % 60L);
}

/* One row "label : value" of the statistics page. */
static void stat_row(App *app, const char *label, const char *value)
{
    char row[MENU_STAT_LEN + 1u];

    /* A long label or value is cut on this row: it is for reading only. The widths add up to
       72, which fits the row (MENU_STAT_LEN), so gcc sees no cut it can not prove. */
    (void)snprintf(row, sizeof row, "%-25.25s : %.44s", label, value);
    menu_stat(&app->menu, row);
}

/* The rows of the statistics page, made new each time the menu is drawn. */
static void fill_stats(App *app)
{
    const Session *session = &app->session;
    const time_t now = time(NULL);
    char value[64];
    char label[40];
    RtConnStatus status;

    session_status(session, &status);
    menu_stats_clear(&app->menu);
    stat_row(app, "Address", status.text);
    stat_row(app, "Terminal type told", options_terminal_type(session->settings.model));
    duration_text((session->connected != 0) ? (now - session->connected) : 0, value, sizeof value);
    stat_row(app, "Connected for", (session->connected != 0) ? value : "-");
    duration_text(now - session->started, value, sizeof value);
    (void)snprintf(label, sizeof label, "%s running for", app->program);
    stat_row(app, label, value);
    (void)snprintf(value, sizeof value, "%llu sent, %llu received", (unsigned long long)status.sent,
                   (unsigned long long)status.received);
    stat_row(app, "This connection", value);
    (void)snprintf(value, sizeof value, "%llu sent, %llu received",
                   (unsigned long long)(session->sent_before + status.sent),
                   (unsigned long long)(session->received_before + status.received));
    stat_row(app, "All connections", value);
    (void)snprintf(value, sizeof value, "%u", session->connects);
    stat_row(app, "Connections opened", value);
    (void)snprintf(value, sizeof value, "%u", session->keys);
    stat_row(app, "Keys sent", value);
    (void)snprintf(value, sizeof value, "%u", session->breaks);
    stat_row(app, "Breaks sent", value);
    /* Counted by the terminal since it was made (or since the emulation was switched). */
    (void)snprintf(value, sizeof value, "%u", rt_term_unhandled(session->term));
    stat_row(app, "Sequences not carried out", value);
    if (app->mcp != NULL)
    {
        (void)snprintf(value, sizeof value, "127.0.0.1:%d/mcp, %u tools called", app->mcp->port,
                       (unsigned)app->mcp_calls);
        stat_row(app, "MCP server", value);
    }
}

void app_prepare_menu(App *app)
{
    if (app == NULL)
    {
        return;
    }
    menu_sync(&app->menu, &app->session.settings, session_connected(&app->session));
    fill_stats(app);
}

void app_disconnect(App *app)
{
    if (app != NULL)
    {
        menu_action(app, MENU_DISCONNECT);
    }
}

void app_ask_quit(App *app)
{
    if (app == NULL)
    {
        return;
    }
    if (!session_connected(&app->session))
    {
        app->quit = true;
        return;
    }
    menu_sync(&app->menu, &app->session.settings, true);
    menu_open(&app->menu, MENU_PAGE_QUIT);
    app->menu_changed = true;
}

void app_stop(App *app)
{
    if (app != NULL)
    {
        mcp_close(app->mcp);
        free(app->mcp);
        app->mcp = NULL;
        session_destroy(&app->session);
    }
}
