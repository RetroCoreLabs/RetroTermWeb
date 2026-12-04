/*
 * menu.c - the box that F12 opens in ndterm.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "menu.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "retroterm/rt_keys.h"
#include "writer.h"

#define BOX_WIDTH  76 /* columns of the box with its frame, when the window is wide enough */
#define TEXT_MAX   160u
#define PAGE_STEP  10 /* items moved by Page Up and Page Down */
#define MAIN_ITEMS 10
#define HOST_ITEMS 6
#define PICK_EXTRA 2 /* the first items of the ALT pick page: the library's key, and none */
#define ESC_TEXT   "\x1b"
#define FRAME_H    "\xe2\x94\x80" /* box drawing: light horizontal */
#define FRAME_V    "\xe2\x94\x82"
#define FRAME_TL   "\xe2\x94\x8c"
#define FRAME_TR   "\xe2\x94\x90"
#define FRAME_BL   "\xe2\x94\x94"
#define FRAME_BR   "\xe2\x94\x98"

/* The items of the page of one host, in this order. */
enum
{
    HOST_CONNECT,
    HOST_NAME,
    HOST_ADDRESS,
    HOST_MODEL,
    HOST_LANGUAGE,
    HOST_DELETE
};

/* The items of the first page, in this order. */
enum
{
    ITEM_CONNECT,
    ITEM_HOSTS,
    ITEM_MODEL,
    ITEM_LANGUAGE,
    ITEM_SEND,
    ITEM_BREAK,
    ITEM_CLEAR,
    ITEM_ALT,
    ITEM_STATS,
    ITEM_QUIT
};

const char *menu_language_name(RtLanguage language)
{
    /* The order of RtLanguage. SDS and FAO are named by their codes: what they stand for is
       not written in the sources of the library, the TypeScript or the C# emulator. */
    static const char *const k_names[RT_LANG_COUNT] = {
        "Norwegian", "Danish", "Swedish", "German", "US ASCII", "French",
        "SDS",       "FAO",    "English", "Swiss",  "Finnish",  "Icelandic"};

    return ((unsigned)language < RT_LANG_COUNT) ? k_names[language] : "?";
}

static const char *model_name(RtModel model)
{
    return (model == RT_MODEL_VT100) ? "VT100" : "TDV 2200";
}

void menu_open(Menu *menu, MenuPage page)
{
    if (menu == NULL)
    {
        return;
    }
    menu->open = true;
    menu->page = page;
    menu->selected = 0;
    (void)snprintf(menu->line, sizeof menu->line, "%s", menu->last);
    menu->message[0] = '\0';
}

void menu_sync(Menu *menu, const AppSettings *settings, bool connected)
{
    if ((menu != NULL) && (settings != NULL))
    {
        menu->settings = *settings;
        menu->connected = connected;
    }
}

void menu_last(Menu *menu, const char *text)
{
    if ((menu != NULL) && (text != NULL))
    {
        (void)snprintf(menu->last, sizeof menu->last, "%s", text);
    }
}

void menu_stats_clear(Menu *menu)
{
    if (menu != NULL)
    {
        menu->stat_count = 0;
    }
}

void menu_stat(Menu *menu, const char *text)
{
    if ((menu != NULL) && (text != NULL) && (menu->stat_count < MENU_STATS_MAX))
    {
        (void)snprintf(menu->stats[menu->stat_count], sizeof menu->stats[0], "%s", text);
        menu->stat_count++;
    }
}

void menu_message(Menu *menu, const char *text)
{
    if ((menu != NULL) && (text != NULL))
    {
        (void)snprintf(menu->message, sizeof menu->message, "%s", text);
    }
}

static int item_count(const Menu *menu)
{
    int slots = 0;

    (void)settings_alt_slots(&slots);
    switch (menu->page)
    {
    case MENU_PAGE_MAIN:
        return MAIN_ITEMS;
    case MENU_PAGE_MODEL:
        return 2;
    case MENU_PAGE_LANGUAGE:
        return (int)RT_LANG_COUNT;
    case MENU_PAGE_SEND:
        return rt_keys_count();
    case MENU_PAGE_ALT:
        return slots;
    case MENU_PAGE_ALT_PICK:
        return PICK_EXTRA + rt_keys_count();
    case MENU_PAGE_HOSTS:
        return menu->settings.host_count + 1;
    case MENU_PAGE_HOST:
        return HOST_ITEMS;
    case MENU_PAGE_STATS:
        return menu->stat_count;
    case MENU_PAGE_QUIT:
        return 2;
    case MENU_PAGE_CONNECT:
    default:
        return 0;
    }
}

