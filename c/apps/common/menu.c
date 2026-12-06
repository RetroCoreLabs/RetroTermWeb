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

#define BOX_WIDTH   76 /* columns of the box with its frame, when the window is wide enough */
#define TEXT_MAX    160u
#define PAGE_STEP   10 /* items moved by Page Up and Page Down */
#define MAIN_ITEMS  13 /* with Colours, Screen font and Keyboard; ndterm shows three rows less */
/* The rows of a program that draws itself (ndtermx): Colours, Screen font and Keyboard */
#define DRAWN_ITEMS 3
#define HOST_ITEMS  6
#define PICK_EXTRA  2 /* the first items of the key pick page: the key at first, and none */
#define ESC_TEXT    "\x1b"
#define FRAME_H     "\xe2\x94\x80" /* box drawing: light horizontal */
#define FRAME_V     "\xe2\x94\x82"
#define FRAME_TL    "\xe2\x94\x8c"
#define FRAME_TR    "\xe2\x94\x90"
#define FRAME_BL    "\xe2\x94\x94"
#define FRAME_BR    "\xe2\x94\x98"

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
    ITEM_COLOURS,
    ITEM_FONT,
    ITEM_KEYBOARD, /* the drawn keyboard of ndtermx; also Shift+F11 */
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

/* The first page leaves out Colours, Screen font and Keyboard (ITEM_COLOURS and the
   DRAWN_ITEMS - 1 items after it) in a
   program that does not draw itself (ndterm), so there a row of the page is not the item:
   these two turn one into the other. */
static int main_item_of(const Menu *menu, int row)
{
    return (!menu->has_colours && (row >= ITEM_COLOURS)) ? (row + DRAWN_ITEMS) : row;
}

static int main_row_of(const Menu *menu, int item)
{
    if (menu->has_colours || (item < ITEM_COLOURS))
    {
        return item;
    }
    return (item >= (ITEM_COLOURS + DRAWN_ITEMS)) ? (item - DRAWN_ITEMS) : ITEM_COLOURS;
}

/* The name of the colours chosen, or the two hex colours. */
static void colours_name(const RtColours *colours, char *text, size_t cap)
{
    if (rt_colours_text(colours, text, cap) == 0u)
    {
        (void)snprintf(text, cap, "?");
    }
}

static int item_count(const Menu *menu)
{
    int sets = 0;
    int slots = 0;

    (void)rt_keymap_slots(&slots);
    switch (menu->page)
    {
    case MENU_PAGE_MAIN:
        return menu->has_colours ? MAIN_ITEMS : (MAIN_ITEMS - DRAWN_ITEMS);
    case MENU_PAGE_COLOURS:
        (void)rt_colours_sets(&sets);
        return sets + 1; /* and "Own colours" */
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
    case MENU_PAGE_OWN:
    default:
        return 0;
    }
}

/* "G53  HJELP" for a key, with the label of the key top in the language when it differs;
 * "-" for none. The text is the library's, shared with sintranx. */
static void key_text(const Menu *menu, int key, char *text, size_t cap)
{
    (void)rt_keymap_title(key, menu->settings.language, text, cap);
}

/* What a slot sends before it is changed. A plain key whose TDV key the library does not name
 * (Shift+F1, or F9 with no TDV key) sends what the terminal sends for it. */
static void first_text(const Menu *menu, int slot, char *text, size_t cap)
{
    const int first = rt_keymap_first(slot);
    const RtKeymapSlot *slots = rt_keymap_slots(NULL);

    if ((first == RT_KEYMAP_NONE) && (slots[slot].mods != (unsigned)RT_MOD_ALT))
    {
        (void)snprintf(text, cap, "as the terminal sends it");
        return;
    }
    key_text(menu, first, text, cap);
}

/* What a slot sends now: the key of the map, or the key at first. */
static void slot_text(const Menu *menu, int slot, char *text, size_t cap)
{
    const int key = menu->settings.keys.key[slot];

    if (key == RT_KEYMAP_DEFAULT)
    {
        first_text(menu, slot, text, cap);
        return;
    }
    key_text(menu, key, text, cap);
}

/* A TDV key with the keys of the PC that send it, in two columns. */
static void send_text(const Menu *menu, int key, char *text, size_t cap)
{
    char name[TEXT_MAX];
    char keys[TEXT_MAX];

    key_text(menu, key, name, sizeof name);
    (void)rt_keymap_sent_by(&menu->settings.keys, key, keys, sizeof keys);
    /* The widths (26 + 1 + 100) are below the room of a menu row, so no row is cut. */
    (void)snprintf(text, cap, "%-26.40s %.100s", name, keys);
}

