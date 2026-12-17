/*
 * nkc_prof.c – Profiler durch Stichproben (Messbau make PROFILE=1).
 *
 * Der Timer-Interrupt (nkc_timer.c) zählt bei jedem Aufruf die unterbrochene Adresse
 * (PC aus dem Ausnahmerahmen) in nkc_prof_hist: je 8 Byte Code ein Zähler, Code ab
 * 0x400 bis 256 KB. Der Zeichencode selbst bleibt unverändert – anders als bei PERF3D,
 * dessen Zeitabfragen (11 µs am Tang) das Ergebnis stark verfälschen.
 * Mit digitalem Ton kommt der Interrupt alle 84 µs (11905 Hz); ohne nur mit 140 Hz,
 * im Gleichtakt mit Doom – dann taugt das Ergebnis wenig.
 *
 * Gezählt wird ab dem ersten Bildwechsel bis zur Aufstellung (wie nkc_perf.c). Beim Ende
 * werden die Zähler über die Symboltabelle (tools/profsyms.py, zweiter Linkdurchgang)
 * auf Funktionen verteilt; die größten stehen mit ms je Bild auf dem Schirm.
 *
 * Copyright (C) 2026 Torsten Bülck und Claude
 *
 * This program is free software; you can redistribute it and/or modify it under the
 * terms of the GNU General Public License as published by the Free Software Foundation;
 * either version 2 of the License, or (at your option) any later version.
 */
#include <stdint.h>
#include <stdio.h>

#include "nkc_prof.h"

#define NKC_PROF_MAXSYMS 2048     /* wie MAX_SYMS in tools/profsyms.py */
#define TOP              30       /* so viele Funktionen auf dem Schirm (2 Spalten) */

volatile uint8_t  nkc_prof_on;
volatile uint32_t nkc_prof_other;                    /* PC außerhalb unseres Codes */
uint32_t nkc_prof_hist[NKC_PROF_BYTES / NKC_PROF_GRAIN];

/* tools/profsyms.py (build/…/profsyms.c) */
extern uint16_t nkc_prof_nsyms;
extern uint32_t nkc_prof_sym_addr[];
extern char     nkc_prof_sym_names[];

static uint32_t count[NKC_PROF_MAXSYMS];
static const char *name[NKC_PROF_MAXSYMS];


void nkc_prof_report(uint32_t frames, uint64_t us)
{
	nkc_prof_on = 0;

	uint32_t n = nkc_prof_nsyms;
	if (n == 0 || n > NKC_PROF_MAXSYMS || frames == 0)
		return;

	const char *p = nkc_prof_sym_names;
	for (uint32_t i = 0; i < n; i++)
	{
		name[i] = p;
		while (*p)
			p++;
		p++;
	}

	/* Zähler auf Funktionen verteilen (Adressen aufsteigend) */
	uint32_t total = nkc_prof_other, before = 0, j = 0;
	for (uint32_t k = 0; k < NKC_PROF_BYTES / NKC_PROF_GRAIN; k++)
	{
		uint32_t c = nkc_prof_hist[k];
		if (!c)
			continue;
		total += c;
		uint32_t a = NKC_PROF_BASE + NKC_PROF_GRAIN * k;
		if (a < nkc_prof_sym_addr[0])
		{
			before += c;
			continue;
		}
		while (j + 1 < n && a >= nkc_prof_sym_addr[j + 1])
			j++;
		count[j] += c;
	}
	if (total == 0)
		return;

	/* ms je Bild = Anteil der Proben · gemessene Zeit je Bild */
	uint32_t us_frame = (uint32_t)(us / frames);
	printf("  Profil: %lu Proben, ausserhalb %lu.%lu %%, ms je Bild:\r\n",
	       (unsigned long)total,
	       (unsigned long)((uint64_t)(nkc_prof_other + before) * 100 / total),
	       (unsigned long)((uint64_t)(nkc_prof_other + before) * 1000 / total % 10));

	for (int t = 0; t < TOP; t++)
	{
		uint32_t best = 0, bi = 0;
		for (uint32_t i = 0; i < n; i++)
			if (count[i] > best)
			{
				best = count[i];
				bi = i;
			}
		if (best == 0)
			break;
		count[bi] = 0;
		uint32_t ms100 = (uint32_t)((uint64_t)best * us_frame / total / 10);   /* 1/100 ms */
		printf("  %-24.24s %3lu.%02lu", name[bi],
		       (unsigned long)(ms100 / 100), (unsigned long)(ms100 % 100));
		printf((t & 1) ? "\r\n" : "  ");
	}
	printf("\r\n");
}
