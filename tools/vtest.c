/*
 * vtest.c – Videoram, Seitenwechsel und CLUT prüfen (Fehlersuche: Doom bleibt unter dem
 * Cache-Bitstream schwarz stehen, 05.12.2026).
 *
 * Macht die Zugriffe aus nkc_video.c/i_nkcv.c einzeln nach. Vor jedem Schritt steht eine
 * Zeile auf dem Schirm; hängt die CPU (z. B. ein Buszugriff, der nie quittiert wird), ist
 * die letzte Zeile der Schuldige. Doom zeichnet auf Seite 2/3 (0x880000/0x8C0000); die
 * Konsole bleibt auf Seite 0, nur Schritt 9 zeigt kurz Seite 3.
 *
 *   VTEST       alle Schritte
 *
 * Copyright (C) 2026 Torsten Bülck und Claude – GPL v2 oder neuer (wie Doom8088).
 */
#include <stdint.h>
#include <stdio.h>

#include "nkc/nkc.h"     /* gp_clearscreen */
#include "nkc_exc.h"
#include "nkc_timer.h"

#define NKC_IO(port)  (*(volatile uint8_t *)((0xFFFFFF00UL | (uint32_t)(port)) * 2UL))

#define PORT_GDP_PAGE 0x60
#define PORT_GDP_CMD  0x70          /* Status: Bit 2 = bereit */
#define PORT_CLUT_ADR 0xA4
#define PORT_CLUT_R   0xA5
#define PORT_CLUT_B   0xA6
#define PORT_CLUT_G   0xA7

#define VRAM          0x800000UL
#define PAGE_SIZE     0x40000UL
#define PAGE(n)       (VRAM + (uint32_t)(n) * PAGE_SIZE)

static int step;

static void say(const char *what)
{
	printf("%2d. %s ... ", ++step, what);
}


static void ok(void)
{
	printf("ok\r\n");
}


/* bereit abwarten, aber begrenzt; liefert die Zahl der Runden (oder -1 = nie bereit) */
static int32_t gdp_wait_n(void)
{
	for (int32_t n = 0; n < 2000000; n++)
		if (NKC_IO(PORT_GDP_CMD) & 0x04)
			return n;
	return -1;
}


/* Seite mit Langwörtern füllen (wie clear_page), dann Stichproben vergleichen */
static uint32_t fill_page(int page, uint32_t value)
{
	volatile uint32_t *p = (volatile uint32_t *)PAGE(page);
	for (uint32_t n = PAGE_SIZE / 4; n; n--)
		*p++ = value;
	uint32_t bad = 0;
	p = (volatile uint32_t *)PAGE(page);
	for (uint32_t i = 0; i < PAGE_SIZE / 4; i += 997)
		if (p[i] != value)
			bad++;
	return bad;
}


static void wait_ticks(int32_t t)
{
	int32_t end = nkc_timer_ticks + t;
	for (uint32_t n = 0; n < 50000000UL && nkc_timer_ticks - end < 0; n++)
		;
}


int main(void)
{
	printf("VTEST: Videoram, Seiten, CLUT\r\n");
	nkc_exc_install();

	say("GDP-Status lesen");
	printf("%02x ", NKC_IO(PORT_GDP_CMD));
	ok();

	say("Byte lesen Seite 0 (0x800000)");
	printf("%02x ", *(volatile uint8_t *)PAGE(0));
	ok();

	say("Byte lesen Seite 3 (0x8C0000)");
	printf("%02x ", *(volatile uint8_t *)PAGE(3));
	ok();

	say("Byte schreiben/lesen Seite 3");
	{
		volatile uint8_t *b = (volatile uint8_t *)PAGE(3);
		b[0] = 0x5A;
		b[1] = 0xA5;
		printf("%02x %02x (soll 5a a5) ", b[0], b[1]);
	}
	ok();

	say("Wort/Langwort schreiben/lesen Seite 3");
	{
		volatile uint16_t *w = (volatile uint16_t *)(PAGE(3) + 16);
		volatile uint32_t *l = (volatile uint32_t *)(PAGE(3) + 32);
		*w = 0x1234;
		*l = 0x89ABCDEFUL;
		printf("%04x %08lx ", *w, (unsigned long)*l);
	}
	ok();

	say("Seite 3 loeschen (256 KB Langwoerter)");
	printf("Fehler %lu ", (unsigned long)fill_page(3, 0));
	ok();

	say("Seite 2 loeschen");
	printf("Fehler %lu ", (unsigned long)fill_page(2, 0));
	ok();

	say("Timer an (140 Hz IRQ), Seite 2 und 3 loeschen");
	nkc_timer_start();
	printf("Fehler %lu/", (unsigned long)fill_page(2, 0));
	printf("%lu, Takte %ld ", (unsigned long)fill_page(3, 0), (long)nkc_timer_ticks);
	ok();

	say("GDP bereit abwarten");
	printf("Runden %ld ", (long)gdp_wait_n());
	ok();

	say("CLUT Eintrag 15 schreiben (Grundfarbe)");
	NKC_IO(PORT_CLUT_ADR) = 15;
	NKC_IO(PORT_CLUT_R) = 0x00;
	NKC_IO(PORT_CLUT_G) = 0x60;
	NKC_IO(PORT_CLUT_B) = 0x60;
	ok();

	say("Seite 3 mit Streifen fuellen");
	{
		volatile uint8_t *p = (volatile uint8_t *)PAGE(3);
		for (uint32_t y = 0; y < 256; y++)
			for (uint32_t x = 0; x < 512; x++)
				p[y * 512 + x] = (uint8_t)((((x >> 5) + (y >> 4)) & 15) << 4);
	}
	ok();

	say("Seite 3 anzeigen (2 s), dann zurueck auf 0");
	printf("\r\n");
	gdp_wait_n();
	NKC_IO(PORT_GDP_PAGE) = (0 << 6) | (3 << 4);
	wait_ticks(2 * NKC_TIMER_HZ);
	gdp_wait_n();
	NKC_IO(PORT_GDP_PAGE) = 0;
	printf("    zurueck ");
	ok();

	/* gp_clearscreen löscht auch die Zeilen davor: Bleibt der Schirm danach leer, hing
	 * es in gp_clearscreen selbst. Vorher auf eine Taste warten (Foto). */
	printf("Taste druecken (Schirm wird geloescht) ");
	while (NKC_IO(0x68) & 0x80)
		;
	(void)NKC_IO(0x69);
	printf("\r\n");
	say("wie Doom: gp_clearscreen, sofort Seite 2/3 loeschen");
	gp_clearscreen();
	printf("%2d. nach gp_clearscreen: Seite 2/3 sofort loeschen ... ", step);
	{
		uint32_t b2 = fill_page(2, 0), b3 = fill_page(3, 0);
		printf("Fehler %lu/%lu, GDP-Runden %ld ",
		       (unsigned long)b2, (unsigned long)b3, (long)gdp_wait_n());
	}
	ok();

	nkc_timer_stop();
	nkc_exc_restore();
	printf("VTEST fertig\r\n");
	return 0;
}
