/*
 * board_sd.c - the microSD socket of the RP2350pc asked who is in it (board_sd.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Wiring (c/docs/rp2350pc/hardware.md, KICAD): CLK GPIO10, CMD GPIO11, DAT0 GPIO24, DAT3/CS
 * GPIO9, SPI mode; the card-detect link R96 is not fitted, so a card is found only by asking.
 * GPIO9/10/11/24 are SPI1 CSn, SCLK, TX and RX (pico-sdk io_bank0.h FUNCSEL values); CS is
 * driven as a plain output, so it stays low over a whole command and its answer.
 *
 * The steps are those of the SD Physical Layer Simplified Specification for SPI mode, from
 * memory, not checked against the document (not downloaded): 74+ clocks with CS high, CMD0
 * (answer 01h), CMD8 with 1AAh (an SD 2.0 card echoes it), ACMD41 with HCS until the answer is
 * 00h, CMD58 for the OCR (bit 30 CCS: SDHC/SDXC), CMD9 for the CSD, CMD10 for the CID. Each
 * step that fails is named in BoardSd.failed, so the board's log shows where it stopped.
 */
#include "board_sd.h"

#include <stdio.h>
#include <string.h>

#include "hardware/gpio.h"
#include "hardware/spi.h"
#include "pico/time.h"

#define SD_CS   9u
#define SD_CLK  10u
#define SD_MOSI 11u
#define SD_MISO 24u

#define SLOW_HZ 400000u   /* a card starts at 400 kHz at most */
#define TRIES   8         /* bytes to wait for an answer (NCR is at most 8) */

static uint8_t xfer(uint8_t byte)
{
    uint8_t in = 0xFFu;

    (void)spi_write_read_blocking(spi1, &byte, &in, 1u);
    return in;
}

static void select_card(bool on)
{
    gpio_put(SD_CS, !on);
    (void)xfer(0xFFu); /* one more byte of clock between commands */
}

/* Send a command; return its first answer byte (R1), 0xFF when none came. CRC is only
   checked by the card for CMD0 and CMD8 in SPI mode; both have their right CRC here. */
static uint8_t command(uint8_t index, uint32_t arg)
{
    const uint8_t crc = (index == 0u) ? 0x95u : ((index == 8u) ? 0x87u : 0x01u);
    const uint8_t frame[6] = {(uint8_t)(0x40u | index), (uint8_t)(arg >> 24u),
                              (uint8_t)(arg >> 16u), (uint8_t)(arg >> 8u), (uint8_t)arg, crc};
    uint8_t r1 = 0xFFu;

    for (size_t i = 0u; i < sizeof frame; i++)
    {
        (void)xfer(frame[i]);
    }
    for (int i = 0; (i < TRIES) && ((r1 & 0x80u) != 0u); i++)
    {
        r1 = xfer(0xFFu);
    }
    return r1;
}

/* A data block after a command (CSD or CID): wait for the start token FEh, read 16 bytes and
   the 2 CRC bytes. */
static bool read_register(uint8_t index, uint8_t out[16])
{
    if (command(index, 0u) != 0x00u)
    {
        return false;
    }
    uint8_t token = 0xFFu;

    for (int i = 0; (i < 1000) && (token == 0xFFu); i++)
    {
        token = xfer(0xFFu);
    }
    if (token != 0xFEu)
    {
        return false;
    }
    for (int i = 0; i < 16; i++)
    {
        out[i] = xfer(0xFFu);
    }
    (void)xfer(0xFFu);
    (void)xfer(0xFFu);
    return true;
}

/* Bits hi..lo of a 128-bit register sent most significant byte first. */
static uint32_t bits(const uint8_t reg[16], int hi, int lo)
{
    uint32_t value = 0u;

    for (int bit = hi; bit >= lo; bit--)
    {
        const int byte = 15 - (bit / 8);

        value = (value << 1u) | ((uint32_t)(reg[byte] >> (bit % 8)) & 1u);
    }
    return value;
}

/* CSD version 2 (SDHC/SDXC): (C_SIZE + 1) x 512 KB. Version 1: (C_SIZE + 1) x
   2^(C_SIZE_MULT + 2) x 2^READ_BL_LEN. */
