/*
 * nkc_video.c – Videoram, Seiten und CLUT der Farb-GDP des NKC.
 *
 * Videoram der FPGA-GDP (Tang-Nano-SoC; Emulation memmap.h/gdp64.c, VHDL gdp_video.vhd):
 *   0x800000 + Seite·0x40000 + Zeile·512 + x, ein Byte je Pixel. Im 16-Farben-Modus
 *   (Reg. 15 Bit 0 = 0, nach dem Einschalten) 512×256, das obere Halbbyte ist der
 *   CLUT-Index. Die oberste Bildschirmzeile liegt an der höchsten Zeilenadresse (255).
 *   Port 0x60: Bit 7–6 Schreibseite der GDP, Bit 5–4 angezeigte Seite.
 *   CLUT: 0xA4 Index, 0xA5 Rot, 0xA7 Grün, 0xA6 Blau (übernimmt, Index + 1).
 *
 * Der Hardscroll der Konsole (Port 0x61) gilt auch für die Doom-Seiten; deshalb wird
 * beim Start der Bildschirm über das Grundprogramm gelöscht (setzt ihn auf 0).
 * Doom zeigt abwechselnd Seite 2 und 3; 0 und 1 bleiben der Konsole (Grundprogramm).
 * Beim Ende bekommen die CLUT-Einträge 0–15 (mit 8 bpp alle 256) die Grundfarben des FPGA
 * zurück (fest, siehe default_clut), Reg. 15 seinen alten Wert, und das Grundprogramm löscht
 * den Bildschirm und setzt seine Seiten neu.
 *
 * Copyright (C) 2026 Torsten Bülck und Claude
 *
 * This program is free software; you can redistribute it and/or modify it under the
 * terms of the GNU General Public License as published by the Free Software Foundation;
 * either version 2 of the License, or (at your option) any later version.
 */
#include <stdint.h>

#include "nkc_video.h"
#include "nkc/nkc.h"     /* gp_clearscreen */
#include "nkc_log.h"

/* I/O des 68000 im NKC: (0xFFFFFF00 | Port) · 2 */
#define NKC_IO(port)  (*(volatile uint8_t *)((0xFFFFFF00UL | (uint32_t)(port)) * 2UL))

#define PORT_GDP_PAGE 0x60
#define PORT_GDP_CMD  0x70          /* Status: Bit 2 = bereit */
#define PORT_CLUT_ADR 0xA4
#define PORT_CLUT_R   0xA5
#define PORT_CLUT_B   0xA6
#define PORT_CLUT_G   0xA7

static int active;

/* Grundfarben der CLUT, wie sie das FPGA beim Laden setzt (reset_f in gdp_clut_256_24.vhd).
 * Beim Ende werden sie geschrieben, nicht vorher gelesene Werte: Am echten NKC blieb der
 * Schirm nach F10 schwarz, auch nach RESET (der setzt die CLUT nicht zurück), 02.12.2026 –
 * vermutlich liefert das Lesen der CLUT dort nicht die Farben (in der Emulation geht es).
 * Im 16-Farben-Betrieb nur 0–15, mit 8 bpp (/MIX) alle 256. */
#include "nkc_clut_default.h"

/*
 * 8 bpp bei 512×256 (Andis 68020-Bitstream 08ed29c, 22.12.2026; Emulator 2052d77, docs/gdp64k.md):
 * Reg. 15 (Port 0x7F) Bit 2 = ExtMode, dann Bit 0 = 512 Zeilen, Bit 1 = 8 bit/Pixel; Bit 7
 * Kantenglättung. 0x06 = 512×256 mit 256 Farben, gleiche Lage im Videoram wie 16 Farben, nur
 * ist das ganze Byte der CLUT-Index.
 *
 * Erkennung (ohne Schalter, /NOMIX schaltet ab): 0x06 schreiben, dann ein anderes Register mit
 * 0x5A beschreiben (CLUT-Adresse, wird danach ohnehin gesetzt) und Reg. 15 zurücklesen. Nur wenn
 * 0x06 zurückkommt, gilt 8 bpp – liefert ein alter Stream beim Lesen nur den letzten Buswert
 * (so die 9-Bit-CLUT, 04.12.2026), käme 0x5A. Ältere Streams verstehen Reg. 15 als Bit 0 =
 * 512×512/256 Farben, Bit 1 = Kantenglättung; 0x06 ist dort harmlos (16 Farben). Danach und beim
 * Ende wird fest 0x00 geschrieben (wie Mondbuggy), nie ein gelesener Wert.
 */
#define PORT_GDP_REG15 0x7F
#define REG15_8BPP     0x06
#define REG15_PLAIN    0x00

static int bpp8, tried8, was8;
static uint8_t reg15_before, reg15_after;

static void gdp_wait(void)
{
	while (!(NKC_IO(PORT_GDP_CMD) & 0x04))
		;
}


static void set_pages(int write_page, int show_page)
{
	gdp_wait();
	NKC_IO(PORT_GDP_PAGE) = (uint8_t)(((write_page & 3) << 6) | ((show_page & 3) << 4));
}


static void clear_page(int page)
{
	uint32_t *p = (uint32_t *)nkc_video_page(page);
	for (uint32_t n = NKC_VRAM_LINE * NKC_VRAM_LINES / 4; n; n--)
		*p++ = 0;
}


