/*
 * settings.c - the settings file of the programs.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "settings.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define LINE_MAX_BYTES 256

// clang-format off
static const SettingsAltSlot k_slots[SETTINGS_ALT_SLOTS] = {
    {'H', "H"}, {'S', "S"}, {'U', "U"}, {'P', "P"}, {'K', "K"}, {'V', "V"}, {'D', "D"},
    {'F', "F"}, {'M', "M"}, {'A', "A"}, {'L', "L"}, {'R', "R"}, {'E', "E"}, {'W', "W"},
    {'J', "J"}, {'I', "I"}, {'X', "X"}, {'B', "B"}, {'Q', "Q"}, {'T', "T"},
    {RT_HOST_BACKSPACE, "Backspace"}, {RT_HOST_DELETE, "Delete"},
    {RT_HOST_PAGEUP, "PageUp"}, {RT_HOST_PAGEDOWN, "PageDown"},
};
// clang-format on

void settings_defaults(AppSettings *settings)
{
    if (settings == NULL)
    {
        return;
    }
    settings->model = RT_MODEL_TDV2200;
    settings->language = RT_LANG_USASCII;
    settings->last[0] = '\0';
    settings->host_count = 0;
    for (int i = 0; i < SETTINGS_ALT_SLOTS; i++)
    {
        settings->alt[i] = SETTINGS_ALT_DEFAULT;
    }
}

const SettingsAltSlot *settings_alt_slots(int *count)
{
    if (count != NULL)
    {
        *count = SETTINGS_ALT_SLOTS;
    }
    return k_slots;
}

static int slot_of_host(int host)
{
    for (int i = 0; i < SETTINGS_ALT_SLOTS; i++)
    {
        if (k_slots[i].host == host)
        {
            return i;
        }
    }
    return -1;
}

static int slot_of_name(const char *name)
{
    for (int i = 0; i < SETTINGS_ALT_SLOTS; i++)
    {
        if (strcasecmp(k_slots[i].name, name) == 0)
        {
            return i;
        }
    }
    return -1;
}

int settings_alt_key(const AppSettings *settings, int host, bool shift)
{
    const int slot = (!shift && (settings != NULL)) ? slot_of_host(host) : -1;
    const int key = (slot >= 0) ? settings->alt[slot] : SETTINGS_ALT_DEFAULT;

    if (key != SETTINGS_ALT_DEFAULT)
    {
        return key;
    }
    /* Keys without a slot (F1 to F8, 1 to 8: the PUSH keys) always have the library's meaning. */
    const int library = rt_keys_find_alt(host, shift);

    return (library >= 0) ? library : SETTINGS_ALT_NONE;
}

void settings_keep(const AppSettings *in_use, AppSettings *saved)
{
    if ((in_use == NULL) || (saved == NULL))
    {
        return;
    }
    const RtModel model = saved->model;
    const RtLanguage language = saved->language;

    *saved = *in_use;
    saved->model = model;
    saved->language = language;
}

/* Cut the blanks off both ends of a text, in place. */
static char *trim(char *text)
{
    char *end = text + strlen(text);

    while (isspace((unsigned char)*text))
    {
        text++;
    }
    while ((end > text) && isspace((unsigned char)end[-1]))
    {
        end--;
    }
    *end = '\0';
    return text;
}

/* A key by name or number; SETTINGS_ALT_NONE for "none"; RT_KEYS_E_UNKNOWN otherwise. */
static int key_of(const char *value)
{
    if (strcasecmp(value, "none") == 0)
    {
        return SETTINGS_ALT_NONE;
    }
    const int by_name = rt_keys_find_name(value);

    return (by_name >= 0) ? by_name : rt_keys_find_grid(value);
}

static bool model_of(const char *value, RtModel *model)
{
    const bool vt100 = (strcasecmp(value, "vt100") == 0);

    *model = vt100 ? RT_MODEL_VT100 : RT_MODEL_TDV2200;
    return vt100 || (strcasecmp(value, "tdv2200") == 0);
}

static bool language_of(const char *value, RtLanguage *language)
{
    for (int i = 0; i < (int)RT_LANG_COUNT; i++)
    {
        if (strcasecmp(rt_keys_language_code((RtLanguage)i), value) == 0)
        {
            *language = (RtLanguage)i;
            return true;
        }
    }
    return false;
}

/* Copy a text into a field; false when it is empty or does not fit. */
static bool fill(char *field, size_t cap, const char *text)
{
    const int length = snprintf(field, cap, "%s", text);

    return (length > 0) && ((size_t)length < cap);
}

/* "NAME | ADDRESS | MODEL | LANGUAGE" */
static bool take_host(AppSettings *settings, char *value)
{
    char *parts[4];
    char *rest = value;

    if (settings->host_count >= SETTINGS_HOSTS_MAX)
    {
        return false;
    }
    for (int i = 0; i < 4; i++)
    {
        char *bar = strchr(rest, '|');

        if ((bar == NULL) != (i == 3))
        {
            return false;
        }
        if (bar != NULL)
        {
            *bar = '\0';
        }
        parts[i] = trim(rest);
        rest = (bar != NULL) ? (bar + 1) : rest;
    }
    SettingsHost *host = &settings->hosts[settings->host_count];

    if (!fill(host->name, sizeof host->name, parts[0]) ||
        !fill(host->address, sizeof host->address, parts[1]) || !model_of(parts[2], &host->model) ||
        !language_of(parts[3], &host->language))
    {
        return false;
    }
    settings->host_count++;
    return true;
}

