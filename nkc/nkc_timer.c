/*
 * nkc_timer.c – 140-Hz-Takt über den FPGA-Timer des Tang-Nano-SoC (Interrupt).
 *
 * Timer.vhd (Ports 0xF4–0xF6), Takt 1 MHz, zählt abwärts; bei 0 wird der Nachladewert
 * geladen (Periode = Nachladewert + 1 µs) und TOVF (Bit 6 von CTRL) gesetzt. Mit IE
 * (Bit 7) entsteht daraus der Interrupt Level 5, Autovektor 29 (0x74). Den Level teilen
 * sich Timer, serielle Schnittstelle und I²C (nkc_gowin_top_tg68_40MHz.vhd). TOVF löscht
 * nur ein Schreiben von CTRL.
 *
 * Unser Einsprung prüft TOVF: gesetzt → CTRL neu schreiben (löscht TOVF), weiter; sonst
 * zum alten Vektor (Grundprogramm, serielle Schnittstelle).
 *
 * Zwei Betriebsarten (nkc_timer_samples):
 *  - Takt: Periode 7140 µs (140,06 Hz), je Interrupt ein Doom-Takt.
 *  - Abtasten (digitale Soundeffekte): Periode 84 µs (11905 Hz); je Interrupt ein Wert
 *    aus nkc_snd_ptr über die Tabelle nkc_snd_tab (je Wert 4 Byte: Lautstärke A, B, C)
 *    in die AY-Register 8, 9, 10; jeder 85. Interrupt ist ein Doom-Takt (85 · 84 µs =
 *    7140 µs). Der Einsprung ist dafür ganz in Assembler.
 * 140 Hz wie die Atari-Fassung: Doom-Zeit = Takte / 4 (35 Hz), PC-Ton je Takt ein Wert.
 *
 * Copyright (C) 2026 Torsten Bülck und Claude
 *
 * This program is free software; you can redistribute it and/or modify it under the
 * terms of the GNU General Public License as published by the Free Software Foundation;
 * either version 2 of the License, or (at your option) any later version.
 */
#include <stdint.h>

#include "nkc_timer.h"
#ifdef PROFILE
#include "nkc_prof.h"
#define STR_(x) #x
#define STR(x)  STR_(x)
#endif

#define NKC_IO(port)  (*(volatile uint8_t *)((0xFFFFFF00UL | (uint32_t)(port)) * 2UL))

#define PORT_T_CTRL   0xF4
#define PORT_T_HI     0xF5
#define PORT_T_LO     0xF6

#define CTRL_RUN      0x01
#define CTRL_WR_BOTH  0x04          /* Schreibmodus 2: Zähler und Nachladewert */
#define CTRL_TOVF     0x40
#define CTRL_IE       0x80
#define CTRL_ON       (CTRL_IE | CTRL_RUN)   /* Schreibmodus 0, TOVF = 0 */

#define TICK_US       7140UL                 /* Doom-Takt: 140,06 Hz */
#define SAMPLE_US     84UL                   /* Abtasttakt: 11905 Hz */
#define SAMPLE_SUB    (TICK_US / SAMPLE_US)  /* 85 Abtastwerte je Takt */

#define VEC_LEVEL5    29

volatile int32_t nkc_timer_ticks;
void (*nkc_timer_callback)(void);

/* Abtasten: aktueller und Endzeiger des Effekts (vorzeichenlos 8 Bit), Tabelle 256 × 4 Byte */
const uint8_t * volatile nkc_snd_ptr;
const uint8_t * volatile nkc_snd_end;
const uint8_t * volatile nkc_snd_tab;

void *nkc_timer_old_vec;
volatile uint16_t nkc_timer_sub = 1;        /* Interrupts bis zum nächsten Takt */
volatile uint16_t nkc_timer_nsub = 1;       /* Interrupts je Takt (1 oder SAMPLE_SUB) */
static uint16_t period_us = TICK_US;        /* Periode eines Interrupts */
static uint16_t old_sr;
static int running;

void nkc_timer_isr(void);

