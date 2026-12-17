#!/usr/bin/env python3
"""
profsyms.py – Symboltabelle für den Profiler (make PROFILE=1, nkc/nkc_prof.c).

    profsyms.py NM-AUSGABE > profsyms.c     (nm -n --defined-only doom.elf)
    profsyms.py -          > profsyms.c     leere Tabelle (erster Linkdurchgang)

Alles liegt in .data (nicht const): Im Linkerskript rm_ram1.ld steht .rodata *vor* dem
Code, eine gefüllte Tabelle dort würde alle Funktionen verschieben. .data liegt hinter
.text, der zweite Linkdurchgang lässt die Codeadressen also unverändert (das Makefile
vergleicht sie).

Copyright (C) 2026 Torsten Bülck und Claude – GPL v2 oder neuer (wie Doom8088).
"""
import sys

MAX_SYMS = 2048          # wie NKC_PROF_MAXSYMS in nkc/nkc_prof.c


def main(argv):
    syms = []
    etext = None
    if argv[1] != '-':
        for line in open(argv[1]):
            parts = line.split()
            if len(parts) != 3:
                continue
            addr, typ, name = int(parts[0], 16), parts[1], parts[2]
            if name == '_etext':
                etext = addr
            elif typ in 'TtWw' and addr >= 0x400:
                syms.append((addr, name))
        if etext is None:
            sys.exit('profsyms.py: _etext fehlt')
        syms = sorted(s for s in syms if s[0] < etext)
        # gleiche Adresse (Aliasse): den ersten Namen behalten
        uniq = []
        for a, n in syms:
            if uniq and uniq[-1][0] == a:
                continue
            uniq.append((a, n))
        syms = uniq
        if len(syms) > MAX_SYMS:
            sys.exit(f'profsyms.py: {len(syms)} Symbole, höchstens {MAX_SYMS}')

    out = sys.stdout
    out.write('/* erzeugt von tools/profsyms.py – nicht bearbeiten */\n')
    out.write('#include <stdint.h>\n\n')
    out.write(f'uint16_t nkc_prof_nsyms = {len(syms)};\n\n')
    out.write('/* Anfangsadressen, aufsteigend; dahinter _etext */\n')
    out.write('uint32_t nkc_prof_sym_addr[] =\n{\n')
    for a, _ in syms:
        out.write(f'\t0x{a:06x},\n')
    out.write(f'\t0x{(etext or 0):06x}\n}};\n\n')
    out.write('/* Namen hintereinander, je mit 0 abgeschlossen */\n')
    out.write('char nkc_prof_sym_names[] =\n')
    if not syms:
        out.write('\t"";\n')
    else:
        for i, (_, n) in enumerate(syms):
            end = ';' if i == len(syms) - 1 else ''
            out.write(f'\t"{n}\\0"{end}\n')


if __name__ == '__main__':
    main(sys.argv)
