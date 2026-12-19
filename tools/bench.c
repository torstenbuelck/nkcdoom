/*
 * bench.c – Speicher- und Befehlsbenchmark (BENCH.68K, make bench), 16.12.2026.
 *
 * Frage: Was kostet am Tang ein Schreib- oder Lesezugriff – Byte/Wort/Langwort, am Stück
 * oder als Spalte (wie Doom zeichnet), im RAM (klein = im Cache, groß = 256 KB) und im
 * Videoram (Seite 3, nicht angezeigt)? Und was kostet ein einfacher Befehl?
 *
 * Jede Messung ist eine Assemblerschleife mit 8 Zugriffen je Durchlauf (dbra); die Zeit
 * einer leeren Schleife mit gleichen Durchläufen wird abgezogen. Ergebnis in ns je Zugriff
 * (40 MHz: 25 ns je Takt), bei movem je Langwort. Spaltenmessungen enthalten je 8 Zugriffe
 * ein lea; movem-Schreiben „RAM 256K“ läuft über 128 KB. Nur
 * 68000-Befehle → läuft auch am 68020. Der 140-Hz-Timer-Interrupt läuft mit (≈ 0,1 %).
 *
 * Dazu (19.12.2026) die Cache-Größe: Code aus N Byte add.l in einer Schleife (ns je Befehl)
 * und Lesen mit 16 Byte Abstand über N Byte (ns je Zugriff) – wo es teurer wird, endet der Cache.
 *
 *   BENCH
 *
 * Copyright (C) 2026 Torsten Bülck und Claude – GPL v2 oder neuer (wie Doom8088).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "nkc_exc.h"
#include "nkc_timer.h"

#define VRAM_PAGE3  ((volatile uint8_t *)0x8C0000UL)
#define BIG         0x40000UL                 /* 256 KB */
#define SMALL       1024UL
#define ACCESSES    (512UL * 1024)            /* Zugriffe je Messung */

typedef void bench_fn(volatile uint8_t *base, uint16_t groups, uint16_t reps);

/* Schleife: reps-mal über groups Gruppen zu je 8 Zugriffen ab base */
#define BENCH2(name, a1init, body)                                               \
static void name(volatile uint8_t *base, uint16_t groups, uint16_t reps)         \
{                                                                                \
	__asm__ volatile(                                                            \
		"	move.l	#0x11111111,%%d0\n"                                          \
		"	move.l	%%d0,%%d1\n"                                                 \
		"	move.w	%2,%%d6\n"                                                   \
		"	subq.w	#1,%%d6\n"                                                   \
		"1:	move.l	%0,%%a0\n"                                                   \
		a1init                                                                   \
		"	move.w	%1,%%d7\n"                                                   \
		"	subq.w	#1,%%d7\n"                                                   \
		"2:\n"                                                                   \
		body                                                                     \
		"	dbra	%%d7,2b\n"                                                   \
		"	dbra	%%d6,1b\n"                                                   \
		:: "g"(base), "g"(groups), "g"(reps)                                     \
		: "d0", "d1", "d2", "d3", "d4", "d5", "d6", "d7",                        \
		  "a0", "a1", "a2", "a3", "cc", "memory");                               \
}

#define BENCH(name, body) BENCH2(name, "	move.l	%0,%%a1\n	add.l	#0x20000,%%a1\n", body)

#define X8(s) s s s s s s s s

