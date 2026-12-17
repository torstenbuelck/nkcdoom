/*
 * rtest.c – Wahlfreies Lesen unter JADOS prüfen (Fehlersuche SETREC/READREC).
 *
 *   RTEST DATEI     öffnet DATEI und probiert: READREC direkt nach OPEN, SETREC 0,
 *                   SETREC 5, SETREC 1; zeigt Rückgaben, die ersten Bytes und den FCB.
 *   RTEST -M DATEI  vorher wie Doom fast den ganzen freien Speicher holen und löschen
 *   RTEST -T DATEI  vorher den Timer-Interrupt von Doom starten (nkc_timer.c, 140 Hz)
 *   RTEST -X DATEI  vorher die Ausnahmevektoren wie Doom umbiegen (nkc_exc.c)
 *   RTEST -Q …      kurz: ohne FCB-Ausgabe (Schalter lassen sich kombinieren, -MTX)
 *   RTEST -R DATEI  welche Register verändern SETREC, SETDTA und READREC? (lädt D2–D6,
 *                   A2–A5 mit Mustern, ruft den Trap und vergleicht)
 *
 * Copyright (C) 2026 Torsten Bülck und Claude – GPL v2 oder neuer (wie Doom8088).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nkc/nkc.h"
#include "jados.h"
#include "nkc_exc.h"
#include "nkc_timer.h"

static jdfcb_t fcb __attribute__((aligned(4)));
static uint8_t buf[1024] __attribute__((aligned(4)));
static char name[40];


static int quiet;

/* Registerprobe: Eingaben und Ergebnis im Speicher, damit gcc nichts dazwischenlegt */
uint32_t rt_fn, rt_a1, rt_a0, rt_d1;
uint32_t rt_out[15];                   /* D0–D7, A0–A6 nach dem Trap */


static void regcheck(const char *what, uint32_t fn, void *a1, void *a0, uint32_t d1)
{
	rt_fn = fn;
	rt_a1 = (uint32_t)a1;
	rt_a0 = (uint32_t)a0;
	rt_d1 = d1;
	__asm__ volatile (
		"movem.l %%d2-%%d7/%%a2-%%a6,-(%%sp)\n\t"
		"move.l #0x22222222,%%d2\n\t"
		"move.l #0x33333333,%%d3\n\t"
		"move.l #0x44444444,%%d4\n\t"
		"move.l #0x55555555,%%d5\n\t"
		"move.l #0x66666666,%%d6\n\t"
		"move.l #0xA2A2A2A2,%%a2\n\t"
		"move.l #0xA3A3A3A3,%%a3\n\t"
		"move.l #0xA4A4A4A4,%%a4\n\t"
		"move.l #0xA5A5A5A5,%%a5\n\t"
		"move.l rt_fn,%%d7\n\t"
		"move.l rt_a1,%%a1\n\t"
		"move.l rt_a0,%%a0\n\t"
		"move.l rt_d1,%%d1\n\t"
		"trap #6\n\t"
		"movem.l %%d0-%%d7/%%a0-%%a6,rt_out\n\t"
		"movem.l (%%sp)+,%%d2-%%d7/%%a2-%%a6"
		: : : "d0", "d1", "a0", "a1", "cc", "memory");

	static const char * const rn[15] = { "D0", "D1", "D2", "D3", "D4", "D5", "D6", "D7",
	                                     "A0", "A1", "A2", "A3", "A4", "A5", "A6" };
	const uint32_t before[15] = { 0, d1, 0x22222222, 0x33333333, 0x44444444, 0x55555555,
	                              0x66666666, fn, (uint32_t)a0, (uint32_t)a1, 0xA2A2A2A2,
	                              0xA3A3A3A3, 0xA4A4A4A4, 0xA5A5A5A5, 0 };
	printf("%s: D0=%lx, veraendert:", what, (unsigned long)(rt_out[0] & 0xff));
	for (int i = 1; i < 14; i++)
		if (rt_out[i] != before[i])
			printf(" %s=%lx", rn[i], (unsigned long)rt_out[i]);
	printf("\r\n");
}


