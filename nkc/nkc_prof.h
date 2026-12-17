/*
 * nkc_prof.h – Profiler durch Stichproben (siehe nkc_prof.c, make PROFILE=1).
 * Copyright (C) 2026 Torsten Bülck und Claude – GPL v2 oder neuer (wie Doom8088).
 */
#ifndef NKC_PROF_H
#define NKC_PROF_H

#include <stdint.h>

#define NKC_PROF_BASE   0x400          /* Programmanfang (rm_ram1.ld) */
#define NKC_PROF_BYTES  0x40000        /* erfasster Code: 256 KB */
#define NKC_PROF_GRAIN  8              /* je 8 Byte Code ein Zähler (128 KB; rm_ram1.ld
                                          prüft auch .bss gegen 512 KB) */

extern volatile uint8_t  nkc_prof_on;  /* vom Interrupt gelesen */
extern volatile uint32_t nkc_prof_other;
extern uint32_t nkc_prof_hist[];

void nkc_prof_report(uint32_t frames, uint64_t us);

#endif