BENCH(b_empty, "")
BENCH(b_add,   X8("	add.l	%%d1,%%d0\n"))
BENCH(b_move,  X8("	move.l	%%d1,%%d0\n"))
BENCH(b_wb,    X8("	move.b	%%d0,(%%a0)+\n"))
BENCH(b_ww,    X8("	move.w	%%d0,(%%a0)+\n"))
BENCH(b_wl,    X8("	move.l	%%d0,(%%a0)+\n"))
BENCH(b_rb,    X8("	move.b	(%%a0)+,%%d0\n"))
BENCH(b_rw,    X8("	move.w	(%%a0)+,%%d0\n"))
BENCH(b_rl,    X8("	move.l	(%%a0)+,%%d0\n"))
/* Kopieren a0 → a1 (Langwörter): ins RAM (base + 128 KB) bzw. in den Videoram (Seite 3) */
BENCH(b_copy,  X8("	move.l	(%%a0)+,(%%a1)+\n"))
BENCH2(b_copyv, "	move.l	#0x8C0000,%%a1\n", X8("	move.l	(%%a0)+,(%%a1)+\n"))
/* movem: je Durchlauf 8 Langwörter. Schreiben abwärts ab a1 = base + 128 KB (Block ≤ 128 KB) */
BENCH(b_mw4,   "	movem.l	%%d0-%%d3,-(%%a1)\n	movem.l	%%d0-%%d3,-(%%a1)\n")
BENCH(b_mw8,   "	movem.l	%%d0-%%d5/%%a2-%%a3,-(%%a1)\n")
BENCH(b_mr4,   "	movem.l	(%%a0)+,%%d0-%%d3\n	movem.l	(%%a0)+,%%d0-%%d3\n")
BENCH(b_mr8,   "	movem.l	(%%a0)+,%%d0-%%d5/%%a2-%%a3\n")
/* Tabellenzugriff mit Index (wie Umsetzen/Spalten), immer dieselbe Adresse base + 0x1111 */
BENCH(b_tb,    X8("	move.b	0(%%a0,%%d1.w),%%d0\n"))
BENCH(b_tl,    X8("	move.l	0(%%a0,%%d1.w),%%d0\n"))
/* Spalte wie Wand/Sprite in viewwindow: Bytes im Abstand 64 */
BENCH(b_cbw,
	"	move.b	%%d0,(%%a0)\n	move.b	%%d0,64(%%a0)\n"
	"	move.b	%%d0,128(%%a0)\n	move.b	%%d0,192(%%a0)\n"
	"	move.b	%%d0,256(%%a0)\n	move.b	%%d0,320(%%a0)\n"
	"	move.b	%%d0,384(%%a0)\n	move.b	%%d0,448(%%a0)\n"
	"	lea	512(%%a0),%%a0\n")
BENCH(b_cbr,
	"	move.b	(%%a0),%%d0\n	move.b	64(%%a0),%%d0\n"
	"	move.b	128(%%a0),%%d0\n	move.b	192(%%a0),%%d0\n"
	"	move.b	256(%%a0),%%d0\n	move.b	320(%%a0),%%d0\n"
	"	move.b	384(%%a0),%%d0\n	move.b	448(%%a0),%%d0\n"
	"	lea	512(%%a0),%%a0\n")
/* Spalte wie HUD-Text im Videoram: Wörter im Zeilenabstand 512 */
BENCH(b_cww,
	"	move.w	%%d0,(%%a0)\n	move.w	%%d0,512(%%a0)\n"
	"	move.w	%%d0,1024(%%a0)\n	move.w	%%d0,1536(%%a0)\n"
	"	move.w	%%d0,2048(%%a0)\n	move.w	%%d0,2560(%%a0)\n"
	"	move.w	%%d0,3072(%%a0)\n	move.w	%%d0,3584(%%a0)\n"
	"	lea	4096(%%a0),%%a0\n")
BENCH(b_cwr,
	"	move.w	(%%a0),%%d0\n	move.w	512(%%a0),%%d0\n"
	"	move.w	1024(%%a0),%%d0\n	move.w	1536(%%a0),%%d0\n"
	"	move.w	2048(%%a0),%%d0\n	move.w	2560(%%a0),%%d0\n"
	"	move.w	3072(%%a0),%%d0\n	move.w	3584(%%a0),%%d0\n"
	"	lea	4096(%%a0),%%a0\n")

/* Lesen im Abstand 16 (je Zugriff eine neue Cache-Zeile, falls Zeilen ≤ 16 Byte) */
BENCH(b_rs16,
	"	move.l	(%%a0),%%d0\n	move.l	16(%%a0),%%d0\n"
	"	move.l	32(%%a0),%%d0\n	move.l	48(%%a0),%%d0\n"
	"	move.l	64(%%a0),%%d0\n	move.l	80(%%a0),%%d0\n"
	"	move.l	96(%%a0),%%d0\n	move.l	112(%%a0),%%d0\n"
	"	lea	128(%%a0),%%a0\n")