static void main_item(const Menu *menu, int item, char *text, size_t cap)
{
    char name[40];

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
    case ITEM_COLOURS:
        colours_name(&menu->settings.colours, name, sizeof name);
        (void)snprintf(text, cap, "%-17s : %s", "Colours", name);
        break;
    case ITEM_FONT:
        (void)snprintf(text, cap, "%-17s : %s", "Screen font",
                       (strcmp(menu->settings.font, "rom") == 0)        ? "ROM"
                       : (strcmp(menu->settings.font, "truetype") == 0) ? "TrueType"
                                                                        : menu->settings.font);
        break;
    case ITEM_KEYBOARD:
        (void)snprintf(text, cap, "%s keyboard (Shift+F11)",
                       menu->keyboard_shown ? "Hide" : "Show");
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

/* A row of the colours page: a set with its two colours, or "Own colours". */
static void colours_item(const Menu *menu, int item, char *text, size_t cap)
{
    int count = 0;
    const RtColourSet *sets = rt_colours_sets(&count);
    const RtColours *chosen = &menu->settings.colours;
    const RtColourSet *set = (item < count) ? &sets[item] : NULL;

    if (set == NULL)
    {
        (void)snprintf(text, cap, "Own colours ...%s",
                       (chosen->set == RT_COLOURS_OWN) ? "  (in use)" : "");
        return;
    }
    (void)snprintf(text, cap, "%-16s #%06X on #%06X%s", set->name,
                   (unsigned)(set->foreground & 0xFFFFFFu), (unsigned)(set->background & 0xFFFFFFu),
                   (chosen->set == item) ? "  (in use)" : "");
}

/* The text of one item of the page. */
static void item_text(const Menu *menu, int item, char *text, size_t cap)
{
    char key[TEXT_MAX];
    int slots = 0;
    const RtKeymapSlot *slot = rt_keymap_slots(&slots);

    switch (menu->page)
    {
    case MENU_PAGE_MAIN:
        main_item(menu, main_item_of(menu, item), text, cap);
        break;
    case MENU_PAGE_COLOURS:
        colours_item(menu, item, text, cap);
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
        slot_text(menu, item, key, sizeof key);
        (void)snprintf(text, cap, "%-14s %.100s%s", slot[item].name, key,
                       (menu->settings.keys.key[item] != RT_KEYMAP_DEFAULT) ? "  (changed)" : "");
        break;
    case MENU_PAGE_ALT_PICK:
        if (item >= PICK_EXTRA)
        {
            key_text(menu, item - PICK_EXTRA, text, cap);
            break;
        }
        first_text(menu, menu->slot, key, sizeof key);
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
    case MENU_PAGE_OWN:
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
                                                             "Key: pick a TDV key",
                                                             "Hosts",
                                                             "Host",
                                                             "Statistics",
                                                             "Colours",
                                                             "Own colours",
                                                             "Disconnect and quit?"};

    return k_titles[((unsigned)page <= (unsigned)MENU_PAGE_QUIT) ? (unsigned)page : 0u];
}

/* Go to a page with an item chosen. */
static void go(Menu *menu, MenuPage page, int selected)
{
    menu->page = page;
    menu->selected = selected;
}

/* Go to the first page with an item (ITEM_...) chosen. */
static void go_main(Menu *menu, int item)
{
    go(menu, MENU_PAGE_MAIN, main_row_of(menu, item));
}

/* Return on the first page. */
static MenuAction take_main(Menu *menu)
{
    switch (main_item_of(menu, menu->selected))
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
    case ITEM_COLOURS:
        go(menu, MENU_PAGE_COLOURS,
           (menu->settings.colours.set >= 0) ? menu->settings.colours.set : 0);
        return MENU_NONE;
    case ITEM_FONT:
        /* Return goes from one font to the other; the menu stays on the row. */
        memcpy(menu->font, menu->settings.font, sizeof menu->font);
        settings_next_font(menu->font, sizeof menu->font);
        memcpy(menu->settings.font, menu->font, sizeof menu->settings.font);
        return MENU_SET_FONT;
    case ITEM_KEYBOARD:
        menu->open = false; /* the keyboard is seen at once */
        return MENU_KEYBOARD;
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

/* Return on the colours page: a set is used at once; "Own colours" opens the typing line. */
static MenuAction take_colours(Menu *menu)
{
    int count = 0;

    (void)rt_colours_sets(&count);
    menu->colours = menu->settings.colours;
    if (menu->selected >= count)
    {
        (void)rt_colours_text(
            &(RtColours){RT_COLOURS_OWN, menu->colours.foreground, menu->colours.background},
            menu->line, sizeof menu->line);
        go(menu, MENU_PAGE_OWN, 0);
        return MENU_NONE;
    }
    menu->colours.set = menu->selected;
    go_main(menu, ITEM_COLOURS);
    return MENU_SET_COLOURS;
}

/* Return on the typing line of own colours. */
static MenuAction take_own(Menu *menu)
{
    RtColours own = menu->settings.colours;
    int count = 0;

    (void)rt_colours_sets(&count);
    /* Only two hex colours here: a set name is picked on the page before. */
    if ((rt_colours_take(&own, menu->line) != 0) || (own.set != RT_COLOURS_OWN))
    {
        menu_message(menu, "Two colours: text, then background, as #00FF88 #001911");
        return MENU_NONE;
    }
    menu->colours = own;
    go(menu, MENU_PAGE_COLOURS, count);
    return MENU_SET_COLOURS;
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
        go_main(menu, ITEM_MODEL);
        return MENU_SET_MODEL;
    case MENU_PAGE_LANGUAGE:
        menu->language = (RtLanguage)menu->selected;
        go_main(menu, ITEM_LANGUAGE);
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
    case MENU_PAGE_COLOURS:
        return take_colours(menu);
    case MENU_PAGE_OWN:
        return take_own(menu);
    case MENU_PAGE_QUIT:
        if (menu->selected == 0)
        {
            go_main(menu, ITEM_QUIT);
            return MENU_NONE;
        }
        menu->open = false;
        return MENU_QUIT;
    case MENU_PAGE_ALT_PICK:
    default:
        menu->key = (menu->selected == 0)   ? RT_KEYMAP_DEFAULT
                    : (menu->selected == 1) ? RT_KEYMAP_NONE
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
    static const int k_return_to[MENU_PAGE_QUIT + 1] = {[MENU_PAGE_MAIN] = 0,
                                                        [MENU_PAGE_CONNECT] = ITEM_CONNECT,
                                                        [MENU_PAGE_MODEL] = ITEM_MODEL,
                                                        [MENU_PAGE_LANGUAGE] = ITEM_LANGUAGE,
                                                        [MENU_PAGE_SEND] = ITEM_SEND,
                                                        [MENU_PAGE_ALT] = ITEM_ALT,
                                                        [MENU_PAGE_ALT_PICK] = 0,
                                                        [MENU_PAGE_HOSTS] = ITEM_HOSTS,
                                                        [MENU_PAGE_HOST] = 0,
                                                        [MENU_PAGE_STATS] = ITEM_STATS,
                                                        [MENU_PAGE_COLOURS] = ITEM_COLOURS,
                                                        [MENU_PAGE_OWN] = 0,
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
    if (menu->page == MENU_PAGE_OWN)
    {
        int count = 0;

        (void)rt_colours_sets(&count);
        go(menu, MENU_PAGE_COLOURS, count);
        return MENU_NONE;
    }
    go_main(menu, k_return_to[menu->page]);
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
    if ((menu->page == MENU_PAGE_CONNECT) || (menu->page == MENU_PAGE_OWN))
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

    const bool own = (menu->page == MENU_PAGE_OWN);

    box_row(
        w, row, col, width,
        own ? "Text colour, then background, as hex:" : "Address, as on the command line:", false);
    box_row(w, row + 1, col, width,
            own ? "  #00FF88 #001911   #FFBF00 #0A0800"
                : "  localhost 2323   nd100:23   --serial /dev/ttyS0 9600",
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
    const bool typing = (menu->page == MENU_PAGE_CONNECT) || (menu->page == MENU_PAGE_OWN);
    const int height = typing ? 7 : (list + 4);
    const int top_row = (rows - height) / 2;
    const int col = (cols - width) / 2;
    const int first = (menu->selected < list) ? 0 : (menu->selected - list + 1);
    char text[TEXT_MAX];
    int row = top_row + 1;

    writer_text(&w, ESC_TEXT "[?25l");
    box_edge(&w, top_row, col, width, page_title(menu->page));
    if (typing)
    {
        row += connect_rows(menu, &w, row, col, width);
    }
    for (int i = 0; !typing && (i < list); i++)
    {
        item_text(menu, first + i, text, sizeof text);
        box_row(&w, row, col, width, text, (first + i) == menu->selected);
        row++;
    }
    box_row(&w, row, col, width, menu->message, false);
    box_footer(&w, row + 1, col, width,
               (menu->page == MENU_PAGE_CONNECT) ? "Return: connect   Esc: back   F12: close"
               : typing                          ? "Return: use   Esc: back   F12: close"
                                                 : "Up/Down, Return   Esc: back   F12: close");
    box_edge(&w, row + 2, col, width, NULL);
    writer_text(&w, ESC_TEXT "[0m");
    return w.full ? 0u : w.used;
}