/*
 * Ports über den absoluten Kurzweg: (0xFFFFFF00 | Port) · 2, also CTRL 0xF4 → 0xFFFFFFE8,
 * AY-Register 0x50 → 0xFFFFFEA0, AY-Daten 0x51 → 0xFFFFFEA2.
 * Der Abtastteil braucht nur d0/a0; den Doom-Takt (C) gibt es nur jeden SAMPLE_SUB-ten Mal.
 */
__asm__(
	"	.text\n"
	"	.even\n"
	"nkc_timer_isr:\n"
	"	btst #6,0xFFFFFFE8\n"              /* TOVF? */
#ifdef PROFILE
	"	beq.w 9f\n"                        /* Profiler-Block dazwischen: zu weit für .s */
#else
	"	beq.s 9f\n"
#endif
	"	move.b #0x81,0xFFFFFFE8\n"         /* CTRL_ON: löscht TOVF */
	"	move.l %a0,-(%sp)\n"
#ifdef PROFILE
	/* Profiler: unterbrochenen PC zählen (Rahmen: SR, PC – auch beim 68020 vorn;
	 * davor liegen a0 und d0) */
	"	tst.b nkc_prof_on\n"
	"	beq.s 6f\n"
	"	move.l %d0,-(%sp)\n"
	"	move.l 10(%sp),%d0\n"
	"	sub.l #" STR(NKC_PROF_BASE) ",%d0\n"
	"	cmp.l #" STR(NKC_PROF_BYTES) ",%d0\n"
	"	bcc.s 5f\n"
	"	lsr.l #1,%d0\n"                    /* je 8 Byte Code ein Zähler zu 4 Byte */
	"	and.l #-4,%d0\n"
	"	lea nkc_prof_hist,%a0\n"
	"	addq.l #1,0(%a0,%d0.l)\n"
	"	move.l (%sp)+,%d0\n"
	"	bra.s 6f\n"
	"5:	addq.l #1,nkc_prof_other\n"
	"	move.l (%sp)+,%d0\n"
	"6:\n"
#endif
	"	move.l nkc_snd_ptr,%a0\n"
	"	cmpa.l nkc_snd_end,%a0\n"
	"	bcc.s 2f\n"                        /* kein Effekt (oder zu Ende) */
	"	move.l %d0,-(%sp)\n"
	"	moveq #0,%d0\n"
	"	move.b (%a0)+,%d0\n"
	"	move.l %a0,nkc_snd_ptr\n"
	"	lsl.w #2,%d0\n"
	"	move.l nkc_snd_tab,%a0\n"
	"	adda.w %d0,%a0\n"
	"	move.b #8,0xFFFFFEA0\n"
	"	move.b (%a0)+,0xFFFFFEA2\n"
	"	move.b #9,0xFFFFFEA0\n"
	"	move.b (%a0)+,0xFFFFFEA2\n"
	"	move.b #10,0xFFFFFEA0\n"
	"	move.b (%a0),0xFFFFFEA2\n"
	"	move.l (%sp)+,%d0\n"
	"2:	move.l (%sp)+,%a0\n"
	"	subq.w #1,nkc_timer_sub\n"
	"	bne.s 3f\n"
	"	move.w nkc_timer_nsub,nkc_timer_sub\n"
	"	movem.l %d0-%d1/%a0-%a1,-(%sp)\n"
	"	jsr nkc_timer_tick\n"
	"	movem.l (%sp)+,%d0-%d1/%a0-%a1\n"
	"3:	rte\n"
	"9:	move.l nkc_timer_old_vec,-(%sp)\n"   /* nicht vom Timer: alter Vektor */
	"	rts\n"
);


void nkc_timer_tick(void) __attribute__((used));

void nkc_timer_tick(void)
{
	nkc_timer_ticks++;
	if (nkc_timer_callback)
		nkc_timer_callback();
}


static uint16_t get_sr(void)
{
	uint16_t sr;
	__asm__ volatile ("move.w %%sr,%0" : "=d"(sr));
	return sr;
}


static void set_sr(uint16_t sr)
{
	__asm__ volatile ("move.w %0,%%sr" : : "d"(sr) : "cc");
}


uint16_t nkc_irq_off(void)
{
	uint16_t sr = get_sr();
	set_sr(sr | 0x0700);
	return sr;
}


void nkc_irq_restore(uint16_t sr)
{
	set_sr(sr);
}


