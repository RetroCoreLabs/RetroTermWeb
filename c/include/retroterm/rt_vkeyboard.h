/*
 * rt_vkeyboard.h - the TDV 2200 keyboard on the screen, as data that a host draws.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * No drawing, no operating system, no memory allocation. One RtVKeyboard is not safe for use from
 * two threads at once. Positions and sizes are those of VirtualKeyboard.ts: a standard key is
 * 60 by 60 units; x grows to the right, y downwards.
 */
#ifndef RT_VKEYBOARD_H
#define RT_VKEYBOARD_H

#include "retroterm/rt_keys.h"

/** Drawings used instead of a label. */
typedef enum
{
    RT_GLYPH_NONE, /**< draw the labels */
    RT_GLYPH_UP,
    RT_GLYPH_DOWN,
    RT_GLYPH_LEFT,
    RT_GLYPH_RIGHT,
    RT_GLYPH_DOUBLE_LEFT,
    RT_GLYPH_DOUBLE_RIGHT,
    RT_GLYPH_TAB_LEFT,
    RT_GLYPH_TAB_RIGHT,
    RT_GLYPH_RETURN,
    RT_GLYPH_NEW_PARAGRAPH
} RtKeyGlyph;

/** Place of a key on the screen keyboard. */
typedef struct
{
    int key; /**< number for the rt_keys_ functions */
    int x;
    int y;
    int width;
    int height;
    RtKeyGlyph glyph;
    bool compact; /**< the key is also on the compact keyboard */
} RtVKey;

/** State of a screen keyboard. Set it to zero, then set language. */
typedef struct
{
    RtLanguage language;
    bool shift; /**< held until the next key */
    bool ctrl;  /**< held until the next key */
    bool caps;
    bool lock;
} RtVKeyboard;

/** @brief Number of keys on the screen keyboard. @return Keys; they are numbered from 0. */
int rt_vkeyboard_count(void);

/**
 * @brief Get a key of the screen keyboard.
 * @param index Key from 0.
 * @param vkey  Filled in.
 * @return 1, or RT_KEYS_E_ARGUMENT.
 */
int rt_vkeyboard_key(int index, RtVKey *vkey);

/**
 * @brief Size of the drawing, with a border of 10 at the right and at the bottom.
 * @param compact Compact keyboard.
 * @param width   Set.
 * @param height  Set.
 */
void rt_vkeyboard_size(bool compact, int *width, int *height);

/**
 * @brief Find the key at a point.
 * @param x       Units from the left.
 * @param y       Units from the top.
 * @param compact Compact keyboard.
 * @return The index of the key, or RT_KEYS_E_UNKNOWN between the keys.
 */
int rt_vkeyboard_at(int x, int y, bool compact);

/**
 * @brief Press a key. SHIFT and CTRL stay on until the next other key; CAPS and LOCK until they
 *        are pressed again. These, and LOCAL, give RT_KEYS_E_LOCAL; see rt_keys_local.
 * @param keyboard State, changed.
 * @param index    Key from 0.
 * @param mods     RT_MOD_ bits held on the host's keyboard, added to the state.
 * @param modes    Modes; the language of the keyboard is used, not the one in modes.
 * @param out      Buffer.
 * @param cap      Its size; RT_KEYS_MAX is always enough.
 * @return Number of bytes, or an RT_KEYS_E_ value. For RT_KEYS_E_PUSH and RT_KEYS_E_LOCAL the
 *         modifiers are those of rt_vkeyboard_mods before the press.
 */
int rt_vkeyboard_press(RtVKeyboard *keyboard, int index, unsigned mods, const RtKeyModes *modes,
                       uint8_t *out, size_t cap);

/**
 * @brief The RT_MOD_ bits of a keyboard, for rt_keys_push_number and for keys of the host.
 * @param keyboard State.
 * @return Bits.
 */
unsigned rt_vkeyboard_mods(const RtVKeyboard *keyboard);

/**
 * @brief Tell if a key has a lamp.
 * @param index Key from 0.
 * @return true for CAPS and LOCK.
 */
bool rt_vkeyboard_has_lamp(int index);

/**
 * @brief Tell if a key is to be drawn as held down or, for CAPS and LOCK, with its lamp lit.
 * @param keyboard State.
 * @param index    Key from 0.
 * @return true for SHIFT, CTRL, CAPS and LOCK while they are on.
 */
bool rt_vkeyboard_is_on(const RtVKeyboard *keyboard, int index);

#endif
