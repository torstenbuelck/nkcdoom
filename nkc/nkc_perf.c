/*
 * nkc_perf.c – Zeitmessung je Bildphase, auf die µs genau über den FPGA-Timer.
 *
 * Marken (nkc_perf_mark) teilen jedes Bild in Phasen; die Zeit seit der letzten Marke
 * zählt zur Phase, die mit ihr begonnen hat. Gesetzt werden sie in D_Display
 * (patches/d_main.c.patch), I_FinishViewWindow, I_FinishUpdate und D_Wipe (i_nkcv.c).
 * Gemessen wird ab dem ersten Bildwechsel. Beim Ende (I_Quit, I_Error – also auch nach
 * dem Timedemo) steht die Aufstellung auf dem Schirm und in DOOMLOG.TXT.
 *
 * Copyright (C) 2026 Torsten Bülck und Claude
 *
 * This program is free software; you can redistribute it and/or modify it under the
 * terms of the GNU General Public License as published by the Free Software Foundation;
 * either version 2 of the License, or (at your option) any later version.
 */
#include <stdint.h>
#include <stdio.h>

#include "nkc_perf.h"
#include "nkc_texcache.h"
#include "nkc_timer.h"
#ifdef PROFILE
#include "nkc_prof.h"
#endif

static const char * const names[PERF_PHASES] =
{
	"Spiellogik  ", "3D zeichnen ", "Umsetzen    ", "2D + Wechsel", "Melt        "
};

static uint64_t total[PERF_PHASES];

static int16_t  current = -1;            /* -1: noch nicht gestartet */
static uint32_t last;
static uint32_t frame_start;
static uint32_t frame_max;
static uint32_t frames;
static uint32_t view_frames;


/* Zeit seit t0; rückwärts (sollte nicht vorkommen) zählt als 0 */
static uint32_t since(uint32_t now, uint32_t t0)
{
	int32_t d = (int32_t)(now - t0);
	return d > 0 ? (uint32_t)d : 0;
}


void nkc_perf_mark(int16_t phase)
{
	if (current < 0)
		return;
	uint32_t now = nkc_timer_us();
	total[current] += since(now, last);
	last = now;
	current = phase;
}


#ifdef PERF3D
static void calibrate3d(void);
#endif

void nkc_perf_frame(void)
{
#ifdef PERF3D
	if (current < 0)
		calibrate3d();
#endif
	uint32_t now = nkc_timer_us();
	if (current >= 0)
	{
		total[current] += since(now, last);
		uint32_t d = since(now, frame_start);
		if (d > frame_max)
			frame_max = d;
		frames++;
	}
#ifdef PROFILE
	else
		nkc_prof_on = 1;                     /* erster Bildwechsel: Proben zählen */
#endif
	last = frame_start = now;
	current = PERF_LOGIC;
}


void nkc_perf_view(void)
{
	if (current >= 0)
		view_frames++;
}


static uint32_t ms10(uint64_t us)          /* µs → Zehntel ms */
{
	return (uint32_t)((us + 50) / 100);
}


const char *nkc_perf_note;


#ifdef PERF3D
static const char * const names3d[P3D_PARTS] =
{
	"BSP-Lauf      ", "Sprites erf.  ", "Wand vorber.  ", "Spaltenschl.  ", "Texturspalte  ",
	"Wandspalten   ", "Boden/Decke   ", "Sprites (Rest)", "Spritespalten ", "Fuzz          "
};

int16_t nkc_perf3d_cur = -1;
static uint32_t last3d;
static uint64_t total3d[P3D_PARTS];
static uint32_t calls3d[P3D_PARTS];
static uint32_t pixels3d[P3D_PARTS];
static uint32_t visits3d[P3D_PARTS];
static uint32_t switches3d;
static uint32_t ns_switch;          /* Dauer einer Zeitabfrage in ns (Eichung beim Start) */


/* Beim ersten Bildwechsel (Timer läuft noch): 1000 Zeitabfragen */
static void calibrate3d(void)
{
	uint32_t t0 = nkc_timer_us(), t1 = t0;
	for (int i = 0; i < 1000; i++)
		t1 = nkc_timer_us();
	ns_switch = since(t1, t0);                    /* µs je 1000 = ns je Abfrage */
}


