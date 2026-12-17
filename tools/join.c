/*
 * join.c – Dateien unter JADOS hintereinanderhängen (z. B. die Teile des WADs).
 *
 *   JOIN ZIEL QUELLE [QUELLE …]
 *   JOIN Y:DOOMST16.WAD X:DOOMST16.W*      QUELLE mit * am Ende: QUELLE00, 01 … bis eine fehlt
 *
 * MCOPY (MTools) stürzt bei Dateien ab, die größer als der freie Speicher sind; das WAD
 * kommt deshalb in Teilen zu 512 KB auf die Austauschkarte (make karte). JOIN liest
 * sektorweise (READREC) in einen Puffer von 256 KB und schreibt mit WRITEREC an die
 * Zieldatei an (CREATE, am Ende CLOSE trägt die Länge ein). Ziel und Quellen dürfen auf
 * verschiedenen Laufwerken liegen; ein vorhandenes Ziel wird vorher gelöscht.
 * JADOS kennt nur ganze Sektoren: Die Zieldatei endet auf eine volle 1024-Byte-Grenze
 * (für das WAD egal, Doom liest nach dem Verzeichnis im Kopf).
 *
 * Bauen: make join → build/tools/join.68k (JOIN.68K)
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
#define CHUNK  256                     /* Sektoren je Durchgang (256 KB) */
#define MAX_WORDS 12

static uint8_t buf[CHUNK * SEC] __attribute__((aligned(4)));
static jdfcb_t out __attribute__((aligned(4)));
static jdfcb_t in __attribute__((aligned(4)));
static char line[128];
static char *words[MAX_WORDS];
static uint32_t total;


/* crt0 liefert in argv[0] die ganze Befehlszeile (wie in Doom/Mondbuggy) */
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


/* 0 = Quelle fehlt, 1 = angehängt, -1 = Fehler */
static int append(const char *name)
{
	char n[40];
	strncpy(n, name, sizeof(n) - 1);
	n[sizeof(n) - 1] = 0;
	if (jados_fillfcb(&in, n) != 0 || jados_open(&in) != 0)
		return 0;

	uint16_t len = in.length;
	printf("  %-16s %5u KB\r\n", name, len);

	for (uint16_t s = 0; s < len; )
	{
		uint16_t cnt = len - s;
		if (cnt > CHUNK)
			cnt = CHUNK;

		/* Quelle vor jedem Block neu öffnen: Nach WRITEREC auf ein anderes Laufwerk
		 * scheitert SETREC auf dem offenen FCB der Quelle (Emulation, JADOS 3.50 von SD;
		 * vermutlich hält JADOS die Spurtabelle nur eines Laufwerks). */
		if (s > 0 && (jados_fillfcb(&in, n) != 0 || jados_open(&in) != 0))
		{
			printf("Kann %s nicht wieder oeffnen\r\n", name);
			return -1;
		}
		if (jados_setrec(&in, s) != 0)
		{
			printf("SETREC %u in %s fehlgeschlagen\r\n", s, name);
			return -1;
		}
		jados_setdta(&in, buf);
		for (uint16_t i = 0; i < cnt; i++)
		{
			uint8_t r = jados_readrec(&in);
			/* 1 = Dateiende: beim letzten Sektor kein Fehler */
			if (r != 0 && !(r == 1 && s + i + 1u == len))
			{
				printf("Lesefehler %u bei Sektor %u in %s\r\n", r, s + i, name);
				return -1;
			}
		}

		jados_setdta(&out, buf);
		for (uint16_t i = 0; i < cnt; i++)
		{
			uint8_t r = jados_writerec(&out);
			if (r != 0)
			{
				printf("Schreibfehler %u nach %lu KB%s\r\n", r, (unsigned long)total,
				       r == 5 ? " (Laufwerk voll)" : "");
				return -1;
			}
			total++;
		}
		s += cnt;
	}
	return 1;
}


int main(int argc, char **argv)
{
	int n = argc > 0 && argv[0] ? split(argv[0]) : 0;
	if (n < 2)
	{
		printf("JOIN ZIEL QUELLE [QUELLE ...]   Dateien hintereinanderhaengen\r\n");
		printf("  QUELLE mit * am Ende: QUELLE00, QUELLE01 ... (z. B. X:DOOMST16.W*)\r\n");
		return 1;
	}

	char target[40];
	strncpy(target, words[0], sizeof(target) - 1);
	if (jados_fillfcb(&out, target) != 0)
	{
		printf("Ungueltiger Name: %s\r\n", words[0]);
		return 1;
	}
	jados_erase(&out);                       /* altes Ziel weg (2 = gab es nicht) */
	if (jados_fillfcb(&out, target) != 0 || jados_create(&out) != 0)
	{
		printf("Kann %s nicht anlegen\r\n", words[0]);
		return 1;
	}
	printf("%s:\r\n", words[0]);

	int ok = 1;
	for (int w = 1; w < n && ok; w++)
	{
		size_t l = strlen(words[w]);
		if (l > 0 && words[w][l - 1] == '*')
		{
			char name[40];
			int k;
			for (k = 0; k < 100; k++)
			{
				snprintf(name, sizeof(name), "%.*s%02d", (int)(l - 1), words[w], k);
				int r = append(name);
				if (r <= 0)
				{
					if (r < 0)
						ok = 0;
					break;
				}
			}
			if (ok && k == 0)
			{
				printf("Keine Teile %s00 ...\r\n", words[w]);
				ok = 0;
			}
		}
		else
		{
			int r = append(words[w]);
			if (r == 0)
				printf("Nicht gefunden: %s\r\n", words[w]);
			if (r <= 0)
				ok = 0;
		}
	}

	jados_close(&out);
	if (!ok)
	{
		printf("Abgebrochen - %s ist unvollstaendig\r\n", words[0]);
		return 1;
	}
	printf("Fertig: %lu KB\r\n", (unsigned long)total);
	return 0;
}
