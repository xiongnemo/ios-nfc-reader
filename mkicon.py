#!/usr/bin/env python3
"""The icon of NFC Reader as the PNGs its Info.plist names (no asset catalog: actool is a Mac program): a card with its
gold chip, tilted, and the three arcs of a reader's field coming off its corner, on a teal to deep blue gradient.
SpringBoard rounds the corners itself.
usage: python3 -I mkicon.py APP_DIR"""
import math
import os
import struct
import sys
import zlib

TOP, BOTTOM = (0x16, 0xb3, 0xb0), (0x1a, 0x3f, 0x9e)
CARD, CARD_EDGE, STRIPE = (0xfb, 0xfb, 0xfd), (0xc9, 0xd3, 0xe6), (0x2b, 0x5d, 0xc7)
CHIP, CHIP_LINE = (0xf2, 0xc1, 0x4e), (0xb8, 0x86, 0x1f)
WAVE = (0xff, 0xff, 0xff)
SS = 4      # samples per pixel along each side

CENTER, HALF, ANGLE, CORNER = (0.44, 0.56), (0.30, 0.19), math.radians(-14), 0.035
ARCS = (0.10, 0.17, 0.24)               # the field's arcs, round the card's top right corner
ARC_WIDTH = 0.030


def mix(c, d, a):
    return tuple(x + (y - x) * a for x, y in zip(c, d))


def card_local(u, v):
    """(u, v) in the card's own frame (x along it, y across), from its middle"""
    dx, dy = u - CENTER[0], v - CENTER[1]
    c, s = math.cos(-ANGLE), math.sin(-ANGLE)
    return dx * c - dy * s, dx * s + dy * c


def in_rounded(x, y, hx, hy, r):
    qx, qy = abs(x) - (hx - r), abs(y) - (hy - r)
    return math.hypot(max(qx, 0), max(qy, 0)) <= r if qx > 0 or qy > 0 else True


def color(u, v):
    c = mix(TOP, BOTTOM, v * 0.75 + u * 0.25)
    # the field: arcs round the card's top right corner, open towards the top right
    cx, cy = card_local(u, v)
    # (the card's top right corner on the icon: its own (HALF[0], -HALF[1]) turned by ANGLE)
    corner = (CENTER[0] + HALF[0] * math.cos(ANGLE) + HALF[1] * math.sin(ANGLE),
              CENTER[1] + HALF[0] * math.sin(ANGLE) - HALF[1] * math.cos(ANGLE))
    du, dv = u - corner[0], v - corner[1]
    r = math.hypot(du, dv)
    direction = math.atan2(-dv, du)
    if 0.15 < direction < 1.45:
        for a in ARCS:
            if abs(r - a) < ARC_WIDTH / 2:
                c = WAVE
    # the card's shadow, then the card
    sx, sy = card_local(u - 0.012, v - 0.022)
    if in_rounded(sx, sy, HALF[0], HALF[1], CORNER) and not in_rounded(cx, cy, HALF[0], HALF[1], CORNER):
        c = mix(c, (0, 0, 0), 0.25)
    if in_rounded(cx, cy, HALF[0], HALF[1], CORNER):
        c = CARD_EDGE if not in_rounded(cx, cy, HALF[0] - 0.008, HALF[1] - 0.008, CORNER) else CARD
        if 0.085 < cy < 0.125:
            c = STRIPE
        # the chip: a gold rounded square with its contact lines
        hx, hy = cx + 0.16, cy + 0.045
        if in_rounded(hx, hy, 0.055, 0.045, 0.012):
            c = CHIP
            if abs(hy) < 0.004 or abs(hx) < 0.004 or (abs(abs(hx) - 0.03) < 0.003 and abs(hy) < 0.045):
                c = CHIP_LINE
    return c


def png(size):
    rows = []
    for y in range(size):
        row = bytearray([0])
        for x in range(size):
            total = [0, 0, 0]
            for i in range(SS):
                for j in range(SS):
                    c = color((x + (i + 0.5) / SS) / size, (y + (j + 0.5) / SS) / size)
                    total = [t + k for t, k in zip(total, c)]
            row += bytes(min(255, round(t / (SS * SS))) for t in total)
        rows.append(bytes(row))

    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', size, size, 8, 2, 0, 0, 0)) +
            chunk(b'IDAT', zlib.compress(b''.join(rows), 9)) + chunk(b'IEND', b''))


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    for scale in (2, 3):
        with open(os.path.join(sys.argv[1], 'AppIcon60x60@%dx.png' % scale), 'wb') as f:
            f.write(png(60 * scale))


main()