/* Keys of the PC that stand for a TDV key, by rt_keys_find_host, with the names shown. */
// clang-format off
static const struct
{
    int host;
    const char *name;
} k_pc_keys[] = {
    {RT_HOST_ESCAPE, "Esc"},       {RT_HOST_TAB, "Tab"},         {RT_HOST_RETURN, "Return"},
    {RT_HOST_BACKSPACE, "Backspace"}, {RT_HOST_INSERT, "Insert"}, {RT_HOST_DELETE, "Delete"},
    {RT_HOST_HOME, "Home"},        {RT_HOST_END, "End"},         {RT_HOST_PAGEUP, "PageUp"},
    {RT_HOST_PAGEDOWN, "PageDown"}, {RT_HOST_UP, "Up"},          {RT_HOST_DOWN, "Down"},
    {RT_HOST_LEFT, "Left"},        {RT_HOST_RIGHT, "Right"},     {RT_HOST_PRINT, "PrintScreen"},
    {RT_HOST_F1, "F1"},     {RT_HOST_F1 + 1, "F2"}, {RT_HOST_F1 + 2, "F3"}, {RT_HOST_F1 + 3, "F4"},
    {RT_HOST_F1 + 4, "F5"}, {RT_HOST_F1 + 5, "F6"}, {RT_HOST_F1 + 6, "F7"}, {RT_HOST_F1 + 7, "F8"},
};
// clang-format on

/* Add a name to a list of names separated by blanks. */
static void add_name(char *text, size_t cap, const char *name)
{
    const size_t used = strlen(text);

    (void)snprintf(&text[used], cap - used, "%s%s", (used > 0u) ? " " : "", name);
}

/* The keys of the PC that send a TDV key: plain PC keys, then ALT with a key. */
static void sent_by(const Menu *menu, int key, char *text, size_t cap)
{
    char name[24];
    int slots = 0;
    const SettingsAltSlot *slot = settings_alt_slots(&slots);

    text[0] = '\0';
    for (size_t i = 0u; i < (sizeof k_pc_keys / sizeof k_pc_keys[0]); i++)
    {
        if (rt_keys_find_host(k_pc_keys[i].host) == key)
        {
            add_name(text, cap, k_pc_keys[i].name);
        }
    }
    for (int i = 0; i < slots; i++)
    {
        if (settings_alt_key(&menu->settings, slot[i].host, false) == key)
        {
            (void)snprintf(name, sizeof name, "Alt+%s", slot[i].name);
            add_name(text, cap, name);
        }
    }
    /* The PUSH keys of the library: Alt+1 to Alt+8 and Alt+F1 to Alt+F8. */
    for (int i = 0; i < 8; i++)
    {
        if (rt_keys_find_alt('1' + i, false) == key)
        {
            (void)snprintf(name, sizeof name, "Alt+%d Alt+F%d", i + 1, i + 1);
            add_name(text, cap, name);
        }
    }
}

/* "G53  HJELP" for a key, with the label of the key top in the language when it differs;
 * "-" for none. */
static void key_text(const Menu *menu, int key, char *text, size_t cap)
{
    const RtKeyInfo *info = rt_keys_info(key);
    RtKeyLabel label = {0};

    if (info == NULL)
    {
        (void)snprintf(text, cap, "-");
        return;
    }
    const bool labelled = (rt_keys_label(key, menu->settings.language, &label) == 1) &&
                          (label.primary != NULL) && (strcmp(label.primary, info->name) != 0);

    (void)snprintf(text, cap, "%-4s %s%s%s%s", info->grid, info->name, labelled ? " (" : "",
                   labelled ? label.primary : "", labelled ? ")" : "");
}

