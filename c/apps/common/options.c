/*
 * options.c - the command line of rt_shell and rt_sdl.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "options.h"

#include <stdio.h>
#include <string.h>

static void set_error(char *error, size_t cap, const char *what, const char *word)
{
    if ((error != NULL) && (cap > 0u))
    {
        (void)snprintf(error, cap, "%s: %.80s", what, word);
    }
}

/* The language of a code; RT_LANG_COUNT when there is none. */
static RtLanguage language_of(const char *code)
{
    int language = 0;

    while ((language < (int)RT_LANG_COUNT) &&
           (strcmp(rt_keys_language_code((RtLanguage)language), code) != 0))
    {
        language++;
    }
    return (RtLanguage)language;
}

/* A flag that takes a value: -m and -l. Returns -1 on a bad value. */
static int take_value(AppOptions *options, const char *flag, const char *value, char *error,
                      size_t cap)
{
    if (strcmp(flag, "-m") == 0)
    {
        if ((strcmp(value, "tdv2200") != 0) && (strcmp(value, "vt100") != 0))
        {
            set_error(error, cap, "-m takes tdv2200 or vt100, not", value);
            return -1;
        }
        options->model = (strcmp(value, "vt100") == 0) ? RT_MODEL_VT100 : RT_MODEL_TDV2200;
        return 0;
    }
    options->language = language_of(value);
    if (options->language == RT_LANG_COUNT)
    {
        set_error(error, cap, "-l takes no dk sv de us fr sds fao en ch fi is, not", value);
        return -1;
    }
    return 0;
}

/* --telnet, --ssh, --serial; false for any other word. */
static bool kind_of(const char *word, RtConnKind *kind)
{
    static const struct
    {
        const char *flag;
        RtConnKind kind;
    } k_kinds[] = {
        {"--telnet", RT_CONN_TELNET}, {"--ssh", RT_CONN_SSH}, {"--serial", RT_CONN_SERIAL}};

    for (size_t i = 0u; i < (sizeof k_kinds / sizeof k_kinds[0]); i++)
    {
        if (strcmp(word, k_kinds[i].flag) == 0)
        {
            *kind = k_kinds[i].kind;
            return true;
        }
    }
    return false;
}

int options_parse(int argc, char *const argv[], AppOptions *options, char *error, size_t cap)
{
    const char *address = NULL;
    RtConnKind kind = RT_CONN_TELNET;

    if ((argv == NULL) || (options == NULL))
    {
        return -1;
    }
    memset(options, 0, sizeof *options);
    options->model = RT_MODEL_TDV2200;
    options->language = RT_LANG_USASCII;
    for (int i = 1; i < argc; i++)
    {
        const char *word = argv[i];

        if ((strcmp(word, "-m") == 0) || (strcmp(word, "-l") == 0))
        {
            if ((i + 1) >= argc)
            {
                set_error(error, cap, "a value is missing after", word);
                return -1;
            }
            if (take_value(options, word, argv[i + 1], error, cap) != 0)
            {
                return -1;
            }
            i++;
        }
        else if ((strcmp(word, "--help") == 0) || (strcmp(word, "-h") == 0))
        {
            options->help = true;
        }
        else if (strcmp(word, "--version") == 0)
        {
            options->version = true;
        }
        else if (kind_of(word, &kind))
        {
            /* the kind is used below, when the address is read */
        }
        else if ((word[0] == '-') || (address != NULL))
        {
            set_error(error, cap, (word[0] == '-') ? "unknown option" : "a second address", word);
            return -1;
        }
        else
        {
            address = word;
        }
    }
    if (address == NULL)
    {
        return 0;
    }
    if (rt_conn_parse(address, kind, &options->address) != 0)
    {
        set_error(error, cap, "the address can not be read", address);
        return -1;
    }
    options->has_address = true;
    return 0;
}

const char *options_usage(void)
{
    return "[-m tdv2200|vt100] [-l LANGUAGE] [ADDRESS] [--telnet|--ssh|--serial]";
}

const char *options_terminal_type(RtModel model)
{
    return (model == RT_MODEL_VT100) ? "VT100" : "TDV2200";
}
