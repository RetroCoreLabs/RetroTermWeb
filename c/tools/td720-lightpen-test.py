#!/usr/bin/env python3
# td720-lightpen-test.py - test the TDV 2200's TD720 light pen from the host side.
#
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 RetroTerm Contributors
#
# Run it in a TDV 2200 terminal with the graphics board, for example:
#   ndtermx --exec python3 c/tools/td720-lightpen-test.py
# It draws a frame and a cross on the board picture, arms the light pen and waits for one hit
# (in ndtermx: a mouse click on the screen), then prints the report: '@', X high, X low, Y high,
# Y low (each (v >> 5) + 20h and (v & 1Fh) + 20h, X first), and the end byte CR. The bytes are
# those of the TD720 board ROM 067141 as the C# RetroTerm ports them: US starts graphics, GS
# draws, ESC " 1 q selects the pen, ESC SUB waits for the hit (1EB1), CAN ends graphics.
# Keys: RETURN for another hit, Q to quit.

import os
import sys
import termios
import tty

US, GS, ESC, CAN, SUB = b'\x1f', b'\x1d', b'\x1b', b'\x18', b'\x1a'


def point(x, y):
    """The four address bytes of a Tektronix point (10 bits a side): high Y, low Y, high X,
    low X."""
    return bytes([0x20 | (y >> 5), 0x60 | (y & 31), 0x20 | (x >> 5), 0x40 | (x & 31)])


def line(points):
    """GS, then the points: the first moves, the rest draw."""
    return GS + b''.join(point(x, y) for x, y in points)


def draw():
    out = sys.stdout.buffer
    # ESC FF in graphics erases the picture and the text screen (U61 02DB, U32 9754)
    out.write(US + ESC + b'\x0c')
    out.write(line([(0, 0), (1023, 0), (1023, 779), (0, 779), (0, 0)]))  # the frame
    out.write(line([(462, 390), (562, 390)]) + line([(512, 340), (512, 440)]))  # a cross
    out.write(US + b'CLICK ANYWHERE')  # board text at the last point
    out.write(ESC + b'"1q' + ESC + SUB)  # the light pen, then wait for one hit
    out.flush()


def read_report(fd):
    """Bytes up to and with the CR that ends the report."""
    got = b''
    while not got.endswith(b'\r') and len(got) < 16:
        got += os.read(fd, 1)
    return got


def decode(r):
    if len(r) < 5 or r[0] != 0x40:
        return 'not a light pen report'
    x = ((r[1] - 0x20) << 5) | (r[2] - 0x20)
    y = ((r[3] - 0x20) << 5) | (r[4] - 0x20)
    # Tektronix units unless ESC " 5 ; 1 h; the board dot is x * 719 / 1023, y * 335 / 779
    return 'x %d y %d (Tektronix units; board dot %d, %d)' % (
        x, y, (x * 719 + 511) // 1023, (y * 335 + 389) // 779)


def main():
    fd = sys.stdin.fileno()
    saved = termios.tcgetattr(fd)
    try:
        tty.setraw(fd)
        while True:
            draw()
            report = read_report(fd)
            sys.stdout.buffer.write(CAN)  # back to text
            sys.stdout.write('\r\nreport: %s\r\n%s\r\nRETURN: again, Q: quit\r\n' % (
                ' '.join('%02X' % b for b in report), decode(report)))
            sys.stdout.flush()
            key = os.read(fd, 1)
            if key in (b'q', b'Q'):
                break
    finally:
        termios.tcsetattr(fd, termios.TCSADRAIN, saved)


if __name__ == '__main__':
    main()