/* Timer anhalten, Periode setzen, wieder starten (Interrupts gesperrt) */
static void set_period(uint16_t us, uint16_t nsub)
{
	uint16_t reload = us - 1;
	NKC_IO(PORT_T_CTRL) = CTRL_WR_BOTH;       /* anhalten, beide Register schreiben */
	NKC_IO(PORT_T_HI) = (uint8_t)(reload >> 8);
	NKC_IO(PORT_T_LO) = (uint8_t)reload;
	period_us = us;
	nkc_timer_nsub = nsub;
	nkc_timer_sub = nsub;
	NKC_IO(PORT_T_CTRL) = CTRL_ON;
}


void nkc_timer_start(void)
{
	if (running)
		return;
	void **vec = (void **)(VEC_LEVEL5 * 4);

	uint16_t sr = nkc_irq_off();
	old_sr = sr;
	nkc_snd_ptr = nkc_snd_end = 0;
	nkc_timer_old_vec = *vec;
	*vec = (void *)nkc_timer_isr;
	set_period(TICK_US, 1);
	running = 1;
	/* Interruptmaske auf höchstens 4, damit Level 5 durchkommt */
	if ((sr & 0x0700) > 0x0400)
		sr = (uint16_t)((sr & ~0x0700) | 0x0400);
	nkc_irq_restore(sr);
}


/*
 * Abtasttakt ein (11905 Hz) oder aus (nur Doom-Takt). Der angefangene Takt geht dabei
 * verloren (höchstens 7 ms, einmalig); nkc_timer_us läuft trotzdem nie rückwärts.
 */
void nkc_timer_samples(int on)
{
	if (!running)
		return;
	uint16_t sr = nkc_irq_off();
	nkc_snd_ptr = nkc_snd_end = 0;
	if (on)
		set_period(SAMPLE_US, SAMPLE_SUB);
	else
		set_period(TICK_US, 1);
	nkc_irq_restore(sr);
}


void nkc_timer_stop(void)
{
	if (!running)
		return;
	nkc_irq_off();
	NKC_IO(PORT_T_CTRL) = 0;                  /* anhalten, kein Interrupt, TOVF = 0 */
	*(void **)(VEC_LEVEL5 * 4) = nkc_timer_old_vec;
	nkc_snd_ptr = nkc_snd_end = 0;
	running = 0;
	nkc_irq_restore(old_sr);
}


/*
 * Laufende Zeit in µs (für Messungen; läuft nach 71 Minuten über). Takte · 7140 µs +
 * abgelaufene Interrupts im Takt · Periode + abgelaufener Teil der Periode aus dem Zähler
 * (0xF5/0xF6, zählt abwärts). Ändert sich das obere Byte zwischen den Zugriffen, wird neu
 * gelesen; ebenso, wenn ein Interrupt dazwischen kam. Zwischen Überlauf (Zähler neu
 * geladen) und Interrupt sähe die Zeit kurz eine Periode zu früh aus; deshalb läuft sie
 * nie rückwärts (höchstens kurz still). In der Emulation kann das nach Hängern des Hosts
 * länger dauern.
 */
uint32_t nkc_timer_us(void)
{
	int32_t t;
	uint16_t c, sub, nsub, per;
	static uint32_t last;
	do
	{
		t = nkc_timer_ticks;
		sub = nkc_timer_sub;
		nsub = nkc_timer_nsub;
		per = period_us;
		uint8_t hi = NKC_IO(PORT_T_HI);
		uint8_t lo = NKC_IO(PORT_T_LO);
		uint8_t hi2 = NKC_IO(PORT_T_HI);
		if (hi2 != hi)
		{
			lo = NKC_IO(PORT_T_LO);
			hi = hi2;
		}
		c = (uint16_t)((hi << 8) | lo);
	} while (t != nkc_timer_ticks || sub != nkc_timer_sub);

	if (c > per - 1)
		c = per - 1;
	uint32_t us = (uint32_t)t * TICK_US + (uint32_t)(nsub - sub) * per + (per - 1 - c);
	if ((int32_t)(us - last) < 0)
		us = last;
	last = us;
	return us;
}


uint16_t nkc_timer_sr(void)
{
	return get_sr();
}
