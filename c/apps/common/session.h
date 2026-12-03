/*
 * session.h - a terminal connected to a host: what both programs do, without the window.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Bytes from the host go into the terminal; keys and typed characters go out as the terminal's
 * keyboard sends them; the terminal's own answers go back to the host. Of the things a TDV does
 * itself when a key is pressed (RtKeyLocal), CLEAR and BREAK are carried out here; SHIFT, CTRL,
 * CAPS and LOCK are the window's business, and LOCAL, the printer and the menu are not done.
 *
 * One Session is used by one thread.
 */
#ifndef SESSION_H
#define SESSION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "options.h"
#include "retroterm/rt_term.h"
#include "rtnet/rt_conn.h"

/** A terminal and its connection. */
typedef struct
{
    RtTerm *term;
    RtConn *conn;
    RtModel model;
    RtLanguage language;
    uint32_t bells; /**< BEL received; the program rings and may set it back to 0 */
    bool lost;      /**< the connection is closed or failed; nothing more goes out */
} Session;

/**
 * @brief Make the terminal and connect it to the address of the options.
 * @param session Set.
 * @param options Model, language and address; has_address must be true.
 * @param error   Gets a line of text for the user when -1 is returned; may be NULL.
 * @param cap     Room in error.
 * @return 0 or -1.
 */
int session_open(Session *session, const AppOptions *options, char *error, size_t cap);

/**
 * @brief Take what has come from the host into the terminal. Never waits.
 * @param session The session.
 * @return 1 when bytes came, 0 when none came, -1 when the connection is lost.
 */
int session_pump(Session *session);

/**
 * @brief A key of the host computer was pressed.
 * @param session The session.
 * @param host    RT_HOST_ code, or the upper case ASCII code of a letter or digit.
 * @param mods    RT_MOD_ bits.
 * @return true when the key types a character: the program then sends that character with
 *         session_text. False when the key was dealt with here.
 */
bool session_key(Session *session, int host, unsigned mods);

/**
 * @brief A character was typed.
 * @param session   The session.
 * @param codepoint Unicode character.
 * @param mods      RT_MOD_CTRL makes a control code of a letter; other bits have no effect.
 */
void session_text(Session *session, uint32_t codepoint, unsigned mods);

/**
 * @brief A key of the TDV 2200 keyboard was pressed by its number, for a menu of keys or the
 *        keyboard drawn on the screen. On a VT100 nothing is sent.
 * @param session The session.
 * @param key     Key from 0 to rt_keys_count() - 1.
 * @param mods    RT_MOD_ bits, as pressed with it on the TDV keyboard.
 */
void session_press(Session *session, int key, unsigned mods);

/**
 * @brief Send the break of the BREAK key.
 * @param session The session.
 */
void session_break(Session *session);

/**
 * @brief Tell the host a new window size, where the connection can.
 * @param session The session.
 * @param cols    Columns.
 * @param rows    Rows.
 */
void session_resize(Session *session, int cols, int rows);

/**
 * @brief How the connection is doing.
 * @param session The session.
 * @param status  Set; all zero for a NULL session.
 */
void session_status(const Session *session, RtConnStatus *status);

/**
 * @brief Close the connection and free the terminal.
 * @param session The session, or NULL.
 */
void session_close(Session *session);

#endif
