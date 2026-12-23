/*
 * nkc_exc.c – Ausnahmen des 68000 abfangen und melden (Fehlersuche).
 *
 * Das Grundprogramm meldet z. B. nur „FALSCHER Befehl“ ohne Adresse. Hier werden die
 * Vektoren 2–8 (Bus- und Adressfehler, illegaler Befehl, Division durch 0, CHK, TRAPV,
 * Privileg) für die Laufzeit von Doom umgebogen. Trace und Line A/F (9–11) bleiben beim
 * Grundprogramm: Es wertet Line-F-Befehle selbst aus („Befehlscode F Emulator“). Die Meldung enthält
 * PC, SR, A7 und bei Bus-/Adressfehlern die Zugriffsadresse; sie landet auf dem
 * Bildschirm und in DOOMLOG.TXT. Beim Programmende werden die alten Vektoren
 * zurückgesetzt.
 *
 * Copyright (C) 2026 Torsten Bülck und Claude
 *
 * This program is free software; you can redistribute it and/or modify it under the
 * terms of the GNU General Public License as published by the Free Software Foundation;
 * either version 2 of the License, or (at your option) any later version.
 */
#include <stdint.h>
#include <stdlib.h>

#include "nkc_exc.h"
#include "nkc_log.h"

#define FIRST_VEC 2
#define LAST_VEC  8          /* 9 Trace, 10/11 Line A/F nutzt das Grundprogramm selbst */

static void *old_vec[LAST_VEC + 1];
void (*nkc_exc_hook)(void);
void (*nkc_exc_hook_video)(void);
static int installed;

/* Einsprünge: Vektornummer auf den Stapel, dann gemeinsamer Teil */
void nkc_exc_entry2(void);
void nkc_exc_entry3(void);
void nkc_exc_entry4(void);
void nkc_exc_entry5(void);
void nkc_exc_entry6(void);
void nkc_exc_entry7(void);
void nkc_exc_entry8(void);

__asm__(
	"	.text\n"
	"	.even\n"
	"nkc_exc_entry2:  move.l #2,-(%sp)\n	bra.w nkc_exc_common\n"
	"nkc_exc_entry3:  move.l #3,-(%sp)\n	bra.w nkc_exc_common\n"
	"nkc_exc_entry4:  move.l #4,-(%sp)\n	bra.w nkc_exc_common\n"
	"nkc_exc_entry5:  move.l #5,-(%sp)\n	bra.w nkc_exc_common\n"
	"nkc_exc_entry6:  move.l #6,-(%sp)\n	bra.w nkc_exc_common\n"
	"nkc_exc_entry7:  move.l #7,-(%sp)\n	bra.w nkc_exc_common\n"
	"nkc_exc_entry8:  move.l #8,-(%sp)\n	bra.w nkc_exc_common\n"
	"nkc_exc_common:\n"
	"	move.w #0x2700,%sr\n"            /* keine Interrupts mehr */
	"	move.l %sp,-(%sp)\n"
	"	jsr nkc_exc_report\n"
	"0:	bra.s 0b\n"
);

/*
 * Line F (Vektor 11) behandelt das Grundprogramm selbst. Für die Fehlersuche wird er nur
 * mitgeschnitten: PC, SR, Opcode und A7 der letzten Line-F-Ausnahme landen ab 0x300
 * (Anwendervektoren, frei), dann geht es zum alten Vektor. Nach einem Absturz im
 * GP-Menü mit C (Ansehen) ab 0x300 lesen:
 *   0x300 'LINF'  0x304 PC  0x308 SR  0x30A Opcode  0x30C A7
 */
#define DBG_BASE 0x300
void nkc_exc_linef(void);
void *nkc_exc_old_linef;

__asm__(
	"	.text\n"
	"	.even\n"
	"nkc_exc_linef:\n"
	"	move.l #0x4C494E46,0x300\n"      /* 'LINF' */
	"	move.l 2(%sp),0x304\n"           /* PC */
	"	move.w (%sp),0x308\n"            /* SR */
	"	move.l %a0,-(%sp)\n"
	"	move.l 6(%sp),%a0\n"             /* PC (nach dem Retten von A0) */
	"	move.w (%a0),0x30A\n"            /* Opcode */
	"	move.l (%sp)+,%a0\n"
	"	move.l %sp,0x30C\n"
	"	move.l nkc_exc_old_linef,-(%sp)\n"
	"	rts\n"
);

static void (* const entries[LAST_VEC + 1])(void) = {
	[2] = nkc_exc_entry2, [3] = nkc_exc_entry3, [4] = nkc_exc_entry4,
	[5] = nkc_exc_entry5, [6] = nkc_exc_entry6, [7] = nkc_exc_entry7,
	[8] = nkc_exc_entry8,
};

static const char * const names[LAST_VEC + 1] = {
	[2] = "Busfehler", [3] = "Adressfehler", [4] = "Illegaler Befehl",
	[5] = "Division durch 0", [6] = "CHK", [7] = "TRAPV", [8] = "Privilegverletzung",
};


static uint16_t rd16(const uint8_t *p)
{
	return (uint16_t)((p[0] << 8) | p[1]);
}


static uint32_t rd32(const uint8_t *p)
{
	return ((uint32_t)rd16(p) << 16) | rd16(p + 2);
}


void nkc_exc_report(const uint8_t *sp) __attribute__((used, noreturn));

void nkc_exc_report(const uint8_t *sp)
{
	uint32_t vec = rd32(sp);
	const uint8_t *f = sp + 4;          /* Ausnahmerahmen */
	uint32_t a7 = (uint32_t)f;

	nkc_exc_restore();
	if (nkc_exc_hook_video)
		nkc_exc_hook_video();
	if (nkc_exc_hook)
		nkc_exc_hook();
	printf("\r\n*** %s (Vektor %lu) ***\r\n",
	       vec <= LAST_VEC && names[vec] ? names[vec] : "?", (unsigned long)vec);

	if (vec == 2 || vec == 3)
	{
		/* Gruppe 0: Statuswort, Zugriffsadresse, Befehlsregister, SR, PC */
		uint16_t fc = rd16(f);
		printf("Zugriff 0x%06lx (%s, FC %u), IR 0x%04x\r\n",
		       (unsigned long)rd32(f + 2), (fc & 0x10) ? "lesen" : "schreiben",
		       fc & 7, rd16(f + 6));
		f += 8;
		a7 += 14;
	}
	else
		a7 += 6;

	printf("PC 0x%06lx  SR 0x%04x  A7 0x%06lx\r\n",
	       (unsigned long)rd32(f + 2), rd16(f), (unsigned long)a7);
	nkc_log_save();
	for (;;)
		;
}


static void **vector(int v)
{
	return (void **)(uintptr_t)(v * 4);
}


void nkc_exc_install(void)
{
	if (installed)
		return;
	for (int v = FIRST_VEC; v <= LAST_VEC; v++)
	{
		old_vec[v] = *vector(v);
		*vector(v) = (void *)entries[v];
	}
	nkc_exc_old_linef = *vector(11);
	*vector(11) = (void *)nkc_exc_linef;
	installed = 1;
	atexit(nkc_exc_restore);
}


void nkc_exc_restore(void)
{
	if (!installed)
		return;
	for (int v = FIRST_VEC; v <= LAST_VEC; v++)
		*vector(v) = old_vec[v];
	*vector(11) = nkc_exc_old_linef;
	installed = 0;
}
