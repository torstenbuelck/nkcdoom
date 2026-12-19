/*
 * nkc_texcache.c – Texturspalten-Cache, siehe nkc_texcache.h.
 * Copyright (C) 2026 Torsten Bülck und Claude – GPL v2 oder neuer (wie Doom8088).
 */

#include <stdio.h>
#include <string.h>

#include "nkc_texcache.h"

const uint8_t **nkc_texcols[TC_MAXTEX];
const uint8_t **(*nkc_texmap)[TC_MAXCM];
const uint8_t **nkc_texmap_none[TC_MAXCM];

static uint8_t *tc_base, *tc_next, *tc_end;
static uint32_t tc_resets;


void nkc_texcache_init(uint8_t *base, uint32_t size)
{
	uint32_t mapbytes = TC_MAXTEX * sizeof(*nkc_texmap);
	if (size < mapbytes + 64 * 1024L)
		return;
	nkc_texmap = (const uint8_t **(*)[TC_MAXCM])base;
	memset(nkc_texmap, 0, mapbytes);
	tc_base = tc_next = base + mapbytes;
	tc_end = base + size;
}


static void tc_reset(void)
{
	memset(nkc_texcols, 0, sizeof(nkc_texcols));
	memset(nkc_texmap, 0, TC_MAXTEX * sizeof(*nkc_texmap));
	tc_next = tc_base;
	tc_resets++;
	nkc_log_only("Texturspalten-Cache voll, geleert (%lu.)\r\n", (unsigned long)tc_resets);
}


const uint8_t **nkc_texcache_table(int16_t texnum, int16_t width)
{
	if (!tc_base || (uint16_t)texnum >= TC_MAXTEX)
		return NULL;

	uint32_t bytes = (uint32_t)width * sizeof(const uint8_t *);
	if (tc_next + bytes > tc_end)
		tc_reset();
	if (tc_next + bytes > tc_end)
		return NULL;

	const uint8_t **tab = (const uint8_t **)tc_next;
	memset(tab, 0, bytes);
	tc_next += bytes;
	nkc_texcols[texnum] = tab;
	return tab;
}


static uint8_t *tc_alloc(void)
{
	if (tc_next + TC_COLBYTES > tc_end)
	{
		tc_reset();
		return NULL;
	}
	uint8_t *p = tc_next;
	tc_next += TC_COLBYTES;
	return p;
}


/* niedrige Textur: wiederholen statt der Bytes dahinter (dort lägen Reste) */
static void tc_repeat(uint8_t *p, int16_t height)
{
	if (height > 0)
		for (int16_t i = height; i < TC_COLBYTES; i++)
			p[i] = p[i - height];
}


const uint8_t *nkc_texcache_put(const uint8_t *src, int16_t height)
{
	uint8_t *p = tc_alloc();
	if (!p)
		return NULL;
	if (height <= 0 || height > TC_COLBYTES)
		height = TC_COLBYTES;
	memcpy(p, src, height);
	tc_repeat(p, height);
	return p;
}


const uint8_t *nkc_texcache_put_column(const uint8_t *column, int16_t height)
{
	if (height <= 0 || height > TC_COLBYTES)
		height = TC_COLBYTES;
	/* wie das Original: erster Abschnitt (Post) ab Zeile 0, topdelta wird nicht beachtet;
	 * nur so viel, wie er lang ist, dann wiederholt (dahinter lägen Kopf und fremde Daten) */
	int16_t len = column[0] == 0xFF ? 0 : column[1];
	if (len < height || column[0] != 0)
	{
		static uint16_t odd;
		if (odd++ < 3)
			nkc_log_only("Texturspalte: topdelta %u, Laenge %d, Hoehe %d\r\n",
			             column[0], len, height);
		if (len == 0)
			return NULL;
		height = len;
	}
	return nkc_texcache_put(column + 3, height);
}


void nkc_texcache_map(int16_t texnum, int16_t cm, int16_t width, int16_t col,
                      const uint8_t *src, const uint8_t *colormap)
{
	if (!tc_base || (uint16_t)texnum >= TC_MAXTEX || (uint16_t)cm >= TC_MAXCM
	    || (uint16_t)col >= (uint16_t)width)
		return;

	/* src liegt im Cache: Wird er unterwegs geleert, nichts mehr davon lesen */
	const uint8_t **tab = nkc_texmap[texnum][cm];
	if (!tab)
	{
		uint32_t bytes = (uint32_t)width * sizeof(const uint8_t *);
		if (tc_next + bytes > tc_end)
		{
			tc_reset();
			return;
		}
		tab = (const uint8_t **)tc_next;
		memset(tab, 0, bytes);
		tc_next += bytes;
		nkc_texmap[texnum][cm] = tab;
	}

	uint8_t *p = tc_alloc();
	if (!p)
		return;
	for (int16_t i = 0; i < TC_COLBYTES; i++)
		p[i] = colormap[src[i]];
	tab[col] = p;
}


/* Zeile für die Aufstellung beim Ende (nkc_perf.c) */
void nkc_texcache_report(void)
{
	if (tc_base)
		printf("  Texturspalten-Cache: %lu von %lu KB belegt, %lu-mal geleert\r\n",
		       (unsigned long)((tc_next - tc_base) / 1024), (unsigned long)((tc_end - tc_base) / 1024),
		       (unsigned long)tc_resets);
}
