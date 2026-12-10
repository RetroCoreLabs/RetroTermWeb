/*
 * usb_storage.h - a USB stick on the RP2350pc's USB-A sockets, as files: FatFs over TinyUSB's
 * mass storage host driver. Debug build only (CMake option RP2350PC_DEBUG, debug_log.h); it uses
 * the USB host started by usb_keyboard_start. The stick instead of the SD card: Ronny, 7 December
 * 2026, "use usb stick preferable instead of sdcard as this pi pc has usb".
 *
 * Every call here runs USB until the stick answers (TinyUSB's tuh_task), so it is made from the
 * main loop only, never from a USB callback. One file is open at a time.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#ifndef USB_STORAGE_H
#define USB_STORAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/**
 * @brief The card's file system for the Hardware page: "FAT32, 12 files, 3 MB used of 7948 MB",
 *        or that it is not FAT.
 * @param out Gets the text; "" when no card is in.
 * @param cap Size of out.
 * @return 0, or -1 when no card is in.
 */
int usb_storage_sd_text(char *out, size_t cap);

/**
 * @brief Log the files in the root folder of the drive in use (stick first, else card).
 * @return Entries, or -1 when no drive is mounted.
 */
int usb_storage_list(void);

/** Gets a file's bytes, part by part (usb_storage_read_all). */
typedef void (*UsbStorageChunk)(void *context, const uint8_t *data, size_t length);

/**
 * @brief Read a whole file of the drive in use and give it to chunk, 512 bytes at a time.
 * @param name    8.3 name in the root folder.
 * @param chunk   Gets each part.
 * @param context Given to chunk.
 * @return Bytes read, or -1 (no drive, no such file).
 */
int usb_storage_read_all(const char *name, UsbStorageChunk chunk, void *context);

/**
 * @brief Read part of a file of the drive in use.
 * @param name   8.3 name in the root folder.
 * @param offset Byte to start at.
 * @param out    Gets the bytes.
 * @param cap    Bytes at most.
 * @return Bytes read (0 at the end), or -1 (no drive, no such file, busy).
 */
long usb_storage_read_at(const char *name, uint32_t offset, uint8_t *out, size_t cap);

/**
 * @brief Make a file (an old one of that name is replaced) and open it for usb_storage_write;
 *        usb_storage_close ends it.
 * @param name 8.3 name in the root folder.
 * @return 0, or -1.
 */
int usb_storage_create(const char *name);

/**
 * @brief Log a file of the drive in use, line by line (other bytes as '?').
 * @param name 8.3 name in the root folder.
 * @param most Bytes at most.
 * @return 0, or -1 (no drive, no such file).
 */
int usb_storage_cat(const char *name, size_t most);

/**
 * @brief Delete a file of the drive in use; the log says how it went.
 * @param name 8.3 name in the root folder.
 * @return 0, or -1.
 */
int usb_storage_remove(const char *name);

/**
 * @brief Add a line to TEST.TXT on the drive in use, read it back and compare; the log says
 *        how it went.
 * @return 0 when the same came back, -1 otherwise.
 */
int usb_storage_test(void);

/**
 * @brief The result of the last format since start, for the Hardware page.
 * @return "" when none was tried.
 */
const char *usb_storage_format_text(void);

/** Called while the card is formatted: blocks written so far and about how many in all. */
typedef void (*UsbStorageProgress)(uint32_t done, uint32_t total);

/**
 * @brief Wipe the microSD card and make it FAT32 (a partition table, two FATs, 32 KB clusters).
 *        Blocks until done: tens of seconds on a large card (one block per write).
 * @param progress Called every 64 blocks written; NULL for none.
 * @return 0, or -1 (no card, a file open, or FatFs failed: the log says which).
 */
int usb_storage_sd_format(UsbStorageProgress progress);

/** @brief Mount a stick or a card that came; call from the main loop. */
void usb_storage_poll(void);

/**
 * @brief Where files go now, for the log: "stick", "card" or "none".
 * @return The name.
 */
const char *usb_storage_drive_name(void);

/**
 * @brief Is a stick or a card mounted and working (files go to the stick first)?
 * @return true when files can be written.
 */
bool usb_storage_is_ready(void);

/**
 * @brief Add bytes at the end of a file, made when it is not there; closed again after, so a
 *        crash loses nothing that was written.
 * @param name   An 8.3 name in the stick's top folder, e.g. "LOG.TXT".
 * @param data   The bytes.
 * @param length How many.
 * @return 0, or -1 (no stick, or the stick failed).
 */
int usb_storage_append(const char *name, const void *data, size_t length);

/**
 * @brief Make and open the first file STEMnnnn.EXT that is not there yet (nnnn 0001 to 9999).
 * @param stem At most 4 characters, e.g. "SHOT".
 * @param ext  At most 3 characters, e.g. "BMP".
 * @param name Set to the name made.
 * @param cap  Bytes of name; 13 or more.
 * @return 0, or -1 (no stick, a file already open, all numbers used, or the stick failed).
 */
int usb_storage_create_numbered(const char *stem, const char *ext, char *name, size_t cap);

/**
 * @brief Write bytes to the file of usb_storage_create_numbered.
 * @param data   The bytes.
 * @param length How many.
 * @return 0, or -1.
 */
int usb_storage_write(const void *data, size_t length);

/**
 * @brief Close the file of usb_storage_create_numbered.
 * @return 0, or -1.
 */
int usb_storage_close(void);

#endif