/* Ältere Bitstreams (Tang Nano des Nutzers, 04.12.2026) kennen nur die 9-Bit-CLUT: 0xA7
 * wirkt nicht, 24-Bit-Werte werden als 9 Bit übernommen (die Grundfarben ergaben dort
 * Grün und Dunkelgelb schwarz, Gelb dunkelrot), und Lesen liefert nicht die CLUT.
 * nkc_video_init erkennt das durch Zurücklesen. */
static int clut_9bit;

static void clut_write(int index, uint8_t r, uint8_t g, uint8_t b)
{
	NKC_IO(PORT_CLUT_ADR) = (uint8_t)index;
	if (clut_9bit) {
		/* 0xA5 Bit 0 = R2, 0xA6 = R1 R0 G2 G1 G0 B2 B1 B0 (übernimmt) */
		r >>= 5; g >>= 5; b >>= 5;
		NKC_IO(PORT_CLUT_R) = r >> 2;
		NKC_IO(PORT_CLUT_B) = (uint8_t)(((r & 3) << 6) | (g << 3) | b);
		return;
	}
	NKC_IO(PORT_CLUT_R) = r;
	NKC_IO(PORT_CLUT_G) = g;
	NKC_IO(PORT_CLUT_B) = b;
}


/* Grundfarben mit 24 Bit schreiben und zurücklesen; weicht etwas ab, gilt die CLUT als
 * 9-Bit-CLUT und die Grundfarben werden so neu geschrieben. */
static void clut_detect(void)
{
	int ok = 1;
	gdp_wait();
	clut_9bit = 0;
	for (int i = 0; i < 16; i++)
		clut_write(i, default_clut[i][0], default_clut[i][1], default_clut[i][2]);
	for (int i = 0; i < 16 && ok; i++) {
		NKC_IO(PORT_CLUT_ADR) = (uint8_t)i;
		ok = NKC_IO(PORT_CLUT_R) == default_clut[i][0]
		  && NKC_IO(PORT_CLUT_G) == default_clut[i][1]
		  && NKC_IO(PORT_CLUT_B) == default_clut[i][2];
	}
	if (ok)
		return;
	clut_9bit = 1;
	for (int i = 0; i < 16; i++)
		clut_write(i, default_clut[i][0], default_clut[i][1], default_clut[i][2]);
}


int nkc_video_clut_9bit(void)
{
	return clut_9bit;
}


int nkc_video_init(int want_8bpp)
{
	/* Die Konsole scrollt per Hardscroll (Port 0x61); der gilt für jede angezeigte
	 * Seite. Bildschirm löschen über das Grundprogramm setzt ihn zurück und hält
	 * dessen Zustand stimmig (wie in Mondbuggy). */
	gp_clearscreen();
	clut_detect();
	if (want_8bpp && !clut_9bit)
	{
		reg15_before = NKC_IO(PORT_GDP_REG15);
		gdp_wait();
		NKC_IO(PORT_GDP_REG15) = REG15_8BPP;
		NKC_IO(PORT_CLUT_ADR) = 0x5A;          /* anderer Wert auf dem Bus */
		reg15_after = NKC_IO(PORT_GDP_REG15);
		tried8 = 1;
		if (reg15_after == REG15_8BPP)
			bpp8 = was8 = 1;
		else
		{
			gdp_wait();
			NKC_IO(PORT_GDP_REG15) = REG15_PLAIN;
		}
		nkc_log_only("Grafik: %s, Reg. 15 vorher 0x%02X, nach 0x%02X liest 0x%02X\r\n",
		             bpp8 ? "8 bpp" : "16 Farben", reg15_before, REG15_8BPP, reg15_after);
	}
	clear_page(NKC_PAGE_A);
	clear_page(NKC_PAGE_B);
	active = 1;
	return bpp8;
}


/* Reg. 15 und Grundfarben zurück (Ende, Ausnahme); danach zeichnet das GP wieder 16 Farben */
static void mode_restore(void)
{
	if (bpp8)
	{
		gdp_wait();
		NKC_IO(PORT_GDP_REG15) = REG15_PLAIN;
	}
	for (int i = 0; i < (bpp8 ? 256 : 16); i++)
		clut_write(i, default_clut[i][0], default_clut[i][1], default_clut[i][2]);
	bpp8 = 0;
}


/* bei einer Ausnahme (nkc_exc_add): Anzeige auf die Konsole, Modus und Farben zurück */
void nkc_video_emergency(void)
{
	if (!active)
		return;
	active = 0;
	set_pages(0, 0);
	mode_restore();
}


void nkc_video_report(void)
{
	if (clut_9bit)
		nkc_log_printf("CLUT: nur 9 Bit (aelterer Bitstream)\r\n");
	if (tried8)
		nkc_log_printf("Grafik: %s (Reg. 15 vorher 0x%02X, liest 0x%02X, soll 0x%02X)\r\n",
		               was8 ? "8 bpp, Mischfarben" : "16 Farben, Raster",
		               reg15_before, reg15_after, REG15_8BPP);
}


void nkc_video_shutdown(void)
{
	if (!active)
		return;
	active = 0;
	set_pages(0, 0);
	mode_restore();
	gp_clearscreen();                  /* Grundprogramm setzt seine Seiten wieder auf */
}


void nkc_video_show(int page)
{
	if (active)
		set_pages(0, page);
}


/* Nur während Doom angezeigt wird, damit nach dem Ende die Konsolenfarben bleiben */
void nkc_video_setrgb(int index, uint8_t r, uint8_t g, uint8_t b)
{
	if (active)
		clut_write(index & (bpp8 ? 255 : 15), r, g, b);
}