static void dump_fcb(const char *what)
{
	if (quiet)
		return;
	const uint8_t *p = (const uint8_t *)&fcb;
	printf("%-10s", what);
	for (int i = 0; i < 48; i++)
		printf("%02x%s", p[i], (i % 16) == 15 ? "\r\n          " : " ");
	printf("\r\n");
}


static void try_read(const char *what)
{
	memset(buf, 0xEE, 16);
	jados_setdta(&fcb, buf);
	uint8_t r = jados_readrec(&fcb);
	printf("%s: READREC %u, Daten %02x %02x %02x %02x\r\n", what, r, buf[0], buf[1], buf[2], buf[3]);
	dump_fcb("  danach");
}


static void try_setrec(uint16_t s)
{
	uint8_t r = jados_setrec(&fcb, s);
	printf("SETREC %u: %u\r\n", s, r);
	char w[16];
	snprintf(w, sizeof(w), "  nach %u", s);
	try_read(w);
}


int main(int argc, char **argv)
{
	const char *arg = argc > 0 && argv[0] ? argv[0] : "";
	while (*arg == ' ')
		arg++;
	if (!*arg)
	{
		printf("RTEST DATEI\r\n");
		return 1;
	}
	int clobber = 0, timer = 0, exc = 0, regs = 0;
	if (arg[0] == '/' || arg[0] == '-')
	{
		for (arg++; *arg && *arg != ' '; arg++)
			switch (*arg | 0x20)
			{
				case 'm': clobber = 1; break;
				case 't': timer = 1; break;
				case 'x': exc = 1; break;
				case 'q': quiet = 1; break;
				case 'r': regs = 1; break;
			}
		while (*arg == ' ')
			arg++;
	}
	printf("RTEST %s%s%s\r\n", clobber ? "Speicher " : "", timer ? "Timer " : "",
	       exc ? "Ausnahmen" : "");
	if (exc)
		nkc_exc_install();
	if (timer)
		nkc_timer_start();
	strncpy(name, arg, sizeof(name) - 1);
	for (char *p = name; *p; p++)
		if (*p == ' ')
			*p = 0;

	if (clobber)
	{
		extern char _end;
		uint32_t size = (uint32_t)(_mem_top - &_end) - 16 * 1024L;
		uint8_t *m = NULL;
		while (size > 1024 && (m = malloc(size)) == NULL)
			size -= 1024;
		if (m)
			memset(m, 0, size);
		printf("Speicher geloescht: %lu KB ab 0x%06lx (bis 0x%06lx)\r\n",
		       (unsigned long)(size / 1024), (unsigned long)m, (unsigned long)_mem_top);
	}

	uint8_t r = jados_fillfcb(&fcb, name);
	printf("FILLFCB %s: %u\r\n", name, r);
	dump_fcb("  FCB");
	r = jados_open(&fcb);
	printf("OPEN: %u, Laenge %u Sektoren\r\n", r, fcb.length);
	dump_fcb("  FCB");
	if (r)
	{
		if (timer)
			nkc_timer_stop();
		if (exc)
			nkc_exc_restore();
		return 1;
	}

	if (regs)
	{
		regcheck("SETREC 0", 93, &fcb, 0, 0);
		regcheck("SETDTA  ", 22, &fcb, buf, 0);
		regcheck("READREC ", 20, &fcb, 0, 0);
		regcheck("SETREC 5", 93, &fcb, 0, 5);
		regcheck("SETDTA  ", 22, &fcb, buf, 0);
		regcheck("READREC ", 20, &fcb, 0, 0);
		printf("Daten %02x %02x %02x %02x\r\n", buf[0], buf[1], buf[2], buf[3]);
		return 0;
	}

	try_read("ohne SETREC");
	try_setrec(0);
	try_setrec(5);
	try_setrec(1);
	if (timer)
		nkc_timer_stop();
	if (exc)
		nkc_exc_restore();
	return 0;
}
