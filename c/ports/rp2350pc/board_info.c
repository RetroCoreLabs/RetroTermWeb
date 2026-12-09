/*
 * board_info.c - the hardware of the RP2350pc as lines (board_info.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Every line says where its value comes from: read from the chip now, measured at start, or
 * set in this program (the board header, the linker script).
 */
#include "board_info.h"

#include <stdint.h>
#include <stdio.h>

#include "board_psram.h"
#include "build_id.h"
#include "debug_log.h"
#include "fault.h"
#include "hardware/clocks.h"
#include "hardware/regs/addressmap.h"
#include "hardware/structs/sysinfo.h"
#include "pico/platform.h"
#include "pico/unique_id.h"

/* Add one line, and log it, while there is room. */
static void add(char lines[BOARD_INFO_LINES][BOARD_INFO_LEN + 1], int *count, const char *name,
                const char *value)
{
    if (*count >= BOARD_INFO_LINES)
    {
        return;
    }
    /* The name takes 11 columns; a longer value is cut at the line's end. */
    (void)snprintf(lines[*count], BOARD_INFO_LEN + 1, "%-10.10s %.*s", name, BOARD_INFO_LEN - 11,
                   value);
    LOG(LOG_CAT_MAIN, LOG_INFO, "hw: %s", lines[*count]);
    (*count)++;
}

int board_info(char lines[BOARD_INFO_LINES][BOARD_INFO_LEN + 1])
{
    char value[BOARD_INFO_LEN + 1];
    int count = 0;
    const uint32_t chip_id = sysinfo_hw->chip_id;
    const bool qfn60 = (sysinfo_hw->package_sel & SYSINFO_PACKAGE_SEL_BITS) != 0u;
    const BoardPsram *const psram = board_psram();

    /* SYSINFO CHIP_ID and PACKAGE_SEL (0 = QFN80, the RP2350B; 1 = QFN60, the RP2350A),
       hardware/regs/sysinfo.h; the version from pico-sdk rp2350_chip_version. */
    (void)snprintf(value, sizeof value, "%s (%s), chip id %08lx, version %u",
                   qfn60 ? "RP2350A" : "RP2350B", qfn60 ? "QFN60" : "QFN80",
                   (unsigned long)chip_id, (unsigned)rp2350_chip_version());
    add(lines, &count, "Chip", value);
    (void)snprintf(value, sizeof value, "2 x Arm Cortex-M33, clk_sys %lu kHz (read now)",
                   (unsigned long)(clock_get_hz(clk_sys) / 1000u));
    add(lines, &count, "CPU", value);
    add(lines, &count, "SRAM", "520 KB on the chip (RP2350 datasheet)");
    (void)snprintf(value, sizeof value, "%lu MB (board header, not measured)",
                   (unsigned long)(PICO_FLASH_SIZE_BYTES / (1024u * 1024u)));
    add(lines, &count, "Flash", value);
    if (psram->bytes > 0u)
    {
        (void)snprintf(value, sizeof value, "%lu KB, %lu bad bytes (all tested at start)",
                       (unsigned long)(psram->bytes / 1024u), (unsigned long)psram->bad_bytes);
        add(lines, &count, "PSRAM", value);
        (void)snprintf(value, sizeof value, "write %lu KB/s, read %lu KB/s, no cache, clk / %lu",
                       (unsigned long)psram->write_kb_s, (unsigned long)psram->read_kb_s,
                       (unsigned long)psram->clock_div);
        add(lines, &count, "", value);
    }
    else
    {
        add(lines, &count, "PSRAM", "none found (chip select GPIO8)");
    }
    /* fault.c fault_guard_stack, hdmi.c s_core1_stack */
    (void)snprintf(value, sizeof value, "core 0 to %08lx (MSPLIM), core 1 2 KB of its own",
                   (unsigned long)SRAM_SCRATCH_X_BASE);
    add(lines, &count, "Stacks", value);
    (void)snprintf(value, sizeof value, "%u in a row after a fault or the watchdog",
                   fault_restarts());
    add(lines, &count, "Restarts", value);
    pico_get_unique_board_id_string(value, sizeof value);
    add(lines, &count, "Board id", value);
    add(lines, &count, "Build", g_rp2350pc_build_id);
    return count;
}