/* A TDV key with the keys of the PC that send it, in two columns. */
static void send_text(const Menu *menu, int key, char *text, size_t cap)
{
    char name[TEXT_MAX];
    char keys[TEXT_MAX];

    key_text(menu, key, name, sizeof name);
    sent_by(menu, key, keys, sizeof keys);
    (void)snprintf(text, cap, "%-26s %s", name, keys);
}

static void main_item(const Menu *menu, int item, char *text, size_t cap)
{
    switch (item)
    {
    case ITEM_CONNECT:
        (void)snprintf(text, cap, "%s", menu->connected ? "Disconnect" : "Connect ...");
        break;
    case ITEM_HOSTS:
        (void)snprintf(text, cap, "Hosts ...");
        break;
    case ITEM_MODEL:
        (void)snprintf(text, cap, "%-17s : %s", "Emulation", model_name(menu->settings.model));
        break;
    case ITEM_LANGUAGE:
        (void)snprintf(text, cap, "%-17s : %s", "Keyboard language",
                       menu_language_name(menu->settings.language));
        break;
    case ITEM_SEND:
        (void)snprintf(text, cap, "Send a TDV key ...");
        break;
    case ITEM_BREAK:
        (void)snprintf(text, cap, "Send break");
        break;
    case ITEM_CLEAR:
        (void)snprintf(text, cap, "Clear screen");
        break;
    case ITEM_ALT:
        (void)snprintf(text, cap, "Config keys ...");
        break;
    case ITEM_STATS:
        (void)snprintf(text, cap, "Statistics ...");
        break;
    case ITEM_QUIT:
    default:
        (void)snprintf(text, cap, "Quit ndterm");
        break;
    }
}

/* A row of the list of hosts. */
static void hosts_item(const Menu *menu, int item, char *text, size_t cap)
{
    if (item >= menu->settings.host_count)
    {
        (void)snprintf(text, cap, "Add a host ...");
        return;
    }
    const SettingsHost *host = &menu->settings.hosts[item];

    (void)snprintf(text, cap, "%-14.14s %-26.26s %-8s %s", host->name, host->address,
                   model_name(host->model), menu_language_name(host->language));
}

/* A row of the page of one host; the row being typed shows the line. */
static void host_item(const Menu *menu, int item, char *text, size_t cap)
{
    static const char *const k_labels[HOST_ITEMS] = {
        "", "Name", "Address", "Emulation", "Keyboard language", ""};
    const SettingsHost *host = &menu->settings.hosts[menu->slot];

    if ((menu->editing != 0) && (item == menu->editing))
    {
        (void)snprintf(text, cap, "%-17s > %s_", k_labels[item], menu->line);
        return;
    }
    switch (item)
    {
    case HOST_CONNECT:
        (void)snprintf(text, cap, "Connect");
        break;
    case HOST_NAME:
        (void)snprintf(text, cap, "%-17s : %s", k_labels[item], host->name);
        break;
    case HOST_ADDRESS:
        (void)snprintf(text, cap, "%-17s : %s", k_labels[item], host->address);
        break;
    case HOST_MODEL:
        (void)snprintf(text, cap, "%-17s : %s", k_labels[item], model_name(host->model));
        break;
    case HOST_LANGUAGE:
        (void)snprintf(text, cap, "%-17s : %s", k_labels[item], menu_language_name(host->language));
        break;
    case HOST_DELETE:
    default:
        (void)snprintf(text, cap, "Delete this host");
        break;
    }
}

