/*
 * rt_keymap.h - the keys of the PC and the TDV 2200 keys they send, as a program shows and
 * changes them: the ALT keys that can be given another TDV key, and the text of a key list.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * No operating system, no files. A program keeps an RtKeymap where it likes and writes each
 * changed ALT key as one line of text, which rt_keymap_take reads back:
 *
 *   alt.H = G53     ALT and H sends key G53 (HJELP). The value may be a key number or any
 *                   name rt_keys_find_name knows; rt_keymap_line writes the number, which can
 *                   not be read two ways.
 *   alt.Q = none    ALT and Q sends no TDV key.
 *
 * A slot not written has the key of the library's table (rt_keys_find_alt). Only ALT without
 * SHIFT can be changed: ALT and SHIFT keep the meaning of the library (Alt+Shift+F1 to F8 are
 * PUSH keys 9 to 16), and so do the keys without a slot (1 to 8 and F1 to F8: PUSH keys).
 *
 * A NULL pointer never crashes a function here: the RtKeymap functions then use the library's
 * table, and the text functions give the empty text.
 */
#ifndef RT_KEYMAP_H
#define RT_KEYMAP_H

#include <stdbool.h>
#include <stddef.h>

#include "retroterm/rt_keys.h"

#define RT_KEYMAP_SLOTS   24   /**< keys of the PC that can be given another TDV key with ALT */
#define RT_KEYMAP_DEFAULT (-2) /**< the slot has the key of the library's table */
#define RT_KEYMAP_NONE    (-1) /**< the slot sends no TDV key */

/** One key of the PC that ALT can be held with. */
typedef struct
{
    int host;         /**< RT_HOST_ code, or the upper case ASCII code of a letter */
    const char *name; /**< as in the text form and a menu: "H", "Backspace", "PageUp" */
} RtKeymapSlot;

/** The ALT keys as a user has set them. */
typedef struct
{
    int alt[RT_KEYMAP_SLOTS]; /**< by slot: RT_KEYMAP_DEFAULT, RT_KEYMAP_NONE or a key */
} RtKeymap;

/**
 * @brief Give every slot the key of the library's table.
 * @param map The keymap; nothing for NULL.
 */
void rt_keymap_defaults(RtKeymap *map);

/**
 * @brief The keys of the PC that ALT can be held with, in the order of a menu.
 * @param count Set to their number, RT_KEYMAP_SLOTS; may be NULL.
 * @return The slots; constant.
 */
const RtKeymapSlot *rt_keymap_slots(int *count);

/**
 * @brief The TDV key that ALT and a key of the PC sends.
 * @param map   The keymap; NULL for the library's table.
 * @param host  RT_HOST_ code, or the upper case ASCII code of a letter or digit.
 * @param shift SHIFT is held too.
 * @return The key, or RT_KEYMAP_NONE.
 */
int rt_keymap_alt(const RtKeymap *map, int host, bool shift);

/**
 * @brief Read one setting of the text form.
 * @param map   The keymap; changed only when 0 is returned.
 * @param name  The name, for example "alt.H"; upper and lower case are the same.
 * @param value The value: a key number, a key name, or "none".
 * @return 0; RT_KEYS_E_UNKNOWN when name is not an ALT setting, so that the caller may read it
 *         as one of its own; RT_KEYS_E_ARGUMENT for a value that is no key, or a NULL pointer.
 */
int rt_keymap_take(RtKeymap *map, const char *name, const char *value);

/**
 * @brief Write one slot in the text form, "alt.H = G53" or "alt.Q = none", without a line end.
 * @param map  The keymap.
 * @param slot Slot from 0 to RT_KEYMAP_SLOTS - 1.
 * @param out  Gets the text, always ended with NUL; empty for a slot with the library's key.
 * @param cap  Room in out; 32 is always enough.
 * @return Length of the text; 0 for a slot that is not written, or for a bad argument.
 */
size_t rt_keymap_line(const RtKeymap *map, int slot, char *out, size_t cap);

/**
 * @brief The keys of the PC that send a TDV key, for a key list: plain keys by
 *        rt_keys_find_host, then the ALT keys of the map, then the PUSH keys of the library.
 *        For example "End Alt+S" for SLUTT, "Alt+1 Alt+F1" for P1.
 * @param map The keymap; NULL for the library's table.
 * @param key TDV key from 0 to rt_keys_count() - 1.
 * @param out Gets the names separated by blanks, always ended with NUL; empty when none.
 * @param cap Room in out.
 * @return Length of the text.
 */
size_t rt_keymap_sent_by(const RtKeymap *map, int key, char *out, size_t cap);

/**
 * @brief A TDV key for a key list: its number and name, and the label of the key top in a
 *        language when that differs from the name. For example "G54  SLUTT", "B48  HOME (HJEM)".
 * @param key      TDV key.
 * @param language Keyboard language of the label.
 * @param out      Gets the text, UTF-8, always ended with NUL; "-" for a key that does not exist.
 * @param cap      Room in out.
 * @return Length of the text.
 */
size_t rt_keymap_title(int key, RtLanguage language, char *out, size_t cap);

#endif
