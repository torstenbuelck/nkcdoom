/*
 * jados.h – Dateizugriffe über JADOS-Traps (trap #6) mit vollständiger Registerliste.
 *
 * Die Wrapper in nkc_common/nkc/nkc.h geben zu wenige Register als verändert an.
 * Gemessen (tools/rtest.c -R, JADOS 3.50 von SD, Emulation): **SETREC löscht das untere
 * Wort von D6** (Handbuch: „Zerstörte Reg.: keine“). Hielt gcc den FCB-Zeiger in D6, bekamen
 * SETDTA/READREC danach einen falschen FCB → „READREC … Fehler 255“, je nach
 * Registerverteilung (Doom am echten NKC 02.12.2026).
 * Die JADOS-Fassung am echten NKC kann andere Register verändern als die der Emulation
 * (DOOM.68K auf Y: nach einem Lauf beschädigt, 02.12.2026; Verdacht: FILESAVE in
 * nkc_log.c mit FCB-Zeiger in D2). Deshalb rettet jados_trap D2–D6 und A2–A6 selbst
 * (A6 zerstört JADOS sicher, siehe crt0.c); als verändert gelten nur D0, D1, D7, A0, A1
 * und der Speicher (der Trap schreibt an die Transferadresse).
 *
 * Trapnummern (Handbuch JADOS 3.50, Teil 6): 14 CLOSE, 16 CREATE, 17 ERASE, 18 FILLFCB,
 * 19 OPEN, 20 READREC, 22 SETDTA, 23 WRITEREC, 11 UPPERCAS, 93 SETREC. FILLFCB wandelt wie
 * jd_fillfcb den Namen vorher in Großbuchstaben (an Ort und Stelle).
 *
 * Copyright (C) 2026 Torsten Bülck und Claude – GPL v2 oder neuer (wie Doom8088).
 */
#ifndef NKC_JADOS_H
#define NKC_JADOS_H

#include <stdint.h>

#include "nkc/nkc.h"     /* jdfcb_t */

static inline __attribute__((always_inline))
uint8_t jados_trap(uint32_t fn, void *a1, const void *a0, uint32_t d1)
{
	register uint32_t    r_d0 __asm__("d0");
	register uint32_t    r_d1 __asm__("d1") = d1;
	register uint32_t    r_d7 __asm__("d7") = fn;
	register const void *r_a0 __asm__("a0") = a0;
	register void       *r_a1 __asm__("a1") = a1;
	__asm__ volatile (
		"movem.l %%d2-%%d6/%%a2-%%a6,-(%%sp)\n\t"
		"trap #6\n\t"
		"movem.l (%%sp)+,%%d2-%%d6/%%a2-%%a6"
		: "=d"(r_d0), "+d"(r_d1), "+d"(r_d7), "+a"(r_a0), "+a"(r_a1)
		:
		: "cc", "memory");
	return (uint8_t)r_d0;
}

static inline uint8_t jados_fillfcb(jdfcb_t *f, char *name)
{
	jados_trap(11, f, name, 0);           /* UPPERCAS */
	return jados_trap(18, f, name, 0);
}
static inline uint8_t jados_open(jdfcb_t *f)     { return jados_trap(19, f, 0, 0); }
static inline uint8_t jados_create(jdfcb_t *f)   { return jados_trap(16, f, 0, 0); }
static inline uint8_t jados_erase(jdfcb_t *f)    { return jados_trap(17, f, 0, 0); }
static inline uint8_t jados_close(jdfcb_t *f)    { return jados_trap(14, f, 0, 0); }
static inline uint8_t jados_readrec(jdfcb_t *f)  { return jados_trap(20, f, 0, 0); }
static inline uint8_t jados_writerec(jdfcb_t *f) { return jados_trap(23, f, 0, 0); }
static inline void    jados_setdta(jdfcb_t *f, void *buf) { jados_trap(22, f, buf, 0); }
static inline uint8_t jados_setrec(jdfcb_t *f, uint16_t sector) { return jados_trap(93, f, 0, sector); }

#endif