/* The text of one item of the page. */
static void item_text(const Menu *menu, int item, char *text, size_t cap)
{
    char key[TEXT_MAX];
    int slots = 0;
    const SettingsAltSlot *slot = settings_alt_slots(&slots);

    switch (menu->page)
    {
    case MENU_PAGE_MAIN:
        main_item(menu, item, text, cap);
        break;
    case MENU_PAGE_MODEL:
        (void)snprintf(text, cap, "%s",
                       model_name((item == 1) ? RT_MODEL_VT100 : RT_MODEL_TDV2200));
        break;
    case MENU_PAGE_LANGUAGE:
        (void)snprintf(text, cap, "%-10s (%s)", menu_language_name((RtLanguage)item),
                       rt_keys_language_code((RtLanguage)item));
        break;
    case MENU_PAGE_SEND:
        send_text(menu, item, text, cap);
        break;
    case MENU_PAGE_ALT:
        key_text(menu, settings_alt_key(&menu->settings, slot[item].host, false), key, sizeof key);
        (void)snprintf(text, cap, "Alt+%-10s %s%s", slot[item].name, key,
                       (menu->settings.alt[item] != SETTINGS_ALT_DEFAULT) ? "  (changed)" : "");
        break;
    case MENU_PAGE_ALT_PICK:
        if (item >= PICK_EXTRA)
        {
            key_text(menu, item - PICK_EXTRA, text, cap);
            break;
        }
        key_text(menu, rt_keys_find_alt(slot[menu->slot].host, false), key, sizeof key);
        (void)snprintf(text, cap, (item == 0) ? "As at first: %s" : "No TDV key", key);
        break;
    case MENU_PAGE_HOSTS:
        hosts_item(menu, item, text, cap);
        break;
    case MENU_PAGE_HOST:
        host_item(menu, item, text, cap);
        break;
    case MENU_PAGE_STATS:
        (void)snprintf(text, cap, "%s", menu->stats[item]);
        break;
    case MENU_PAGE_QUIT:
        (void)snprintf(text, cap, "%s",
                       (item == 0) ? "No, go back (N)" : "Yes, disconnect and quit (Y)");
        break;
    case MENU_PAGE_CONNECT:
    default:
        text[0] = '\0';
        break;
    }
}

static const char *page_title(MenuPage page)
{
    /* One per MenuPage, in its order. */
    static const char *const k_titles[MENU_PAGE_QUIT + 1] = {"ndterm",
                                                             "Connect",
                                                             "Emulation",
                                                             "Keyboard language",
                                                             "Send a TDV key",
                                                             "Config keys",
                                                             "Alt key: pick a TDV key",
                                                             "Hosts",
                                                             "Host",
                                                             "Statistics",
                                                             "Disconnect and quit?"};

    return k_titles[((unsigned)page <= (unsigned)MENU_PAGE_QUIT) ? (unsigned)page : 0u];
}

/* Go to a page with an item chosen. */
static void go(Menu *menu, MenuPage page, int selected)
{
    menu->page = page;
    menu->selected = selected;
}

/* Return on the first page. */
static MenuAction take_main(Menu *menu)
{
    switch (menu->selected)
    {
    case ITEM_CONNECT:
        if (menu->connected)
        {
            return MENU_DISCONNECT;
        }
        go(menu, MENU_PAGE_CONNECT, 0);
        (void)snprintf(menu->line, sizeof menu->line, "%s", menu->last);
        return MENU_NONE;
    case ITEM_HOSTS:
        go(menu, MENU_PAGE_HOSTS, 0);
        return MENU_NONE;
    case ITEM_MODEL:
        go(menu, MENU_PAGE_MODEL, (menu->settings.model == RT_MODEL_VT100) ? 1 : 0);
        return MENU_NONE;
    case ITEM_LANGUAGE:
        go(menu, MENU_PAGE_LANGUAGE, (int)menu->settings.language);
        return MENU_NONE;
    case ITEM_SEND:
        go(menu, MENU_PAGE_SEND, 0);
        return MENU_NONE;
    case ITEM_BREAK:
        menu->open = false;
        return MENU_BREAK;
    case ITEM_CLEAR:
        menu->open = false;
        return MENU_CLEAR;
    case ITEM_ALT:
        go(menu, MENU_PAGE_ALT, 0);
        return MENU_NONE;
    case ITEM_STATS:
        go(menu, MENU_PAGE_STATS, 0);
        return MENU_NONE;
    case ITEM_QUIT:
    default:
        if (menu->connected)
        {
            go(menu, MENU_PAGE_QUIT, 0); /* ask first: the connection would be lost */
            return MENU_NONE;
        }
        menu->open = false;
        return MENU_QUIT;
    }
}

