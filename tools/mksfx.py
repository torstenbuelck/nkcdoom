#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Torsten Bülck und Claude
"""
mksfx.py – DOOMST16.WAD mit sauberen digitalen Soundeffekten für den NKC.

    tools/mksfx.py DOOMST16.WAD DOOM1.WAD AUSGABE.WAD [RATE]

jWadUtil kappt beim Umrechnen der DS*-Lumps für den Atari ST die negative Halbwelle
(vorzeichenbehaftet, x < 0 -> 0) und rechnet auf 12157 Hz um. Das klingt verzerrt.
Hier werden die 52 DS*-Lumps von DOOMST16.WAD durch die Originale aus dem
Shareware-WAD (DOOM1.WAD v1.9) ersetzt:

  - vorzeichenlos 8 Bit, 0x80 = Stille (wie im Original),
  - linear auf RATE Hz umgerechnet (Standard 11905 Hz = 84 µs, Abtasttakt des NKC),
  - ohne den DMX-Kopf und die 16 Füllbytes am Anfang und Ende,
  - am Ende ein Wert 0x80, damit der Ausgang nach dem Effekt auf der Mitte steht,
  - vorn 4 Byte Kennung: "NK" und die Abtastrate (u16, Big-Endian). Daran erkennt Doom
    die NKC-Fassung (W_GetFirstInt16 von DSPISTOL); die Lumps von jWadUtil beginnen mit 0.

Alle anderen Lumps bleiben bytegleich, Anzahl und Reihenfolge ebenso (Doom zählt die
Effekte ab DSPISTOL; Doom8088ST kann nicht nach fehlenden Lumps fragen).

WAD-Format von Doom8088ST (Big-Endian): Kopf "IWAD", int16 Anzahl, int16 0, int32
Verzeichnis; Einträge int32 Position, uint16 Größe, int16 0, Name 8 Byte.
"""
import struct
import sys


def read_wad_d8(data):
    n, _, off = struct.unpack('>hhi', data[4:12])
    lumps = []
    for i in range(n):
        pos, size, _, name = struct.unpack('>iHh8s', data[off + 16 * i:off + 16 * i + 16])
        lumps.append([name.rstrip(b'\0'), data[pos:pos + size]])
    return data[:4], lumps


def read_wad_vanilla(data):
    n, off = struct.unpack('<ii', data[4:12])
    lumps = {}
    for i in range(n):
        pos, size, name = struct.unpack('<ii8s', data[off + 16 * i:off + 16 * i + 16])
        lumps[name.rstrip(b'\0')] = data[pos:pos + size]
    return lumps


def dmx_to_nkc(lump, rate):
    fmt, srate, count = struct.unpack('<HHI', lump[:8])
    if fmt != 3:
        raise ValueError('kein DMX-Format 3')
    # count enthält 16 Füllbytes vorn und 16 hinten
    src = lump[8 + 16:8 + count - 16]
    n = int(len(src) * rate / srate)
    out = bytearray(n + 1)
    for i in range(n):
        x = i * srate / rate
        k = int(x)
        f = x - k
        a = src[k]
        b = src[k + 1] if k + 1 < len(src) else 128
        out[i] = int(round(a + (b - a) * f))
    out[n] = 0x80
    return b'NK' + struct.pack('>H', rate) + bytes(out)


def write_wad_d8(ident, lumps):
    body = bytearray()
    dirent = []
    pos = 12
    for name, data in lumps:
        if len(data) > 0xFFFF:
            raise ValueError(f'{name} zu groß ({len(data)} Byte, höchstens 65535)')
        dirent.append((pos if data else 0, len(data), name))
        body += data
        pos += len(data)
    out = bytearray(ident + struct.pack('>hhi', len(lumps), 0, 12 + len(body)))
    out += body
    for p, s, name in dirent:
        out += struct.pack('>iHh8s', p, s, 0, name)
    return bytes(out)


def main():
    if len(sys.argv) not in (4, 5):
        print(__doc__)
        sys.exit(1)
    st_path, doom1_path, out_path = sys.argv[1:4]
    rate = int(sys.argv[4]) if len(sys.argv) == 5 else 11905
    period = round(1e6 / rate)

    ident, lumps = read_wad_d8(open(st_path, 'rb').read())
    vanilla = read_wad_vanilla(open(doom1_path, 'rb').read())

    pistol = next(data for name, data in lumps if name == b'DSPISTOL')
    if pistol[:2] == b'NK':
        raise SystemExit(f'{st_path} ist schon die NKC-Fassung')

    total = 0
    count = 0
    for lump in lumps:
        name = lump[0]
        if name.startswith(b'DS'):
            if name not in vanilla:
                raise SystemExit(f'{name.decode()} fehlt in {doom1_path}')
            lump[1] = dmx_to_nkc(vanilla[name], rate)
            total += len(lump[1])
            count += 1

    open(out_path, 'wb').write(write_wad_d8(ident, lumps))
    print(f'{out_path}: {count} Effekte, {total // 1024} KB, {rate} Hz ({period} µs)')


if __name__ == '__main__':
    main()
