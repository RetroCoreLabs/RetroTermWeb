/*
 * flash_store.c - text kept in the last 12 KB of the flash (flash_store.h).
 *
 * Layout: a 16-byte header (marker "RTST", length of the text, FNV-1a check sum of the text,
 * a zero word) and then the text. Three 4 KB sectors (FLASH_SECTOR_SIZE, hardware/flash.h)
 * because the settings text can be up to SETTINGS_TEXT_MAX = 8192 bytes (settings.h).
 *
 * Reading is through the flash's memory window (XIP_BASE + offset). Writing erases the three
 * sectors and writes whole 256-byte pages (FLASH_PAGE_SIZE) from a RAM copy, inside
 * flash_safe_execute (pico/flash.h): interrupts off here and core 1 held in RAM, as no code may
 * run from the flash while it is erased. Core 1 takes part through flash_safe_execute_core_init,
 * called in hdmi.c's video_core1.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "flash_store.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "hardware/flash.h"
#include "pico/flash.h"

#define STORE_MAGIC   0x54535452u /* "RTST" */
#define STORE_BYTES   (3u * FLASH_SECTOR_SIZE)
#define STORE_OFFSET  (PICO_FLASH_SIZE_BYTES - STORE_BYTES) /* from the start of the flash */
#define HEADER_BYTES  16u
#define SAFE_WAIT_MS  1000u /* longest wait for core 1 to step off the flash */

_Static_assert(FLASH_STORE_TEXT_MAX == (STORE_BYTES - HEADER_BYTES), "flash_store.h size");

typedef struct
{
    uint32_t magic;
    uint32_t length;
    uint32_t check;
    uint32_t zero;
} StoreHeader;

_Static_assert(sizeof(StoreHeader) == HEADER_BYTES, "header layout");

/* The end of the program in the flash, from the pico-sdk's linker script. */
extern char __flash_binary_end;

/* The image written: header and text, padded to whole pages. */
static uint8_t s_image[STORE_BYTES];

static const uint8_t *stored(void)
{
    return (const uint8_t *)(XIP_BASE + STORE_OFFSET);
}

/* FNV-1a, 32 bits: enough to see a torn or never-written area. */
static uint32_t check_of(const uint8_t *data, size_t length)
{
    uint32_t hash = 2166136261u;

    for (size_t i = 0u; i < length; i++)
    {
        hash = (hash ^ data[i]) * 16777619u;
    }
    return hash;
}

/* The header in the flash, or false when the area holds nothing valid. */
static bool read_header(StoreHeader *header)
{
    memcpy(header, stored(), sizeof *header);
    return (header->magic == STORE_MAGIC) && (header->length <= FLASH_STORE_TEXT_MAX) &&
           (header->zero == 0u) &&
           (header->check == check_of(&stored()[HEADER_BYTES], header->length));
}

int flash_store_load(char *text, size_t cap)
{
    StoreHeader header;

    if ((text == NULL) || (cap == 0u))
    {
        return -1;
    }
    text[0] = '\0';
    if (!read_header(&header))
    {
        return 0;
    }
    if (header.length >= cap)
    {
        return -1;
    }
    memcpy(text, &stored()[HEADER_BYTES], header.length);
    text[header.length] = '\0';
    return (int)header.length;
}

/* Runs inside flash_safe_execute: erase the area, write the pages of s_image in use. */
static void write_area(void *param)
{
    const size_t bytes = *(const size_t *)param;

    flash_range_erase(STORE_OFFSET, STORE_BYTES);
    flash_range_program(STORE_OFFSET, s_image, bytes);
}

int flash_store_save(const char *text, size_t length)
{
    StoreHeader header;

    if ((text == NULL) || (length > FLASH_STORE_TEXT_MAX))
    {
        return -1;
    }
    if ((uintptr_t)&__flash_binary_end > (XIP_BASE + STORE_OFFSET))
    {
        return -1; /* the program has grown into the area: writing would destroy it */
    }
    if (read_header(&header) && (header.length == length) &&
        (memcmp(&stored()[HEADER_BYTES], text, length) == 0))
    {
        return 0; /* already kept: no erase, the flash wears with each one */
    }
    header = (StoreHeader){.magic = STORE_MAGIC,
                           .length = (uint32_t)length,
                           .check = check_of((const uint8_t *)text, length),
                           .zero = 0u};
    memset(s_image, 0xFF, sizeof s_image); /* erased flash reads 0xFF */
    memcpy(s_image, &header, sizeof header);
    memcpy(&s_image[HEADER_BYTES], text, length);
    size_t bytes = HEADER_BYTES + length;

    bytes = ((bytes + FLASH_PAGE_SIZE - 1u) / FLASH_PAGE_SIZE) * FLASH_PAGE_SIZE;
    if (flash_safe_execute(write_area, &bytes, SAFE_WAIT_MS) != PICO_OK)
    {
        return -1;
    }
    return (read_header(&header) && (header.length == length)) ? 0 : -1;
}