/* "Add a host": a new host with the last address and the model and language in use. */
static MenuAction add_host(Menu *menu)
{
    AppSettings *s = &menu->settings;

    if (s->host_count >= SETTINGS_HOSTS_MAX)
    {
        menu_message(menu, "the list is full");
        return MENU_NONE;
    }
    SettingsHost *host = &s->hosts[s->host_count];

    (void)snprintf(host->name, sizeof host->name, "host %d", s->host_count + 1);
    (void)snprintf(host->address, sizeof host->address, "%s", menu->last);
    host->model = s->model;
    host->language = s->language;
    menu->slot = s->host_count;
    s->host_count++;
    go(menu, MENU_PAGE_HOST, HOST_NAME);
    menu->editing = HOST_NAME;
    (void)snprintf(menu->line, sizeof menu->line, "%s", host->name);
    return MENU_SAVE_HOSTS;
}

/* Return on the page of one host. */
static MenuAction take_host(Menu *menu)
{
    AppSettings *s = &menu->settings;
    SettingsHost *host = &s->hosts[menu->slot];

    switch (menu->selected)
    {
    case HOST_CONNECT:
        menu->open = false;
        return MENU_CONNECT_HOST;
    case HOST_NAME:
    case HOST_ADDRESS:
        menu->editing = menu->selected;
        (void)snprintf(menu->line, sizeof menu->line, "%s",
                       (menu->selected == HOST_NAME) ? host->name : host->address);
        return MENU_NONE;
    case HOST_MODEL:
        host->model = (host->model == RT_MODEL_VT100) ? RT_MODEL_TDV2200 : RT_MODEL_VT100;
        return MENU_SAVE_HOSTS;
    case HOST_LANGUAGE:
        host->language = (RtLanguage)(((int)host->language + 1) % (int)RT_LANG_COUNT);
        return MENU_SAVE_HOSTS;
    case HOST_DELETE:
    default:
        memmove(host, host + 1, (size_t)(s->host_count - menu->slot - 1) * sizeof *host);
        s->host_count--;
        go(menu, MENU_PAGE_HOSTS, (menu->slot < s->host_count) ? menu->slot : s->host_count);
        return MENU_SAVE_HOSTS;
    }
}

static MenuAction connect_key_line(Menu *menu, const KeyEvent *event);

/* A key while the name or the address of a host is typed. */
static MenuAction host_typing(Menu *menu, const KeyEvent *event)
{
    SettingsHost *host = &menu->settings.hosts[menu->slot];
    const bool is_key = (event->kind == KEY_EVENT_KEY);

    if (is_key && (event->host == RT_HOST_ESCAPE))
    {
        menu->editing = 0; /* the text stays as it was */
        return MENU_NONE;
    }
    if (!is_key || (event->host != RT_HOST_RETURN))
    {
        const size_t limit = (menu->editing == HOST_NAME) ? SETTINGS_NAME_MAX : SETTINGS_LAST_MAX;
        const size_t length = strlen(menu->line);

        /* "|" would end the field in the settings file. */
        if ((event->kind == KEY_EVENT_TEXT) && (event->codepoint == '|'))
        {
            return MENU_NONE;
        }
        if ((length >= limit) && (event->kind == KEY_EVENT_TEXT))
        {
            return MENU_NONE;
        }
        return connect_key_line(menu, event);
    }
    if (menu->line[0] == '\0')
    {
        menu_message(menu, "it can not be empty");
        return MENU_NONE;
    }
    if (menu->editing == HOST_NAME)
    {
        /* Typing stops at SETTINGS_NAME_MAX characters; the length here says so to gcc. */
        (void)snprintf(host->name, sizeof host->name, "%.*s", (int)SETTINGS_NAME_MAX, menu->line);
    }
    else
    {
        (void)snprintf(host->address, sizeof host->address, "%s", menu->line);
    }
    menu->editing = 0;
    return MENU_SAVE_HOSTS;
}

