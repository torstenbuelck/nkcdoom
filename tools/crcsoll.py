#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Torsten Bülck und Claude
"""Sollwerte für CRC.68K (tools/crc.c): Datei mit Nullen auf volle 1024-Byte-Sektoren
aufgefüllt, CRC-32 über alles und über alles außer dem letzten Sektor.

    tools/crcsoll.py DATEI …   (Namen wie am NKC: Großbuchstaben, Pfad weg)"""
import os
import sys
import zlib

for path in sys.argv[1:]:
    data = open(path, 'rb').read()
    sec = (len(data) + 1023) // 1024
    data += bytes(sec * 1024 - len(data))
    print(f"{os.path.basename(path).upper():<14} {sec:5} KB  {zlib.crc32(data):08x}"
          f"  ohne letzten {zlib.crc32(data[:-1024]) if sec else 0:08x}")