int16_t nkc_perf3d(int16_t part)
{
	int16_t old = nkc_perf3d_cur;
	uint32_t now = nkc_timer_us();
	if (current >= 0)
	{
		if (old >= 0)
			total3d[old] += since(now, last3d);
		if (part >= 0)
			visits3d[part]++;
		switches3d++;
	}
	last3d = now;
	nkc_perf3d_cur = part;
	return old;
}


int16_t nkc_perf3d_col(int16_t part, int16_t count)
{
	if (current >= 0)
	{
		calls3d[part]++;
		pixels3d[part] += count;
	}
	return nkc_perf3d(part);
}


static void report3d(uint32_t frames_)
{
	/* Jeder Besuch eines Teils trägt etwa eine Zeitabfrage (je eine halbe beim Ein- und
	 * Austritt); die wird abgezogen, die Zeiten sind also ohne Messaufwand geschätzt. */
	uint64_t sum = 0, raw = 0;
	for (int i = 0; i < P3D_PARTS; i++)
	{
		raw += total3d[i];
		uint64_t o = (uint64_t)visits3d[i] * ns_switch / 1000;
		total3d[i] = total3d[i] > o ? total3d[i] - o : 0;
		sum += total3d[i];
	}
	uint64_t all = total[PERF_RENDER] - (raw - sum);       /* 3D ohne Messaufwand */

	printf("  3D-Teil           ms   %%  Aufr.  Pixel  ns/Px\r\n");
	for (int i = 0; i < P3D_PARTS; i++)
	{
		uint32_t t = ms10(total3d[i] / frames_);
		printf("  %s %3lu.%lu %3lu %6lu %6lu", names3d[i],
		       (unsigned long)(t / 10), (unsigned long)(t % 10),
		       (unsigned long)(all ? total3d[i] * 100 / all : 0),
		       (unsigned long)(calls3d[i] / frames_), (unsigned long)(pixels3d[i] / frames_));
		if (pixels3d[i])
			printf(" %6lu", (unsigned long)(total3d[i] * 1000 / pixels3d[i]));
		printf("\r\n");
	}
	uint32_t rest = ms10((all > sum ? all - sum : 0) / frames_);
	uint32_t a = ms10(all / frames_);
	printf("  Rest %lu.%lu ms, 3D %lu.%lu ms ohne %lu Wechsel/Bild zu %lu ns\r\n",
	       (unsigned long)(rest / 10), (unsigned long)(rest % 10),
	       (unsigned long)(a / 10), (unsigned long)(a % 10),
	       (unsigned long)(switches3d / frames_), (unsigned long)ns_switch);
}
#endif


void nkc_perf_report(void)
{
#ifdef PROFILE
	nkc_prof_on = 0;
#endif
	if (frames == 0)
		return;

	uint64_t sum = 0;
	for (int i = 0; i < PERF_PHASES; i++)
		sum += total[i];

	uint32_t avg = ms10(sum / frames);
	printf("\r\nMessung: %lu Bilder (%lu mit 3D-Sicht) in %lu s\r\n",
	       (unsigned long)frames, (unsigned long)view_frames, (unsigned long)(sum / 1000000));
	if (nkc_perf_note)
		printf("  %s\r\n", nkc_perf_note);
	printf("  je Bild %lu.%lu ms (%lu.%02lu Bilder/s), laengstes %lu ms\r\n",
	       (unsigned long)(avg / 10), (unsigned long)(avg % 10),
	       (unsigned long)(frames * 1000000ULL / sum),
	       (unsigned long)(frames * 100000000ULL / sum % 100),
	       (unsigned long)(frame_max / 1000));
	for (int i = 0; i < PERF_PHASES; i++)
	{
		uint32_t t = ms10(total[i] / frames);
		printf("  %s %5lu.%lu ms  %3lu %%\r\n", names[i],
		       (unsigned long)(t / 10), (unsigned long)(t % 10),
		       (unsigned long)(total[i] * 100 / sum));
	}
	nkc_texcache_report();
#ifdef PERF3D
	if (view_frames)
		report3d(view_frames);
#endif
#ifdef PROFILE
	nkc_prof_report(frames, sum);
#endif
}