/* erzeugten Code (n Befehle add.l d1,d0, dann dbra d7 / rts / jmp Anfang) reps-mal laufen lassen */
static void run_code(const uint16_t *code, uint16_t reps)
{
	__asm__ volatile(
		"	move.w	%1,%%d7\n"
		"	subq.w	#1,%%d7\n"
		"	jsr	(%0)\n"
		:: "a"(code), "g"(reps)
		: "d0", "d1", "d7", "cc", "memory");
}

/* Zeit in µs für reps × groups Durchläufe */
static uint32_t time_us(bench_fn *fn, volatile uint8_t *base, uint16_t groups, uint16_t reps)
{
	uint32_t t0 = nkc_timer_us();
	fn(base, groups, reps);
	return nkc_timer_us() - t0;
}

/* ns je Zugriff (×10), Schleifenaufwand abgezogen; bytes_per_group = Block je Durchlauf */
static int32_t run(bench_fn *fn, volatile uint8_t *base, uint32_t block, uint32_t bytes_per_group)
{
	uint32_t groups = block / bytes_per_group;
	if (groups == 0 || groups > 65535)
		return -1;
	uint32_t reps = ACCESSES / 8 / groups;
	if (reps == 0)
		reps = 1;
	uint32_t n = groups * reps;                         /* Durchläufe */
	uint32_t us = time_us(fn, base, (uint16_t)groups, (uint16_t)reps);
	/* leere Schleife mit genau denselben Durchläufen abziehen (auch die äußere) */
	uint32_t us0 = time_us(b_empty, base, (uint16_t)groups, (uint16_t)reps);
	int64_t ns = ((int64_t)us - (int64_t)us0) * 1000;
	return (int32_t)(ns * 10 / ((int64_t)n * 8));
}

static void cell(int32_t v)
{
	if (v < 0)
		printf("        -");
	else
		printf("  %5ld.%ld", (long)(v / 10), (long)(v % 10));
}

struct row
{
	const char *name;
	bench_fn *fn;
	uint32_t bpg;          /* Bytes je Durchlauf (0: ohne Speicher) */
	uint8_t small;         /* auch im kleinen Block */
	uint32_t big;          /* großer Block (0: 256 KB) */
};

static const struct row rows[] =
{
	{ "Schreiben Byte  (a0)+",  b_wb,   8,    1, 0 },
	{ "Schreiben Wort  (a0)+",  b_ww,   16,   1, 0 },
	{ "Schreiben Lang  (a0)+",  b_wl,   32,   1, 0 },
	{ "Lesen Byte      (a0)+",  b_rb,   8,    1, 0 },
	{ "Lesen Wort      (a0)+",  b_rw,   16,   1, 0 },
	{ "Lesen Lang      (a0)+",  b_rl,   32,   1, 0 },
	{ "Spalte Byte +64 schr.",  b_cbw,  512,  1, 0 },
	{ "Spalte Byte +64 lesen",  b_cbr,  512,  1, 0 },
	{ "Spalte Wort +512 schr.", b_cww,  4096, 0, 0 },
	{ "Spalte Wort +512 lesen", b_cwr,  4096, 0, 0 },
	{ "movem.l 4 schr. -(a1)",  b_mw4,  32,   1, 0x20000 },
	{ "movem.l 8 schr. -(a1)",  b_mw8,  32,   1, 0x20000 },
	{ "movem.l 4 lesen (a0)+",  b_mr4,  32,   1, 0 },
	{ "movem.l 8 lesen (a0)+",  b_mr8,  32,   1, 0 },
	{ "Tabelle Byte 0(a0,d1)",  b_tb,   8,    1, 0 },
	{ "Tabelle Lang 0(a0,d1)",  b_tl,   8,    1, 0 },
};


