/*
 * crc.c – Prüfsumme von Dateien unter JADOS (ist die Kopie auf dem NKC heil?).
 *
 *   CRC DATEI [DATEI …]     z. B. CRC DOOM.68K DOOMST16.W*  (* am Ende: 00, 01 … bis eine fehlt)
 *
 * Gibt je Datei die Länge in Sektoren und zwei CRC-32 (wie zlib/`crc32`) aus: über alle
 * Sektoren und über alle außer dem letzten. JADOS kennt nur ganze Sektoren; womit MCOPY
 * den letzten auffüllt, ist offen – die zweite Summe hängt davon nicht ab. Die Sollwerte
 * zeigt `make karte` (Datei mit Nullen auf volle Sektoren aufgefüllt).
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

#define SEC    1024
#define CHUNK  32                      /* Sektoren je READREC-Folge */
#define MAX_WORDS 12

static uint8_t buf[CHUNK * SEC] __attribute__((aligned(4)));
static jdfcb_t fcb __attribute__((aligned(4)));
static uint32_t table[256];
static char line[128];
static char *words[MAX_WORDS];


static void make_table(void)
{
	for (uint32_t i = 0; i < 256; i++)
	{
		uint32_t c = i;
		for (int k = 0; k < 8; k++)
			c = (c & 1) ? 0xEDB88320UL ^ (c >> 1) : c >> 1;
		table[i] = c;
	}
}


static uint32_t crc_update(uint32_t c, const uint8_t *p, uint32_t n)
{
	while (n--)
		c = table[(c ^ *p++) & 0xff] ^ (c >> 8);
	return c;
}


static int split(const char *cmd)
{
	int n = 0;
	strncpy(line, cmd, sizeof(line) - 1);
	char *p = line;
	while (*p && n < MAX_WORDS)
	{
		while (*p == ' ' || *p == '\t')
			p++;
		if (!*p)
			break;
		words[n++] = p;
		while (*p && *p != ' ' && *p != '\t')
			p++;
		if (*p)
			*p++ = 0;
	}
	return n;
}


/* 0 = fehlt, 1 = gut, -1 = Lesefehler */
static int check(const char *name)
{
	char n[40];
	strncpy(n, name, sizeof(n) - 1);
	n[sizeof(n) - 1] = 0;
	if (jados_fillfcb(&fcb, n) != 0 || jados_open(&fcb) != 0)
		return 0;

	uint16_t len = fcb.length;
	uint32_t all = 0xFFFFFFFFUL, head = 0xFFFFFFFFUL;
	for (uint16_t s = 0; s < len; )
	{
		uint16_t cnt = len - s;
		if (cnt > CHUNK)
			cnt = CHUNK;
		if (s > 0 && (jados_fillfcb(&fcb, n) != 0 || jados_open(&fcb) != 0))
		{
			printf("%-14s kann nicht wieder oeffnen\r\n", name);
			return -1;
		}
		if (jados_setrec(&fcb, s) != 0)
		{
			printf("%-14s SETREC %u fehlgeschlagen\r\n", name, s);
			return -1;
		}
		jados_setdta(&fcb, buf);
		for (uint16_t i = 0; i < cnt; i++)
		{
			uint8_t r = jados_readrec(&fcb);
			if (r != 0 && !(r == 1 && s + i + 1u == len))
			{
				printf("%-14s Lesefehler %u bei Sektor %u\r\n", name, r, s + i);
				return -1;
			}
		}
		for (uint16_t i = 0; i < cnt; i++)
		{
			all = crc_update(all, buf + (uint32_t)i * SEC, SEC);
			if (s + i + 1u < len)
				head = all;
		}
		s += cnt;
	}
	printf("%-14s %5u KB  %08lx  ohne letzten %08lx\r\n", name, len,
	       (unsigned long)(all ^ 0xFFFFFFFFUL), (unsigned long)(head ^ 0xFFFFFFFFUL));
	return 1;
}


int main(int argc, char **argv)
{
	int n = argc > 0 && argv[0] ? split(argv[0]) : 0;
	if (n < 1)
	{
		printf("CRC DATEI [DATEI ...]   CRC-32 je Datei (DATEI* = DATEI00, 01 ...)\r\n");
		return 1;
	}
	make_table();
	int ok = 1;
	for (int w = 0; w < n; w++)
	{
		size_t l = strlen(words[w]);
		if (l > 0 && words[w][l - 1] == '*')
		{
			char name[40];
			for (int k = 0; k < 100; k++)
			{
				snprintf(name, sizeof(name), "%.*s%02d", (int)(l - 1), words[w], k);
				int r = check(name);
				if (r < 0)
					ok = 0;
				if (r <= 0)
				{
					if (k == 0)
					{
						printf("%s00 fehlt\r\n", words[w]);
						ok = 0;
					}
					break;
				}
			}
		}
		else
		{
			int r = check(words[w]);
			if (r == 0)
				printf("%-14s fehlt\r\n", words[w]);
			if (r <= 0)
				ok = 0;
		}
	}
	return ok ? 0 : 1;
}