static uint64_t csd_bytes(const uint8_t csd[16])
{
    if (bits(csd, 127, 126) == 1u)
    {
        return ((uint64_t)bits(csd, 69, 48) + 1u) * 512u * 1024u;
    }
    const uint64_t blocks = ((uint64_t)bits(csd, 73, 62) + 1u) << (bits(csd, 49, 47) + 2u);

    return blocks << bits(csd, 83, 80);
}

static void read_cid(const uint8_t cid[16], BoardSd *sd)
{
    sd->maker = cid[0];
    sd->oem[0] = (char)cid[1];
    sd->oem[1] = (char)cid[2];
    sd->oem[2] = '\0';
    for (int i = 0; i < 5; i++)
    {
        const char c = (char)cid[3 + i];

        sd->name[i] = ((c >= ' ') && (c <= '~')) ? c : '?';
    }
    sd->name[5] = '\0';
    sd->revision = cid[8];
    sd->serial = ((uint32_t)cid[9] << 24u) | ((uint32_t)cid[10] << 16u) |
                 ((uint32_t)cid[11] << 8u) | cid[12];
    sd->year = (uint16_t)(2000u + (((uint32_t)(cid[13] & 0x0Fu) << 4u) | (cid[14] >> 4u)));
    sd->month = cid[14] & 0x0Fu;
}

static bool fail(BoardSd *sd, const char *step)
{
    (void)snprintf(sd->failed, sizeof sd->failed, "%s", step);
    return false;
}

/* Start the card: CMD8, then ACMD41 for up to a second, then CMD58. */
static bool start_card(BoardSd *sd)
{
    uint8_t r7[4] = {0};
    const bool v2 = command(8u, 0x1AAu) == 0x01u;

    for (int i = 0; v2 && (i < 4); i++)
    {
        r7[i] = xfer(0xFFu);
    }
    if (v2 && (r7[3] != 0xAAu))
    {
        return fail(sd, "CMD8 echo");
    }
    const absolute_time_t until = make_timeout_time_ms(1000u);
    uint8_t r1 = 0xFFu;

    while ((r1 != 0x00u) && !time_reached(until))
    {
        (void)command(55u, 0u);
        r1 = command(41u, v2 ? 0x40000000u : 0u);
    }
    if (r1 != 0x00u)
    {
        return fail(sd, "ACMD41");
    }
    if (v2 && (command(58u, 0u) == 0x00u))
    {
        uint8_t ocr[4];

        for (int i = 0; i < 4; i++)
        {
            ocr[i] = xfer(0xFFu);
        }
        sd->high_capacity = (ocr[0] & 0x40u) != 0u;
    }
    return true;
}

void board_sd_probe(BoardSd *out)
{
    BoardSd sd;
    uint8_t reg[16];

    memset(&sd, 0, sizeof sd);
    (void)spi_init(spi1, SLOW_HZ);
    gpio_set_function(SD_CLK, GPIO_FUNC_SPI);
    gpio_set_function(SD_MOSI, GPIO_FUNC_SPI);
    gpio_set_function(SD_MISO, GPIO_FUNC_SPI);
    gpio_pull_up(SD_MISO); /* no card: the line reads FFh, not noise */
    gpio_init(SD_CS);
    gpio_set_dir(SD_CS, GPIO_OUT);
    gpio_put(SD_CS, 1);
    for (int i = 0; i < 10; i++)
    {
        (void)xfer(0xFFu); /* 80 clocks with CS high */
    }
    select_card(true);
    sd.present = command(0u, 0u) == 0x01u;
    if (!sd.present)
    {
        (void)fail(&sd, "no answer to CMD0");
    }
    else if (start_card(&sd))
    {
        sd.ready = true;
        if (read_register(9u, reg))
        {
            sd.bytes = csd_bytes(reg);
        }
        else
        {
            (void)fail(&sd, "CMD9 (CSD)");
        }
        if (read_register(10u, reg))
        {
            read_cid(reg, &sd);
        }
        else
        {
            (void)fail(&sd, "CMD10 (CID)");
        }
    }
    select_card(false);
    spi_deinit(spi1);
    if (out != NULL)
    {
        *out = sd;
    }
}