/* Return on a page. */
static MenuAction take(Menu *menu)
{
    switch (menu->page)
    {
    case MENU_PAGE_MAIN:
        return take_main(menu);
    case MENU_PAGE_CONNECT:
        return (menu->line[0] != '\0') ? MENU_CONNECT : MENU_NONE;
    case MENU_PAGE_MODEL:
        menu->model = (menu->selected == 1) ? RT_MODEL_VT100 : RT_MODEL_TDV2200;
        go(menu, MENU_PAGE_MAIN, ITEM_MODEL);
        return MENU_SET_MODEL;
    case MENU_PAGE_LANGUAGE:
        menu->language = (RtLanguage)menu->selected;
        go(menu, MENU_PAGE_MAIN, ITEM_LANGUAGE);
        return MENU_SET_LANGUAGE;
    case MENU_PAGE_SEND:
        menu->key = menu->selected;
        menu->open = false;
        return MENU_PRESS;
    case MENU_PAGE_ALT:
        menu->slot = menu->selected;
        go(menu, MENU_PAGE_ALT_PICK, 0);
        return MENU_NONE;
    case MENU_PAGE_HOSTS:
        if (menu->selected >= menu->settings.host_count)
        {
            return add_host(menu);
        }
        menu->slot = menu->selected;
        go(menu, MENU_PAGE_HOST, HOST_CONNECT);
        return MENU_NONE;
    case MENU_PAGE_HOST:
        return take_host(menu);
    case MENU_PAGE_STATS:
        return MENU_NONE;
    case MENU_PAGE_QUIT:
        if (menu->selected == 0)
        {
            go(menu, MENU_PAGE_MAIN, ITEM_QUIT);
            return MENU_NONE;
        }
        menu->open = false;
        return MENU_QUIT;
    case MENU_PAGE_ALT_PICK:
    default:
        menu->key = (menu->selected == 0)   ? SETTINGS_ALT_DEFAULT
                    : (menu->selected == 1) ? SETTINGS_ALT_NONE
                                            : (menu->selected - PICK_EXTRA);
        go(menu, MENU_PAGE_ALT, menu->slot);
        return MENU_SET_ALT;
    }
}

/* Esc: one page back; from the first page the menu closes. */
static MenuAction back(Menu *menu)
{
    /* One entry per MenuPage, in its order: the item of the first page to go back to. The
       ALT pick page and the page of one host go back elsewhere, below. */
    static const int k_return_to[MENU_PAGE_QUIT + 1] = {
        [MENU_PAGE_MAIN] = 0,           [MENU_PAGE_CONNECT] = ITEM_CONNECT,
        [MENU_PAGE_MODEL] = ITEM_MODEL, [MENU_PAGE_LANGUAGE] = ITEM_LANGUAGE,
        [MENU_PAGE_SEND] = ITEM_SEND,   [MENU_PAGE_ALT] = ITEM_ALT,
        [MENU_PAGE_ALT_PICK] = 0,       [MENU_PAGE_HOSTS] = ITEM_HOSTS,
        [MENU_PAGE_HOST] = 0,           [MENU_PAGE_STATS] = ITEM_STATS,
        [MENU_PAGE_QUIT] = ITEM_QUIT};

    if (menu->page == MENU_PAGE_MAIN)
    {
        menu->open = false;
        return MENU_CLOSE;
    }
    if (menu->page == MENU_PAGE_ALT_PICK)
    {
        go(menu, MENU_PAGE_ALT, menu->slot);
        return MENU_NONE;
    }
    if (menu->page == MENU_PAGE_HOST)
    {
        go(menu, MENU_PAGE_HOSTS, menu->slot);
        return MENU_NONE;
    }
    go(menu, MENU_PAGE_MAIN, k_return_to[menu->page]);
    return MENU_NONE;
}

/* A letter in a list: the next item whose name starts with it. */
static void jump(Menu *menu, uint32_t letter)
{
    const int count = item_count(menu);
    char text[TEXT_MAX];

    for (int step = 1; step <= count; step++)
    {
        const int item = (menu->selected + step) % count;

        item_text(menu, item, text, sizeof text);
        /* In the key lists the name comes after the key number and its blanks. */
        const bool keys = (menu->page == MENU_PAGE_SEND) || (menu->page == MENU_PAGE_ALT_PICK);
        const char *name = text;

        if (keys)
        {
            name += strcspn(name, " ");
            name += strspn(name, " ");
        }
        if (toupper((unsigned char)name[0]) == toupper((int)letter))
        {
            menu->selected = item;
            return;
        }
    }
}

