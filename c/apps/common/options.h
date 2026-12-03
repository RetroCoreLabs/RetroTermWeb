/*
 * options.h - the command line of rt_shell and rt_sdl, the same for both.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 *   PROGRAM [-m tdv2200|vt100] [-l LANGUAGE] [ADDRESS] [--telnet|--ssh|--serial]
 *   PROGRAM --help | --version
 *
 * ADDRESS is any form that rt_conn_parse reads (telnet://host:port, host:port,
 * serial:/dev/ttyS0,9600,8N1, ssh://user@host). --telnet, --ssh and --serial give the kind of an
 * address that does not name one; telnet without them. LANGUAGE is one of the codes of
 * rt_keys_language_code (no dk sv de us fr sds fao en ch fi is); us without -l.
 */
#ifndef OPTIONS_H
#define OPTIONS_H

#include <stdbool.h>
#include <stddef.h>

#include "retroterm/rt_keys.h"
#include "rtnet/rt_conn.h"

/** What the command line asked for. */
typedef struct
{
    RtModel model;         /**< RT_MODEL_TDV2200 without -m */
    RtLanguage language;   /**< keyboard layout and national characters */
    bool has_address;      /**< false: the program asks for one */
    RtConnAddress address; /**< valid when has_address */
    bool help;             /**< --help: print the usage and end */
    bool version;          /**< --version: print the version and end */
} AppOptions;

/**
 * @brief Read the command line.
 * @param argc    As main gets it.
 * @param argv    As main gets it.
 * @param options Set; the defaults where the line says nothing.
 * @param error   Gets a line of text for the user when -1 is returned; may be NULL.
 * @param cap     Room in error.
 * @return 0, or -1 for a line that can not be read or a NULL pointer.
 */
int options_parse(int argc, char *const argv[], AppOptions *options, char *error, size_t cap);

/**
 * @brief The words after the program name in a usage line.
 * @return Constant text.
 */
const char *options_usage(void);

/**
 * @brief The terminal type that a model is called on the line, as the C# emulator names it.
 * @param model The model.
 * @return "TDV2200" or "VT100".
 */
const char *options_terminal_type(RtModel model);

#endif