int main(void)
{
	printf("BENCH: ns je Zugriff (40 MHz = 25 ns je Takt)\r\n");
	nkc_exc_install();

	uint8_t *mem = malloc(BIG + 0x20000 + 16);
	if (!mem)
	{
		printf("kein Speicher\r\n");
		return 1;
	}
	volatile uint8_t *ram = (volatile uint8_t *)(((uintptr_t)mem + 15) & ~(uintptr_t)15);

	nkc_timer_start();

	/* leere Schleife: 1/1000 ns je Durchlauf */
	{
		uint32_t n = 4096UL * 64;
		uint32_t us = time_us(b_empty, ram, 4096, 64);
		uint32_t empty_pns = (uint32_t)((uint64_t)us * 1000000 / n);
		printf("  leere Schleife (dbra) %lu.%lu ns", (unsigned long)(empty_pns / 1000),
		       (unsigned long)(empty_pns / 100 % 10));
		int32_t a = run(b_add, ram, SMALL, 8);
		int32_t m = run(b_move, ram, SMALL, 8);
		printf(", add.l Dn %ld.%ld, move.l Dn %ld.%ld ns\r\n",
		       (long)(a / 10), (long)(a % 10), (long)(m / 10), (long)(m % 10));
	}

	printf("                          RAM 1K  RAM 256K  Videoram\r\n");
	for (unsigned i = 0; i < sizeof(rows) / sizeof(rows[0]); i++)
	{
		const struct row *r = &rows[i];
		printf("  %-22s", r->name);
		cell(r->small ? run(r->fn, ram, SMALL, r->bpg) : -1);
		uint32_t big = r->big ? r->big : BIG;
		cell(run(r->fn, ram, big, r->bpg));
		cell(run(r->fn, VRAM_PAGE3, big, r->bpg));
		printf("\r\n");
	}

	/* Kopieren aus dem RAM (1 KB bzw. 128 KB) ins RAM bzw. in den Videoram */
	printf("  %-22s", "Kopieren Lang RAM->");
	cell(run(b_copy, ram, SMALL, 32));
	cell(run(b_copy, ram, 0x20000, 32));
	cell(run(b_copyv, ram, 0x20000, 32));
	printf("\r\n");

	/* Befehls-Cache: je Größe eigener Puffer (nie vorher ausgeführt) */
	printf("  Code aus N Byte add.l, ns je Befehl:\r\n   ");
	for (uint32_t size = 256; size <= 65536; size *= 2)
	{
		uint16_t *code = malloc(size + 32);
		if (!code)
			break;
		code = (uint16_t *)(((uintptr_t)code + 1) & ~(uintptr_t)1);
		uint32_t n = size / 2;
		for (uint32_t k = 0; k < n; k++)
			code[k] = 0xD081;                              /* add.l d1,d0 */
		/* dbra reicht nur ±32 KB: dbra d7 → jmp code.l, sonst rts */
		code[n] = 0x51CF;                                  /* dbra d7,*+6 */
		code[n + 1] = 4;
		code[n + 2] = 0x4E75;                              /* rts */
		code[n + 3] = 0x4EF9;                              /* jmp code.l */
		code[n + 4] = (uint16_t)((uintptr_t)code >> 16);
		code[n + 5] = (uint16_t)(uintptr_t)code;
		uint32_t reps = 1000000UL / n;
		run_code(code, 1);                                 /* einmal laden */
		uint32_t t0 = nkc_timer_us();
		run_code(code, (uint16_t)reps);
		uint32_t us = nkc_timer_us() - t0;
		uint32_t pns = (uint32_t)((uint64_t)us * 10000 / (reps * n));
		if (size < 1024)
			printf(" %luB", (unsigned long)size);
		else
			printf(" %luK", (unsigned long)(size / 1024));
		printf(" %lu.%lu", (unsigned long)(pns / 10), (unsigned long)(pns % 10));
	}
	printf("\r\n");

	/* Daten-Cache: Lesen im Abstand 16 über N Byte */
	{
		uint8_t *m2 = malloc(0x100000 + 16);
		if (m2)
		{
			volatile uint8_t *r2 = (volatile uint8_t *)(((uintptr_t)m2 + 15) & ~(uintptr_t)15);
			printf("  Lesen Abstand 16 ueber N Byte, ns:\r\n   ");
			for (uint32_t size = 1024; size <= 0x100000; size *= 2)
			{
				int32_t v = run(b_rs16, r2, size, 128);
				printf(" %luK %ld.%ld", (unsigned long)(size / 1024), (long)(v / 10), (long)(v % 10));
			}
			printf("\r\n");
			free(m2);
		}
	}

	nkc_timer_stop();
	free(mem);
	return 0;
}
