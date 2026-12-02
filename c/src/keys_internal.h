/*
 * keys_internal.h - tables and helpers shared by the keyboard files.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef KEYS_INTERNAL_H
#define KEYS_INTERNAL_H

#include "retroterm/rt_keys.h"

/** A key and its codes; NULL where it has none. */
typedef struct
{
    RtKeyInfo info;
    const char *ext_normal; /**< Extended Control Mode on */
    const char *ext_shift;
    const char *ext_ctrl;
    const char *simple;       /**< Extended Control Mode off */
    const char *pad_function; /**< numeric pad in Function mode */
    const char *text;         /**< character typed where the label is not that character */
} RtKeyDef;

/** A second name of a key. */
typedef struct
{
    const char *name;
    const char *grid;
} RtKeyAlias;

/** A label and the languages that use it, bit n for RtLanguage n. */
typedef struct
{
    const char *grid;
    uint16_t languages;
    RtKeyLabel label;
} RtLabelRow;

extern const RtKeyDef rt_key_defs[];
extern const size_t rt_key_def_count;
extern const RtKeyAlias rt_key_aliases[];
extern const size_t rt_key_alias_count;
extern const RtLabelRow rt_label_rows[];
extern const size_t rt_label_row_count;

/**
 * @brief Copy a code to the caller.
 * @param text Code, or NULL.
 * @param out  Buffer.
 * @param cap  Its size.
 * @return Number of bytes, RT_KEYS_E_NOTHING for NULL, or RT_KEYS_E_SPACE.
 */
int rt_keys_put(const char *text, uint8_t *out, size_t cap);

#endif