/* A key on a typed line: Backspace, or a printable ASCII character. */
static MenuAction connect_key_line(Menu *menu, const KeyEvent *event)
{
    const size_t length = strlen(menu->line);

    if ((event->kind == KEY_EVENT_KEY) && (event->host == RT_HOST_BACKSPACE) && (length > 0u))
    {
        menu->line[length - 1u] = '\0';
    }
    else if ((event->kind == KEY_EVENT_TEXT) && (event->codepoint >= 0x20u) &&
             (event->codepoint < 0x7Fu) && (length < MENU_LINE_MAX))
    {
        menu->line[length] = (char)event->codepoint;
        menu->line[length + 1u] = '\0';
    }
    else
    {
        /* other keys are not taken on this line */
    }
    return MENU_NONE;
}

/* Up, Down, Page Up, Page Down, Home, End in a list. */
static void move(Menu *menu, int host)
{
    const int count = item_count(menu);
    int to = menu->selected;

    to += (host == RT_HOST_UP) ? -1 : (host == RT_HOST_DOWN) ? 1 : 0;
    to += (host == RT_HOST_PAGEUP) ? -PAGE_STEP : (host == RT_HOST_PAGEDOWN) ? PAGE_STEP : 0;
    to = (host == RT_HOST_HOME) ? 0 : (host == RT_HOST_END) ? (count - 1) : to;
    menu->selected = (to < 0) ? 0 : (to >= count) ? (count - 1) : to;
}

MenuAction menu_event(Menu *menu, const KeyEvent *event)
{
    if ((menu == NULL) || (event == NULL) || !menu->open)
    {
        return MENU_CLOSE;
    }
    const bool is_key = (event->kind == KEY_EVENT_KEY);

    menu->message[0] = '\0';
    if (is_key && (event->host == (RT_HOST_F1 + 11)))
    {
        menu->open = false;
        return MENU_CLOSE;
    }
    if ((menu->page == MENU_PAGE_HOST) && (menu->editing != 0))
    {
        return host_typing(menu, event);
    }
    if (is_key && (event->host == RT_HOST_ESCAPE))
    {
        return back(menu);
    }
    if ((menu->page == MENU_PAGE_QUIT) && (event->kind == KEY_EVENT_TEXT))
    {
        const uint32_t answer = event->codepoint | 0x20u; /* lower case */

        if ((answer == 'y') || (answer == 'n'))
        {
            menu->selected = (answer == 'y') ? 1 : 0;
            return take(menu);
        }
    }
    if (is_key && (event->host == RT_HOST_RETURN))
    {
        return take(menu);
    }
    if (menu->page == MENU_PAGE_CONNECT)
    {
        return connect_key_line(menu, event);
    }
    if (is_key)
    {
        move(menu, event->host);
    }
    else if ((event->kind == KEY_EVENT_TEXT) && (event->codepoint > 0x20u) &&
             (event->codepoint < 0x7Fu))
    {
        jump(menu, event->codepoint);
    }
    else
    {
        /* nothing for this event */
    }
    return MENU_NONE;
}

/* One row of the box: frame, text cut or filled to the width, frame. */
static void box_row(Writer *w, int row, int col, int width, const char *text, bool chosen)
{
    const int room = width - 4;
    int used = 0;

    writer_cursor(w, row, col);
    writer_text(w, ESC_TEXT "[0;1;37;44m" FRAME_V " ");
    if (chosen)
    {
        writer_text(w, ESC_TEXT "[0;30;47m");
    }
    /* Count characters, not bytes: a label of the key top may be UTF-8. A byte 10xxxxxx
       continues the character before it. */
    for (size_t at = 0u; (text[at] != '\0') && (used < room); at++)
    {
        writer_bytes(w, &text[at], 1u);
        while (((uint8_t)text[at + 1u] & 0xC0u) == 0x80u)
        {
            at++;
            writer_bytes(w, &text[at], 1u);
        }
        used++;
    }
    for (; used < room; used++)
    {
        writer_text(w, " ");
    }
    writer_text(w, ESC_TEXT "[0;1;37;44m " FRAME_V);
}

