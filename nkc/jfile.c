/*
 * jfile.c – Eine Datei (das WAD) über JADOS lesen: öffnen, positionieren, lesen.
 *
 * Das WAD darf in Teilen vorliegen: Fehlt NAME.WAD, werden NAME.W00, NAME.W01 … geöffnet
 * und als eine Datei gelesen (MCOPY der MTools stürzt bei Dateien über ~1,4 MB ab, also
 * mehr als der freie Speicher). Alle Teile außer dem letzten müssen ganze Sektoren
 * (Vielfache von 1024 Byte) groß sein; `make karte` teilt in Stücke zu 512 KB.
 *
 * JADOS liest nur ganze Sektoren zu 1024 Byte (Handbuch JADOS 3.50, Teil 6):
 *   SETREC  (Trap 93) setzt die logische Sektornummer. READREC erhöht sie *vor* dem
 *           Zugriff; nach SETREC(k) liest READREC also Sektor k (von 0 gezählt).
 *   READREC (Trap 20) liest einen Sektor an die Transferadresse (SETDTA, Trap 22) und
 *           erhöht die Transferadresse um 1024.
 * Ganze Sektoren gehen direkt ans Ziel, angeschnittene über einen Sektorpuffer, der
 * zugleich als Ein-Sektor-Cache dient (Doom liest oft kleine Stücke hintereinander).
 *
 * Copyright (C) 2026 Torsten Bülck und Claude
 *
 * This program is free software; you can redistribute it and/or modify it under the
 * terms of the GNU General Public License as published by the Free Software Foundation;
 * either version 2 of the License, or (at your option) any later version.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "nkc/nkc.h"
#include "jados.h"

#define SEC JD_BLOCKSIZE

void I_Error(const char *error, ...);

#define MAX_PARTS 16

static jdfcb_t fcb[MAX_PARTS] __attribute__((aligned(4)));
static char names[MAX_PARTS][16];      /* für Fehlermeldungen */
static uint16_t first[MAX_PARTS + 1];    /* erster Sektor jedes Teils, dahinter Ende */
static int parts;
static uint8_t secbuf[SEC] __attribute__((aligned(4)));
static int32_t cached = -1;          /* Sektor in secbuf, -1 = keiner */
static uint32_t filepos;
static int isopen;


static int open_part(const char *name)
{
	char n[32];
	strncpy(n, name, sizeof(n) - 1);
	n[sizeof(n) - 1] = 0;
	jdfcb_t *f = &fcb[parts];
	if (jados_fillfcb(f, n) != 0 || jados_open(f) != 0)
		return 0;
	strncpy(names[parts], n, sizeof(names[0]) - 1);
	first[parts + 1] = first[parts] + f->length;
	parts++;
	return 1;
}


FILE *jfile_open(const char *name)
{
	parts = 0;
	first[0] = 0;
	if (!open_part(name))
	{
		/* Teile NAME.W00, NAME.W01 … */
		char n[32];
		strncpy(n, name, sizeof(n) - 5);
		n[sizeof(n) - 5] = 0;
		char *dot = strrchr(n, '.');
		if (!dot)
			dot = n + strlen(n);
		while (parts < MAX_PARTS)
		{
			sprintf(dot, ".W%02d", parts);
			if (!open_part(n))
				break;
		}
		if (parts == 0)
			return NULL;
		printf("\t%s in %d Teilen (%u KB)\r\n", name, parts, (unsigned)first[parts]);
	}
	isopen = 1;
	cached = -1;
	filepos = 0;
	return (FILE *)&fcb[0];
}


int jfile_seek(FILE *fp, uint32_t pos)
{
	(void)fp;
	filepos = pos;
	return 0;
}


/* Lesefehler: FCB, Ziel und Stapelzeiger zeigen (Fehlersuche) */
static void report(const char *what, int p, uint16_t s, uint8_t r, const void *d)
{
	register uint32_t sp __asm__("sp");
	const uint8_t *b = (const uint8_t *)&fcb[p];
	printf("jfile: %s Sektor %u (Teil %d %s): Fehler %u, FCB 0x%06lx, Ziel 0x%06lx, SP 0x%06lx\r\n",
	       what, s, p, names[p], r, (unsigned long)b, (unsigned long)d, (unsigned long)sp);
	for (int i = 0; i < 48; i++)
		printf("%02x%s", b[i], (i % 16) == 15 ? "\r\n" : " ");
}


/* n Sektoren ab s von Teil p nach d; 0 = gut, sonst Fehlercode */
static uint8_t read_part(int p, uint16_t s, uint16_t n, uint8_t *d)
{
	jdfcb_t *f = &fcb[p];
	uint8_t r = jados_setrec(f, s);
	if (r != 0)
	{
		report("SETREC", p, s, r, d);
		return r;
	}
	jados_setdta(f, d);
	for (uint16_t i = 0; i < n; i++, s++)
	{
		r = jados_readrec(f);
		/* 1 = Dateiende: beim letzten Sektor des Teils kein Fehler */
		if (r != 0 && !(r == 1 && s + 1u == f->length))
		{
			report("READREC", p, s, r, d + (uint32_t)i * SEC);
			return r;
		}
	}
	return 0;
}


/* count Sektoren ab sector (über alle Teile gezählt) nach dest */
static void read_sectors(void *dest, uint16_t sector, uint16_t count)
{
	uint8_t *d = dest;
	while (count)
	{
		int p = 0;
		while (p < parts - 1 && sector >= first[p + 1])
			p++;
		uint16_t s = sector - first[p];
		uint16_t n = first[p + 1] - sector;      /* Sektoren bis zum Ende des Teils */
		if (n == 0 || p >= parts)
			I_Error("jfile: Sektor %u hinter dem Dateiende", sector);
		if (n > count)
			n = count;

		if (read_part(p, s, n, d) != 0)
			I_Error("jfile: Lesen von Sektor %u (Teil %d) fehlgeschlagen", s, p);
		d      += (uint32_t)n * SEC;
		sector += n;
		count  -= n;
	}
}


static const uint8_t *sector_ptr(uint16_t sector)
{
	if (cached != sector)
	{
		cached = -1;
		read_sectors(secbuf, sector, 1);
		cached = sector;
	}
	return secbuf;
}


void jfile_read(void *dest, uint32_t length, FILE *fp)
{
	(void)fp;
	if (!isopen)
		I_Error("jfile: Datei nicht offen");

	uint8_t *d = dest;
	while (length > 0)
	{
		uint16_t sector = (uint16_t)(filepos / SEC);
		uint16_t off    = (uint16_t)(filepos % SEC);

		if (off == 0 && length >= SEC && ((uintptr_t)d & 1) == 0)
		{
			/* ganze Sektoren direkt ans Ziel */
			uint32_t n = length / SEC;
			if (n > 0xFFFF)
				n = 0xFFFF;
			read_sectors(d, sector, (uint16_t)n);
			if (cached >= sector && cached < (int32_t)(sector + n))
				cached = -1;
			d       += n * SEC;
			filepos += n * SEC;
			length  -= n * SEC;
		}
		else
		{
			/* Anfang oder Ende eines Sektors über den Puffer */
			uint32_t n = SEC - off;
			if (n > length)
				n = length;
			memcpy(d, sector_ptr(sector) + off, n);
			d       += n;
			filepos += n;
			length  -= n;
		}
	}
}