/* One line "name = value". Returns false when it can not be read. */
static bool take_line(AppSettings *settings, const char *name, char *value)
{
    if (strcmp(name, "model") == 0)
    {
        return model_of(value, &settings->model);
    }
    if (strcmp(name, "host") == 0)
    {
        return take_host(settings, value);
    }
    if (strcmp(name, "last") == 0)
    {
        const int length = snprintf(settings->last, sizeof settings->last, "%s", value);

        return (length >= 0) && ((size_t)length < sizeof settings->last);
    }
    if (strcmp(name, "language") == 0)
    {
        return language_of(value, &settings->language);
    }
    const int slot = (strncmp(name, "alt.", 4u) == 0) ? slot_of_name(&name[4]) : -1;
    const int key = key_of(value);

    if ((slot < 0) || ((key < 0) && (key != SETTINGS_ALT_NONE)))
    {
        return false;
    }
    settings->alt[slot] = key;
    return true;
}

int settings_load(AppSettings *settings, const char *path, char *error, size_t cap)
{
    char line[LINE_MAX_BYTES];
    int result = 0;
    int number = 0;

    if ((settings == NULL) || (path == NULL))
    {
        return -1;
    }
    FILE *file = fopen(path, "r");

    if (file == NULL)
    {
        return 0; /* no file yet: the settings stay as they are */
    }
    while (fgets(line, sizeof line, file) != NULL)
    {
        char *equals = strchr(line, '=');
        char *text = trim(line);

        number++;
        if ((text[0] == '#') || (text[0] == '\0'))
        {
            continue;
        }
        if (equals != NULL)
        {
            *equals = '\0';
        }
        if ((equals == NULL) || !take_line(settings, trim(text), trim(equals + 1)))
        {
            if ((result == 0) && (error != NULL) && (cap > 0u))
            {
                (void)snprintf(error, cap, "%s line %d can not be read", path, number);
            }
            result = -1;
        }
    }
    (void)fclose(file); /* read only: nothing is lost if this fails */
    return result;
}

/* Make every folder on the way to a file; those that are there already are left. */
static int make_folder_of(const char *path)
{
    char folder[LINE_MAX_BYTES * 2];
    const size_t length = strlen(path);

    if (length >= sizeof folder)
    {
        return -1;
    }
    memcpy(folder, path, length + 1u);
    for (char *slash = strchr(&folder[1], '/'); slash != NULL; slash = strchr(slash + 1, '/'))
    {
        *slash = '\0';
        if ((mkdir(folder, 0755) != 0) && (errno != EEXIST))
        {
            return -1;
        }
        *slash = '/';
    }
    return 0;
}

int settings_save(const AppSettings *settings, const char *path)
{
    if ((settings == NULL) || (path == NULL) || (make_folder_of(path) != 0))
    {
        return -1;
    }
    FILE *file = fopen(path, "w");

    if (file == NULL)
    {
        return -1;
    }
    (void)fprintf(file, "# Settings of the terminal; written by its F12 menu.\n");
    (void)fprintf(file, "model = %s\n", (settings->model == RT_MODEL_VT100) ? "vt100" : "tdv2200");
    (void)fprintf(file, "language = %s\n", rt_keys_language_code(settings->language));
    if (settings->last[0] != '\0')
    {
        (void)fprintf(file, "last = %s\n", settings->last);
    }
    for (int i = 0; (i < settings->host_count) && (i < SETTINGS_HOSTS_MAX); i++)
    {
        const SettingsHost *host = &settings->hosts[i];

        (void)fprintf(file, "host = %s | %s | %s | %s\n", host->name, host->address,
                      (host->model == RT_MODEL_VT100) ? "vt100" : "tdv2200",
                      rt_keys_language_code(host->language));
    }
    for (int i = 0; i < SETTINGS_ALT_SLOTS; i++)
    {
        const RtKeyInfo *info = rt_keys_info(settings->alt[i]);

        if (settings->alt[i] == SETTINGS_ALT_NONE)
        {
            (void)fprintf(file, "alt.%s = none\n", k_slots[i].name);
        }
        else if (info != NULL)
        {
            (void)fprintf(file, "alt.%s = %s\n", k_slots[i].name, info->grid);
        }
        else
        {
            /* the library's key: not written */
        }
    }
    return (fclose(file) == 0) ? 0 : -1;
}

int settings_path(const char *program, char *path, size_t cap)
{
    const char *config = getenv("XDG_CONFIG_HOME");
    const char *home = getenv("HOME");
    int length = -1;

    if ((program == NULL) || (path == NULL) || (cap == 0u))
    {
        return -1;
    }
    if ((config != NULL) && (config[0] != '\0'))
    {
        length = snprintf(path, cap, "%s/%s/%s.ini", config, program, program);
    }
    else if ((home != NULL) && (home[0] != '\0'))
    {
        length = snprintf(path, cap, "%s/.config/%s/%s.ini", home, program, program);
    }
    else
    {
        return -1;
    }
    return ((length > 0) && ((size_t)length < cap)) ? 0 : -1;
}