/* The help line at the foot of a page: a bar of black on cyan across the inside of the frame,
 * so it is never taken for a menu row (white on blue) or the chosen row (black on white).
 * Ronny, 4 December 2026. The help texts are ASCII, one byte a column. */
static void box_footer(Writer *w, int row, int col, int width, const char *text)
{
    const int room = width - 2;
    int used = 0;

    writer_cursor(w, row, col);
    writer_text(w, ESC_TEXT "[0;1;37;44m" FRAME_V ESC_TEXT "[0;30;46m ");
    used++;
    for (; (text[used - 1] != '\0') && (used < room); used++)
    {
        writer_bytes(w, &text[used - 1], 1u);
    }
    for (; used < room; used++)
    {
        writer_text(w, " ");
    }
    writer_text(w, ESC_TEXT "[0;1;37;44m" FRAME_V);
}

static void box_edge(Writer *w, int row, int col, int width, const char *title)
{
    const bool top = (title != NULL);
    int used = 0;

    writer_cursor(w, row, col);
    writer_text(w, ESC_TEXT "[0;1;37;44m");
    writer_text(w, top ? FRAME_TL FRAME_H " " : FRAME_BL);
    used = top ? 3 : 1;
    for (; top && (title[used - 3] != '\0') && (used < (width - 2)); used++)
    {
        writer_bytes(w, &title[used - 3], 1u);
    }
    if (top && (used < (width - 2)))
    {
        writer_text(w, " ");
        used++;
    }
    for (; used < (width - 1); used++)
    {
        writer_text(w, FRAME_H);
    }
    writer_text(w, top ? FRAME_TR : FRAME_BR);
}

/* The rows of the connect page. */
static int connect_rows(const Menu *menu, Writer *w, int row, int col, int width)
{
    char text[TEXT_MAX + MENU_LINE_MAX];
    const size_t room = (size_t)(width - 7);
    const size_t length = strlen(menu->line);
    const char *shown = (length > room) ? &menu->line[length - room] : menu->line;

    box_row(w, row, col, width, "Address, as on the command line:", false);
    box_row(w, row + 1, col, width, "  localhost 2323   nd100:23   --serial /dev/ttyS0 9600",
            false);
    (void)snprintf(text, sizeof text, "> %s_", shown);
    box_row(w, row + 2, col, width, text, true);
    return 3;
}

size_t menu_draw(const Menu *menu, int rows, int cols, char *buf, size_t cap)
{
    if ((menu == NULL) || (buf == NULL) || !menu->open || (rows < 6) || (cols < 20))
    {
        return 0u;
    }
    Writer w = {buf, cap, 0u, false};
    const int width = (cols - 2 < BOX_WIDTH) ? (cols - 2) : BOX_WIDTH;
    const int count = item_count(menu);
    const int list = ((count + 4) > (rows - 2)) ? (rows - 6) : count; /* list rows shown */
    const int height = (menu->page == MENU_PAGE_CONNECT) ? 7 : (list + 4);
    const int top_row = (rows - height) / 2;
    const int col = (cols - width) / 2;
    const int first = (menu->selected < list) ? 0 : (menu->selected - list + 1);
    char text[TEXT_MAX];
    int row = top_row + 1;

    writer_text(&w, ESC_TEXT "[?25l");
    box_edge(&w, top_row, col, width, page_title(menu->page));
    if (menu->page == MENU_PAGE_CONNECT)
    {
        row += connect_rows(menu, &w, row, col, width);
    }
    for (int i = 0; (menu->page != MENU_PAGE_CONNECT) && (i < list); i++)
    {
        item_text(menu, first + i, text, sizeof text);
        box_row(&w, row, col, width, text, (first + i) == menu->selected);
        row++;
    }
    box_row(&w, row, col, width, menu->message, false);
    box_footer(&w, row + 1, col, width,
               (menu->page == MENU_PAGE_CONNECT) ? "Return: connect   Esc: back   F12: close"
                                                 : "Up/Down, Return   Esc: back   F12: close");
    box_edge(&w, row + 2, col, width, NULL);
    writer_text(&w, ESC_TEXT "[0m");
    return w.full ? 0u : w.used;
}
