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
#ifdef _WIN32
#include <direct.h> /* _mkdir */
#endif

#define LINE_MAX_BYTES 256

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
    rt_keymap_defaults(&settings->keys);
    rt_colours_defaults(&settings->colours);
    (void)snprintf(settings->font, sizeof settings->font, "rom");
}

void settings_next_font(char *font, size_t cap)
{
    if ((font != NULL) && (cap > 0u))
    {
        (void)snprintf(font, cap, "%s", (strcmp(font, "rom") == 0) ? "truetype" : "rom");
    }
}

void settings_keep(const AppSettings *in_use, AppSettings *saved)
{
    if ((in_use == NULL) || (saved == NULL))
    {
        return;
    }
    const RtModel model = saved->model;
    const RtLanguage language = saved->language;
    char font[sizeof saved->font];

    /* The font of --font is for this run only, as -m and -l: the menu sets the file's itself. */
    memcpy(font, saved->font, sizeof font);
    *saved = *in_use;
    saved->model = model;
    saved->language = language;
    memcpy(saved->font, font, sizeof font);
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
    if (strcmp(name, "font") == 0)
    {
        return fill(settings->font, sizeof settings->font, value);
    }
    if (strcmp(name, "colours") == 0)
    {
        return rt_colours_take(&settings->colours, value) == 0;
    }
    if (strcmp(name, "language") == 0)
    {
        return language_of(value, &settings->language);
    }
    return rt_keymap_take(&settings->keys, name, value) == 0; /* alt.H = G53 */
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

/* One folder; Windows has _mkdir without the mode of POSIX mkdir. */
static int make_folder(const char *folder)
{
#ifdef _WIN32
    return _mkdir(folder);
#else
    return mkdir(folder, 0755);
#endif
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
        if ((make_folder(folder) != 0) && (errno != EEXIST))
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
    char colours[40];

    (void)fprintf(file, "font = %s\n", settings->font);

    if (rt_colours_text(&settings->colours, colours, sizeof colours) > 0u)
    {
        (void)fprintf(file, "colours = %s\n", colours);
    }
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
    for (int i = 0; i < RT_KEYMAP_SLOTS; i++)
    {
        char line[64];

        if (rt_keymap_line(&settings->keys, i, line, sizeof line) > 0u)
        {
            (void)fprintf(file, "%s\n", line);
        }
    }
    return (fclose(file) == 0) ? 0 : -1;
}

int settings_path(const char *program, char *path, size_t cap)
{
    const char *config = getenv("XDG_CONFIG_HOME");
    const char *home = getenv("HOME");
    const char *appdata = getenv("APPDATA"); /* Windows: the roaming settings folder */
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
    else if ((appdata != NULL) && (appdata[0] != '\0'))
    {
        /* Windows takes / in a path as well as \. */
        length = snprintf(path, cap, "%s/%s/%s.ini", appdata, program, program);
    }
    else
    {
        return -1;
    }
    return ((length > 0) && ((size_t)length < cap)) ? 0 : -1;
}
