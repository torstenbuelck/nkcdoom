/*
 * ttest.c – Timer und GDP-Status prüfen (Fehlersuche: Doom hängt unter einem Bitstream).
 *
 *   TTEST       1. Register lesen (SR, Vektor 29, Timer-Ports, GDP-Status)
 *               2. Timer ohne Interrupt: zählt der Zähler, kommt TOVF?
 *               3. Timer mit Interrupt wie Doom (nkc_timer.c, 140 Hz): steigen die Takte?
 *               4. GDP-Status (Port 0x70): wie oft ist Bit 2 (bereit) gesetzt?
 *
 * Alle Schleifen sind über Durchläufe begrenzt, nicht über den Timer: Das Programm endet
 * auch, wenn der Timer steht. Die Tastatur bleibt im ASCII-Modus.
 *
 * Copyright (C) 2026 Torsten Bülck und Claude – GPL v2 oder neuer (wie Doom8088).
 */
#include <stdint.h>
#include <stdio.h>

#include "nkc_exc.h"
#include "nkc_timer.h"

#define NKC_IO(port)  (*(volatile uint8_t *)((0xFFFFFF00UL | (uint32_t)(port)) * 2UL))

#define PORT_T_CTRL   0xF4
#define PORT_T_HI     0xF5
#define PORT_T_LO     0xF6
#define PORT_GDP_CMD  0x70

#define RELOAD        (1000000UL / NKC_TIMER_HZ - 1)

static volatile uint32_t sink;

static void delay(uint32_t n)
{
	for (uint32_t i = 0; i < n; i++)
		sink += i;
}


static uint16_t counter(void)
{
	uint8_t hi = NKC_IO(PORT_T_HI);
	uint8_t lo = NKC_IO(PORT_T_LO);
	return (uint16_t)((hi << 8) | lo);
}


int main(void)
{
	printf("TTEST: Timer und GDP-Status\r\n");
	nkc_exc_install();

	/* 1. Ausgangslage */
	printf("1. SR %04x, Vektor 29 (0x74) = %08lx\r\n", nkc_timer_sr(),
	       (unsigned long)*(void * volatile *)0x74);
	printf("   Timer CTRL %02x, Zaehler %04x, GDP-Status %02x\r\n",
	       NKC_IO(PORT_T_CTRL), counter(), NKC_IO(PORT_GDP_CMD));

	/* 2. ohne Interrupt: Lauf, Schreibmodus 2 (Zähler und Nachladewert), dann Lauf */
	uint16_t sr = nkc_irq_off();
	NKC_IO(PORT_T_CTRL) = 0x04;
	NKC_IO(PORT_T_HI) = (uint8_t)(RELOAD >> 8);
	NKC_IO(PORT_T_LO) = (uint8_t)RELOAD;
	NKC_IO(PORT_T_CTRL) = 0x01;
	nkc_irq_restore(sr);

	uint16_t c0 = counter(), cmin = 0xFFFF, cmax = 0;
	uint32_t changes = 0, tovf = 0;
	uint16_t last = c0;
	for (uint32_t i = 0; i < 200000; i++)
	{
		uint16_t c = counter();
		if (c != last)
			changes++;
		last = c;
		if (c < cmin) cmin = c;
		if (c > cmax) cmax = c;
		if (NKC_IO(PORT_T_CTRL) & 0x40)
		{
			tovf++;
			NKC_IO(PORT_T_CTRL) = 0x01;      /* TOVF löschen */
		}
	}
	NKC_IO(PORT_T_CTRL) = 0;
	printf("2. ohne IRQ: 200000 Runden, Zaehler %04x..%04x (Start %04x), %lu Wechsel, "
	       "TOVF %lu mal\r\n", cmin, cmax, c0, (unsigned long)changes, (unsigned long)tovf);

	/* 3. mit Interrupt wie Doom */
	nkc_timer_start();
	printf("3. mit IRQ: SR %04x, Vektor 29 = %08lx\r\n", nkc_timer_sr(),
	       (unsigned long)*(void * volatile *)0x74);
	for (int k = 0; k < 6; k++)
	{
		delay(300000);
		printf("   Takte %ld, us %lu, CTRL %02x\r\n", (long)nkc_timer_ticks,
		       (unsigned long)nkc_timer_us(), NKC_IO(PORT_T_CTRL));
	}
	nkc_timer_stop();
	printf("   gestoppt, Vektor 29 = %08lx\r\n", (unsigned long)*(void * volatile *)0x74);

	/* 4. GDP-Status */
	uint32_t ready = 0;
	uint8_t seen_or = 0, seen_and = 0xFF;
	for (uint32_t i = 0; i < 100000; i++)
	{
		uint8_t s = NKC_IO(PORT_GDP_CMD);
		if (s & 0x04)
			ready++;
		seen_or |= s;
		seen_and &= s;
	}
	printf("4. GDP-Status: 100000 Lesungen, bereit %lu, ODER %02x, UND %02x\r\n",
	       (unsigned long)ready, seen_or, seen_and);

	nkc_exc_restore();
	printf("TTEST fertig\r\n");
	return 0;
}
