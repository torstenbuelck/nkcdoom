/*
 * i_nkcv.c – Grafik von Doom8088ST für die Farb-GDP des NKC (16-Farben-Modus).
 *
 * Ersetzt i_astv16.c (Atari ST, Bitebenen) samt XBIOS-Ersatz: Alles wird direkt als
 * Bytes in den Videoram gezeichnet, ohne Umweg über Bitebenen im RAM. Aufbau und
 * Schnittstelle wie i_astv16.c; Datenformate des WADs DOOMST16.WAD:
 *   - Spaltenfarben (Colormap) sind Bytes mit zwei Farbindizes (oberes und unteres
 *     Halbbyte), die abwechselnd gezeigt werden (Rastern statt 256 Farben).
 *   - Patches (Statusleiste, Menü, Schrift) haben Farbindizes 0–15 je Pixel.
 *   - Hintergründe (Flats, 64 breit) und Vollbilder (TITLEPIC, STBAR …) liegen als
 *     ST-Bitebenen vor (je 16 Pixel 4 Wörter) und werden beim Zeichnen umgesetzt.
 *   - PLAYPAL: 16 Farben im ST-Format 0x0RGB (je 3 Bit).
 *
 * Abbildung auf den Bildschirm (512×256, 16 Farben, Farbindex im oberen Halbbyte):
 *   - Doom 240×160 → 480×240: waagerecht verdoppelt, senkrecht 1,5fach (gerade
 *     Doom-Zeilen doppelt, ungerade einfach). Damit stimmt das Seitenverhältnis (4:3 wie
 *     das Original), vorher war das Bild doppelt so breit wie hoch.
 *   - Raster: Die Sicht (3D) wird im RAM gezeichnet (viewwindow, ein Byte je Pixel,
 *     wie die ST-Fassung) und in I_FinishViewWindow umgesetzt. Ein Doom-Pixel der
 *     60er-Sicht wird 8 Bildpunkte breit: abwechselnd oberes/unteres Halbbyte, in jeder
 *     Bildzeile versetzt → Schachbrett aus einzelnen Bildpunkten (feiner als das
 *     2-Punkt-Raster des ST, das nur Böden/Decken versetzte).
 *   - Doppelpuffer: Seite 2 und 3 im Wechsel. Die Statusleiste wird nur bei Änderungen
 *     neu gezeichnet und dann einmal auf die andere Seite kopiert.
 *
 * Copyright (C) 2025-2026 Frenkel Smeijers (i_astv16.c, Vorlage)
 * Copyright (C) 2026 Torsten Bülck und Claude (NKC)
 *
 * This program is free software; you can redistribute it and/or modify it under the
 * terms of the GNU General Public License as published by the Free Software Foundation;
 * either version 2 of the License, or (at your option) any later version.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "compiler.h"

#include "i_system.h"
#include "i_video.h"
#include "m_random.h"
#include "r_defs.h"
#include "st_stuff.h"
#include "v_video.h"
#include "w_wad.h"

#include "globdata.h"

#include "nkc_exc.h"
#include "nkc_perf.h"
#include "nkc_seg.h"
#include "nkc_timer.h"
#include "nkc_video.h"


extern const int16_t CENTERY;


/* --- Bildschirmaufteilung ------------------------------------------------------------ */

#define SCR_W     (2 * (int16_t)SCREENWIDTH)           /* 480 Bildpunkte */
#define SCR_H     (3 * SCREENHEIGHT / 2)               /* 240 Zeilen */
#define SCR_X     ((NKC_VRAM_LINE - SCR_W) / 2)        /* 16 */
#define SCR_Y     ((NKC_VRAM_LINES - SCR_H) / 2)       /* 8 */
#define LINE      NKC_VRAM_LINE
#define LLINE     (LINE / 4)                           /* Zeilenabstand in Langwörtern */
#define SCR_LONGS (SCR_W / 4)

/* Adresse von Bildzeile r (0 = oben) in einer Seite: oberste Zeile = höchste Adresse */
#define SCR_TOP   ((int32_t)(NKC_VRAM_LINES - 1 - SCR_Y) * LINE + SCR_X)
#define SCR_ROW(r) (SCR_TOP - (int32_t)(r) * LINE)

/* Doom-Zeile y → erste Bildzeile (3y+1)/2; gerade Zeilen doppelt (zweite darunter) */
static int32_t rowoff[SCREENHEIGHT];
static uint8_t rowdbl[SCREENHEIGHT];
static uint8_t rowpar[SCREENHEIGHT];                   /* Rasterphase der ersten Bildzeile */

#define ST_ROW0   ((3 * (SCREENHEIGHT - ST_HEIGHT) + 1) / 2)   /* erste Bildzeile Statusleiste */

static int front_page = NKC_PAGE_B;
static int back_page  = NKC_PAGE_A;
static uint8_t *_s_screen;                             /* Seitenanfang der Zeichenseite */


/* --- Sicht (3D) ---------------------------------------------------------------------- */

/* PIX_LONGS: Langwörter (4 Bildpunkte) je Sichtpixel, 480 / 4 / VIEWWINDOWWIDTH */
#if VIEWWINDOWWIDTH == 120
#define VW_STRIDE 128
#define PIX_LONGS 1
#elif VIEWWINDOWWIDTH == 60
#define VW_STRIDE 64
#define PIX_LONGS 2
#elif VIEWWINDOWWIDTH == 30
#define VW_STRIDE 32
#define PIX_LONGS 4
#else
#error unsupported VIEWWINDOWWIDTH value
#endif

/* global: nkc/nkc_segloop.S zeichnet Boden und Decke selbst hinein; ausgerichtet, das
 * Umsetzen liest mit der Paartabelle Wörter */
uint8_t viewwindow[VW_STRIDE * VIEWWINDOWHEIGHT] __attribute__((aligned(4)));
_Static_assert(VW_STRIDE == NKC_VW_STRIDE && (1 << NKC_VW_LOG) == VW_STRIDE, "nkc_seg.h");

/* Colormap-Byte → 4 Bildpunkte (Langwort), Phase 0: H L H L, Phase 1: L H L H */
static uint32_t lut[2][256];
/* für doppelte Zeilen beide Phasen nebeneinander: lut2[p][b] = lut[p][b], lut[p ^ 1][b] */
static uint32_t lut2[2][256][2];

#if defined(__mc68020__) && VIEWWINDOWWIDTH == 120 && !defined(NO_PAIRLUT)
/*
 * Paartabelle (19.12.2026, nur 68020 und Sicht 120): zwei Sichtpixel als ein Wort w = a·256 + b
 * → { lut[0][a], lut[0][b], lut[1][a], lut[1][b] }, 1 MB (Platz aus I_ZoneBase). Ein Zugriff
 * (movem.l, 4 Langwörter) statt zweier je Pixelpaar. Bei Sicht 60 kostete das Umsetzen 13,7 ms,
 * bei Sicht 120 mit doppelt so vielen Zugriffen und gleich vielen geschriebenen Bytes 19,2 ms.
 * make EXTRA=-DNO_PAIRLUT schaltet sie ab (Vergleich).
 */
#define PAIRLUT
#define PAIRLUT_BYTES (65536L * 16)
static uint32_t (*lutp)[4];
#endif

uint32_t nkc_vw_reserve(void)
{
#ifdef PAIRLUT
	return PAIRLUT_BYTES;
#else
	return 0;
#endif
}

void nkc_vw_memory(void *p)
{
#ifdef PAIRLUT
	lutp = p;
#else
	(void)p;
#endif
}

/* Bitebenen → Bytes: je Ebene und Halbbyte (4 Pixel, je doppelt) zwei Langwörter */
static uint32_t c2p[4][16][2];

/* Patchbyte → zwei gleiche Bildpunkte (V_DrawPatchNotScaled) */
static uint16_t pixw[256];

/*
 * Mischfarben (23.12.2026, ab Andis 68020-Bitstream 08ed29c mit 512×256 bei 8 bpp; von selbst,
 * wenn nkc_video_init den Modus erkennt, /NOMIX schaltet ab):
 * Statt das Farbpaar eines Colormap-Bytes (oberes/unteres Halbbyte) als Schachbrett zu zeigen,
 * geht das Byte unverändert in den Videoram, und CLUT-Eintrag h·16 + l bekommt die Mischung
 * beider Farben – wie jWadUtil sie beim Wählen der Paare gerechnet hat (Color.blendColors:
 * Wurzel aus dem Mittel der Quadrate). Einfarbiges (Patches, Bitebenen, Linien) schreibt
 * Farbe i als Paar i·0x11. Gleich viele Bytes wie bisher, also gleiches Tempo.
 */
static int mix;
static uint8_t stlvl[16][3];                /* ST-Farben, je 0..7 */
static uint8_t mixv[8][8];                  /* zwei Stufen → gemischter 8-Bit-Wert */
static uint16_t pixmul = 0x1010;            /* Farbe → zwei Bildpunkte (put_pixel, pixw) */


/* --- Farben -------------------------------------------------------------------------- */

static void set_st_color(int index, uint16_t st)
{
	/* ST: 0x0RGB, je 3 Bit (0..7) */
	if (mix)
	{
		/* Zeile und Spalte des Paares neu: h·16 + k und k·16 + h */
		uint8_t *c = stlvl[index];
		c[0] = (st >> 8) & 7;
		c[1] = (st >> 4) & 7;
		c[2] = st & 7;
		for (int k = 0; k < 16; k++)
		{
			const uint8_t *o = stlvl[k];
			uint8_t r = mixv[c[0]][o[0]], g = mixv[c[1]][o[1]], b = mixv[c[2]][o[2]];
			nkc_video_setrgb(index * 16 + k, r, g, b);
			if (k != index)
				nkc_video_setrgb(k * 16 + index, r, g, b);
		}
		return;
	}
	nkc_video_setrgb(index,
	                 (uint8_t)(((st >> 8) & 7) * 255 / 7),
	                 (uint8_t)(((st >> 4) & 7) * 255 / 7),
	                 (uint8_t)(( st       & 7) * 255 / 7));
}


void I_ReloadPalette(void)
{
	const uint16_t *playpal = W_GetLumpByName("PLAYPAL");
	for (int16_t c = 1; c < 16; c++)
	{
		uint16_t p = playpal[c];
		uint16_t r = p >> 8;
		uint16_t g = (p >> 4) & 0x00f;
		uint16_t b = p & 0x00f;
		r += _g_gamma;
		g += _g_gamma;
		b += _g_gamma;
		if (r > 7) r = 7;
		if (g > 7) g = 7;
		if (b > 7) b = 7;
		set_st_color(c, (r << 8) | (g << 4) | b);
	}
	Z_ChangeTagToCache(playpal);
}


/* Schmerz/Aufheben/Strahlenanzug: nur die Hintergrundfarbe 0 wird getönt (wie ST) */
static const uint16_t colors[14] =
{
	0x000,													// normal
	0x100, 0x100, 0x200, 0x300, 0x400, 0x500, 0x600, 0x700,	// red
	0x110, 0x321, 0x541, 0x652,								// yellow
	0x020													// green
};


#define NO_PALETTE_CHANGE 100

static int8_t newpal;


void I_SetPalette(int8_t p)
{
	newpal = p;
}


/* --- Start und Ende ------------------------------------------------------------------ */

static uint8_t isqrt16(uint16_t v)
{
	uint16_t r = 0;
	while ((uint16_t)((r + 1) * (r + 1)) <= v && r < 255)
		r++;
	return (uint8_t)r;
}


void I_InitGraphicsHardwareSpecificCode(void)
{
	mix = nkc_video_init(!M_CheckParm("-nomix"));
	nkc_exc_hook_video = nkc_video_emergency;
	if (mix)
	{
		pixmul = 0x1111;
		for (int a = 0; a < 8; a++)
			for (int b = 0; b < 8; b++)
			{
				uint32_t va = a * 255 / 7, vb = b * 255 / 7;
				mixv[a][b] = isqrt16((uint16_t)((va * va + vb * vb) / 2));
			}
	}

	const uint16_t *playpal = W_GetLumpByName("PLAYPAL");
	for (int16_t c = 0; c < 16; c++)
		set_st_color(c, playpal[c]);
	Z_ChangeTagToCache(playpal);

	for (int16_t y = 0; y < SCREENHEIGHT; y++)
	{
		int16_t r = (3 * y + 1) / 2;
		rowoff[y] = SCR_ROW(r);
		rowdbl[y] = !(y & 1);
		rowpar[y] = r & 1;
	}

	for (int16_t b = 0; b < 256; b++)
		pixw[b] = (uint16_t)(b & 15) * pixmul;

	for (int16_t b = 0; b < 256; b++)
	{
		uint32_t h = b & 0xf0;
		uint32_t l = (b << 4) & 0xf0;
		if (mix)
			h = l = b;                     /* Paar als ein Byte, beide Phasen gleich */
		lut[0][b] = (h << 24) | (l << 16) | (h << 8) | l;
		lut[1][b] = (l << 24) | (h << 16) | (l << 8) | h;
	}
	for (int16_t b = 0; b < 256; b++)
	{
		lut2[0][b][0] = lut[0][b];
		lut2[0][b][1] = lut[1][b];
		lut2[1][b][0] = lut[1][b];
		lut2[1][b][1] = lut[0][b];
	}
#ifdef PAIRLUT
	if (lutp)
		for (uint32_t w = 0; w < 65536; w++)
		{
			uint16_t a = w >> 8, b = w & 255;
			lutp[w][0] = lut[0][a];
			lutp[w][1] = lut[0][b];
			lutp[w][2] = lut[1][a];
			lutp[w][3] = lut[1][b];
		}
#endif

	for (int plane = 0; plane < 4; plane++)
		for (int n = 0; n < 16; n++)
		{
			uint32_t h[2] = { 0, 0 };
			for (int k = 0; k < 4; k++)
				if (n & (8 >> k))
				{
					uint32_t b = (mix ? 0x11u : 0x10u) << plane;
					int shift = (k & 1) ? 8 : 24;         /* Pixel 0/2 links, 1/3 rechts */
					h[k >> 1] |= (b << shift) | (b << (shift - 8));
				}
			c2p[plane][n][0] = h[0];
			c2p[plane][n][1] = h[1];
		}

	back_page  = NKC_PAGE_A;
	front_page = NKC_PAGE_B;
	_s_screen  = nkc_video_page(back_page);
	nkc_video_show(front_page);
}


void I_ShutdownGraphics(void)
{
	nkc_video_shutdown();
}


/* --- Bildwechsel --------------------------------------------------------------------- */

static int16_t st_needrefresh = 0;

/*
 * Statusleiste: ST_doRefresh zeichnet in einen Puffer im RAM (gleiche Zeilenaufteilung
 * wie eine Seite, nur die Zeilen ST_ROW0 … SCR_H − 1), von dort geht sie auf die
 * Zeichenseite und im nächsten Bild auf die andere. Der Videoram wird dafür nie gelesen:
 * Unter den Cache-Bitstreams liest die CPU ihn ungecacht und teuer (Andi, Forum #12);
 * früher wurde die Leiste von der vorderen Seite kopiert.
 */
#define ST_ROWS   (SCR_H - ST_ROW0)
static uint32_t st_shadow[ST_ROWS * LINE / 4];
/* „Seitenanfang“ des Puffers: unterste Zeile (niedrigste Adresse) = Pufferanfang */
#define ST_BASE   ((uint8_t *)((uintptr_t)st_shadow - SCR_ROW(SCR_H - 1)))


static void copy_rows(uint8_t *dst_page, const uint8_t *src_page, int16_t r0, int16_t r1)
{
	for (int16_t r = r0; r < r1; r++)
	{
		const uint32_t *s = (const uint32_t *)(src_page + SCR_ROW(r));
		uint32_t *d = (uint32_t *)(dst_page + SCR_ROW(r));
		for (int16_t i = 0; i < SCR_LONGS; i++)
			*d++ = *s++;
	}
}


void I_FinishUpdate(void)
{
	// palette
	if (newpal != NO_PALETTE_CHANGE)
	{
		set_st_color(0, colors[newpal]);
		newpal = NO_PALETTE_CHANGE;
	}

	// status bar: die andere Seite bekommt sie im Bild nach dem Zeichnen aus dem RAM
	if (st_needrefresh && --st_needrefresh == 0)
		copy_rows(_s_screen, ST_BASE, ST_ROW0, SCR_H);

	// page flip
	nkc_video_show(back_page);
	front_page = back_page;
	back_page  = back_page == NKC_PAGE_A ? NKC_PAGE_B : NKC_PAGE_A;
	_s_screen  = nkc_video_page(back_page);

	nkc_perf_frame();
}


#ifdef ST_COUNT
static uint32_t st_redraws;
#endif

void ST_Drawer(void)
{
	if (ST_NeedUpdate())
	{
		uint8_t *page = _s_screen;
		_s_screen = ST_BASE;            /* alle V_Draw…/put_pixel zeichnen in den Puffer */
		ST_doRefresh();
		_s_screen = page;
		copy_rows(_s_screen, ST_BASE, ST_ROW0, SCR_H);
		st_needrefresh = 2; // andere Seite im nächsten I_FinishUpdate
#ifdef ST_COUNT
		st_redraws++;
#endif
	}
}


/* --- Sicht in den Videoram ----------------------------------------------------------- */

/*
 * Umsetzen in Assembler (gcc 6 machte aus der C-Schleife ≈ 164 bzw. 98 Takte je Sichtpixel
 * in doppelten bzw. einfachen Zeilen; hier ≈ 108 bzw. 65): Index über Wortbefehle,
 * doppelte Zeilen holen beide Phasen mit einem movem aus lut2, Schreiben mit (An)+,
 * vierfach entrollt. Je Sichtpixel PIX_LONGS gleiche Langwörter je Bildzeile.
 * CONVERT_CHECK: zusätzlich die C-Fassung rechnen und mit dem Videoram vergleichen.
 */
#define STR_(x) #x
#define STR(x)  STR_(x)

#if PIX_LONGS == 1
#define ST1(r, a) "	move.l " r ",(" a ")+\n"
#elif PIX_LONGS == 2
#define ST1(r, a) "	move.l " r ",(" a ")+\n	move.l " r ",(" a ")+\n"
#else
#define ST1(r, a) "	move.l " r ",(" a ")+\n	move.l " r ",(" a ")+\n" \
                  "	move.l " r ",(" a ")+\n	move.l " r ",(" a ")+\n"
#endif

#if VIEWWINDOWWIDTH % 4 == 0
#define UNROLL 4
#define REP(s) s s s s
#else
#define UNROLL 2
#define REP(s) s s
#endif

#if defined(__mc68020__)
/*
 * 68020 (make CPU=68020): Der Index wird beim Zugriff skaliert (d0.w*8 bzw. *4), also
 * entfallen lsl/add und das moveq je Pixel – move.b ändert nur das untere Byte von d0, die
 * Bits darüber bleiben 0. Je Sichtpixel 6 statt 8 (doppelte Zeile) bzw. 4 statt 7 Befehle.
 * Grund (Messung 15.12.2026): Das Umsetzen hängt an der Zahl der Befehle, nicht am Videoram.
 * Ganz entrollt (kein dbra): Messbau CONVERT_VARIANTS (aeb12a4) am Tang 17.12.2026, fünf
 * Varianten je Bild reihum, Sicht 60/120 in ms: vierfach entrollt 14,05/19,73, ganz entrollt
 * 13,75/19,38, zwei Tabellen 14,36/19,98, lea + 2 move.l 14,46/20,19, 68000-Weg 15,84/22,72.
 */
static void convert_dbl(const uint8_t *s, uint32_t *d, uint32_t *d2, const uint32_t *t)
{
	__asm__ volatile(
		"	moveq #0,%%d0\n"
		"	.rept " STR(VIEWWINDOWWIDTH) "\n"
		"	move.b (%0)+,%%d0\n"
		"	movem.l 0(%3,%%d0.w*8),%%d1-%%d2\n"
		ST1("%%d1", "%1")
		ST1("%%d2", "%2")
		"	.endr\n"
		: "+a" (s), "+a" (d), "+a" (d2)
		: "a" (t)
		: "d0", "d1", "d2", "cc", "memory");
}

static void convert_one(const uint8_t *s, uint32_t *d, const uint32_t *t)
{
	__asm__ volatile(
		"	moveq #0,%%d0\n"
		"	.rept " STR(VIEWWINDOWWIDTH) "\n"
		"	move.b (%0)+,%%d0\n"
		"	move.l 0(%2,%%d0.w*4),%%d1\n"
		ST1("%%d1", "%1")
		"	.endr\n"
		: "+a" (s), "+a" (d)
		: "a" (t)
		: "d0", "d1", "cc", "memory");
}

#endif

#ifdef PAIRLUT
/*
 * Mit der Paartabelle: je Wort (zwei Sichtpixel) lea + movem.l statt zweimal move.b + movem.l.
 * Der Index ist 16 Bit ohne Vorzeichen (oberes Wort von d0 bleibt 0), Eintrag 16 Byte:
 * lea t + 8·w, dann + 8·w. Doppelte Zeile: d0 bekommt Phase 0, d1 Phase 1.
 */
static void convert_dblp(const uint8_t *s, uint32_t *d0, uint32_t *d1, const uint32_t (*t)[4])
{
	const void *tmp;
	__asm__ volatile(
		"	moveq #0,%%d0\n"
		"	.rept " STR(VIEWWINDOWWIDTH / 2) "\n"
		"	move.w (%0)+,%%d0\n"
		"	lea 0(%4,%%d0.l*8),%3\n"
		"	movem.l 0(%3,%%d0.l*8),%%d1-%%d4\n"
		"	move.l %%d1,(%1)+\n"
		"	move.l %%d2,(%1)+\n"
		"	move.l %%d3,(%2)+\n"
		"	move.l %%d4,(%2)+\n"
		"	.endr\n"
		: "+a" (s), "+a" (d0), "+a" (d1), "=&a" (tmp)
		: "a" (t)
		: "d0", "d1", "d2", "d3", "d4", "cc", "memory");
}

/* einfache Zeile, t = Paartabelle + 2 · Phase (Langwörter) */
static void convert_onep(const uint8_t *s, uint32_t *d, const uint32_t *t)
{
	const void *tmp;
	__asm__ volatile(
		"	moveq #0,%%d0\n"
		"	.rept " STR(VIEWWINDOWWIDTH / 2) "\n"
		"	move.w (%0)+,%%d0\n"
		"	lea 0(%3,%%d0.l*8),%2\n"
		"	movem.l 0(%2,%%d0.l*8),%%d1-%%d2\n"
		"	move.l %%d1,(%1)+\n"
		"	move.l %%d2,(%1)+\n"
		"	.endr\n"
		: "+a" (s), "+a" (d), "=&a" (tmp)
		: "a" (t)
		: "d0", "d1", "d2", "cc", "memory");
}
#endif

#if !defined(__mc68020__)
/* eine Doom-Zeile in zwei Bildzeilen (d: Phase p, d2: Phase p ^ 1), t = lut2[p] */
static void convert_dbl000(const uint8_t *s, uint32_t *d, uint32_t *d2, const uint32_t *t)
{
	__asm__ volatile(
		"	moveq #" STR(VIEWWINDOWWIDTH / UNROLL - 1) ",%%d3\n"
		"1:\n"
		REP("	moveq #0,%%d0\n"
		    "	move.b (%0)+,%%d0\n"
		    "	lsl.w #3,%%d0\n"
		    "	movem.l 0(%3,%%d0.w),%%d1-%%d2\n"
		    ST1("%%d1", "%1")
		    ST1("%%d2", "%2"))
		"	dbra %%d3,1b\n"
		: "+a" (s), "+a" (d), "+a" (d2)
		: "a" (t)
		: "d0", "d1", "d2", "d3", "cc", "memory");
}

/* eine Doom-Zeile in eine Bildzeile, t = lut[p] */
static void convert_one000(const uint8_t *s, uint32_t *d, const uint32_t *t)
{
	__asm__ volatile(
		"	moveq #" STR(VIEWWINDOWWIDTH / UNROLL - 1) ",%%d3\n"
		"1:\n"
		REP("	moveq #0,%%d0\n"
		    "	move.b (%0)+,%%d0\n"
		    "	add.w %%d0,%%d0\n"
		    "	add.w %%d0,%%d0\n"
		    "	move.l 0(%2,%%d0.w),%%d1\n"
		    ST1("%%d1", "%1"))
		"	dbra %%d3,1b\n"
		: "+a" (s), "+a" (d)
		: "a" (t)
		: "d0", "d1", "d3", "cc", "memory");
}

#define convert_dbl convert_dbl000
#define convert_one convert_one000
#endif

#ifdef CONVERT_CHECK
static uint32_t cv_check(void)
{
	uint32_t errors = 0;
	const uint8_t *s = viewwindow;
	for (int16_t y = 0; y < VIEWWINDOWHEIGHT; y++, s += VW_STRIDE)
	{
		const uint32_t *d = (const uint32_t *)(_s_screen + rowoff[y]);
		const uint32_t *d2 = d - LLINE;
		for (int16_t x = 0; x < VIEWWINDOWWIDTH; x++)
			for (int16_t k = 0; k < PIX_LONGS; k++)
			{
				if (d[x * PIX_LONGS + k] != lut[rowpar[y]][s[x]])
					errors++;
				if (rowdbl[y] && d2[x * PIX_LONGS + k] != lut[rowpar[y] ^ 1][s[x]])
					errors++;
			}
	}
	return errors;
}
#endif

#ifdef CONVERT_CHECK
static uint32_t convert_errors, convert_frames;

/* C-Fassung (frühere Schleife) gegen den Videoram prüfen */
static void convert_check(void)
{
	convert_errors += cv_check();
	if (++convert_frames % 256 == 0)
		printf("Umsetzen geprueft: %lu Bilder, %lu Fehler\r\n",
		       (unsigned long)convert_frames, (unsigned long)convert_errors);
	/* auch in der Aufstellung am Ende (Prüfung am Tang: 68020 kann die Emulation nicht) */
	static char note[64];
	snprintf(note, sizeof(note), "Umsetzen geprueft: %lu Bilder, %lu Fehler",
	         (unsigned long)convert_frames, (unsigned long)convert_errors);
	nkc_perf_note = note;
}
#endif


#ifdef FRAME_CRC
/*
 * Prüfbau (make EXTRA=-DFRAME_CRC): CRC-32 über die fertige Sicht jedes Bildes, fortlaufend.
 * Die Timedemo ist festgelegt, also müssen zwei Bauten mit gleichem Bild dieselben Summen
 * liefern (Emulation; alle 64 Bilder eine Zeile nur ins Protokoll, Endwert in der Aufstellung).
 */
static uint32_t crc_table[256], crc_run, crc_frames;

static void frame_crc(void)
{
	if (!crc_table[1])
		for (uint32_t i = 0; i < 256; i++)
		{
			uint32_t c = i;
			for (int k = 0; k < 8; k++)
				c = (c >> 1) ^ (c & 1 ? 0xEDB88320u : 0);
			crc_table[i] = c;
		}
	uint32_t c = ~crc_run;
	const uint8_t *s = viewwindow;
	for (int16_t y = 0; y < VIEWWINDOWHEIGHT; y++, s += VW_STRIDE)
		for (int16_t x = 0; x < VIEWWINDOWWIDTH; x++)
			c = (c >> 8) ^ crc_table[(c ^ s[x]) & 0xFF];
	crc_run = ~c;
	if (++crc_frames % 64 == 0)
		nkc_log_only("Bild-CRC %lu: %08lx\r\n", (unsigned long)crc_frames, (unsigned long)crc_run);
	static char note[48];
	snprintf(note, sizeof(note), "Bild-CRC %lu Bilder: %08lx", (unsigned long)crc_frames,
	         (unsigned long)crc_run);
	nkc_perf_note = note;
}
#endif


void I_FinishViewWindow(void)
{
	nkc_perf_mark(PERF_CONVERT);
	nkc_perf_view();
#ifdef FRAME_CRC
	frame_crc();
#endif

	const uint8_t *s = viewwindow;
#ifdef PAIRLUT
	if (lutp)
		for (int16_t y = 0; y < VIEWWINDOWHEIGHT; y++, s += VW_STRIDE)
		{
			uint32_t *d = (uint32_t *)(_s_screen + rowoff[y]);
			if (rowdbl[y])
			{
				/* Zeile d hat Phase rowpar[y], die darüber die andere */
				if (rowpar[y])
					convert_dblp(s, d - LLINE, d, lutp);
				else
					convert_dblp(s, d, d - LLINE, lutp);
			}
			else
				convert_onep(s, d, lutp[0] + 2 * rowpar[y]);
		}
	else
#endif
	for (int16_t y = 0; y < VIEWWINDOWHEIGHT; y++, s += VW_STRIDE)
	{
		uint32_t *d = (uint32_t *)(_s_screen + rowoff[y]);
		if (rowdbl[y])
			convert_dbl(s, d, d - LLINE, lut2[rowpar[y]][0]);
		else
			convert_one(s, d, lut[rowpar[y]]);
	}

#ifdef CONVERT_CHECK
	convert_check();
#endif
#ifdef COLUMN_CHECK
	{
		extern uint32_t column_errors, column_count, column_masked, column_pixels;
		static uint32_t frames;
		if (++frames % 256 == 0)
			printf("Spalten geprueft: %lu Bilder, %lu Spalten (%lu mit Maske), %lu Pixel, %lu Fehler\r\n",
			       (unsigned long)frames, (unsigned long)column_count, (unsigned long)column_masked,
			       (unsigned long)column_pixels, (unsigned long)column_errors);
	}
#endif
	nkc_perf_mark(PERF_2D);
}


/*
 * Spalten mit Textur (Wände, Sprites) in Assembler (03.12.2026). frac (16 Bit, Index =
 * frac >> 9, 0..127) wird zerlegt: d0 = Index, d1 = Rest << 7; Weiterzählen mit add.w/addx.w
 * statt Schieben um 9. Läuft frac über die ganze Spalte nicht über 0xFFFF, entfällt die
 * Maske (and.w #127). 16fach entrollt, Einsprung über Tabelle mitten in den Block.
 * Je Pixel 44 (mit Maske 52) statt ≈ 90 Takte. COLUMN_CHECK: mit der C-Rechnung vergleichen.
 */
#define COLEXTRABITS (8 - 1)

#define CPIX(n, m) \
	".Lp" #n "_%=:\n" \
	"	move.b %[src]@(0,%%d0:w),%%d4\n" \
	"	move.b %[cm]@(0,%%d4:w),%[dst]@(" #n "*" STR(VW_STRIDE) ")\n" \
	"	add.w %%d2,%%d1\n" \
	"	addx.w %%d3,%%d0\n" m

#define CTAB(n) ".Lp" #n "_%=-.Lt%="

#define COLUMN_ASM(m) \
	__asm__ volatile( \
		"	moveq #0,%%d4\n" \
		"	add.w %[k],%[k]\n" \
		"	move.w %%pc@(.Lt%=,%[k]:w),%[k]\n" \
		"	jmp %%pc@(.Lt%=,%[k]:w)\n" \
		".Lt%=:\n" \
		"	.word " CTAB(0) "," CTAB(1) "," CTAB(2) "," CTAB(3) "," CTAB(4) "," CTAB(5) "\n" \
		"	.word " CTAB(6) "," CTAB(7) "," CTAB(8) "," CTAB(9) "," CTAB(10) "," CTAB(11) "\n" \
		"	.word " CTAB(12) "," CTAB(13) "," CTAB(14) "," CTAB(15) "\n" \
		CPIX(0, m) CPIX(1, m) CPIX(2, m) CPIX(3, m) CPIX(4, m) CPIX(5, m) CPIX(6, m) \
		CPIX(7, m) CPIX(8, m) CPIX(9, m) CPIX(10, m) CPIX(11, m) CPIX(12, m) CPIX(13, m) \
		CPIX(14, m) CPIX(15, m) \
		"	lea %[dst]@(16*" STR(VW_STRIDE) "),%[dst]\n" \
		"	dbra %[n],.Lp0_%=\n" \
		: [dst] "+a" (a_dst), [idx] "+d" (idx), [lo] "+d" (lo), [k] "+d" (k), [n] "+d" (n) \
		: [src] "a" (a_src), [cm] "a" (a_cm), [slo] "d" (slo), [shi] "d" (shi) \
		: "d4", "cc", "memory")

#ifdef COLUMN_CHECK
uint32_t column_errors, column_count, column_masked, column_pixels;
#endif

static inline void draw_column(const draw_column_vars_t *dcvars)
{
	int16_t count = (dcvars->yh - dcvars->yl) + 1;

	// Zero length, column does not exceed a pixel.
	if (count <= 0)
		return;

	const uint16_t fracstep = dcvars->fracstep;
	const uint16_t frac = (dcvars->texturemid >> COLEXTRABITS) + (dcvars->yl - CENTERY) * fracstep;
	uint8_t *dest = &viewwindow[dcvars->x + dcvars->yl * VW_STRIDE];

	const int masked = (uint32_t)frac + (uint32_t)(uint16_t)(count - 1) * fracstep > 0xFFFF;

	register int16_t k __asm__("d5") = -count & 15;      /* Plätze vor dem ersten Pixel */
	register uint8_t *a_dst __asm__("a2") = dest - k * VW_STRIDE;
	register const uint8_t *a_src __asm__("a0") = dcvars->source;
	register const uint8_t *a_cm __asm__("a1") = dcvars->colormap;
	register uint16_t idx __asm__("d0") = frac >> 9;
	register uint16_t lo  __asm__("d1") = frac << 7;
	register uint16_t slo __asm__("d2") = fracstep << 7;
	register uint16_t shi __asm__("d3") = fracstep >> 9;
	register int16_t  n   __asm__("d6") = (count + 15) / 16 - 1;

	if (!masked)
		COLUMN_ASM("");
	else
		COLUMN_ASM("	and.w #127,%%d0\n");

#ifdef COLUMN_CHECK
	const uint8_t *src = dcvars->source;
	uint16_t f = frac;
	column_count++;
	column_pixels += count;
	if (masked)
		column_masked++;
	for (int16_t i = 0; i < count; i++, dest += VW_STRIDE, f += fracstep)
		if (*dest != dcvars->colormap[src[f >> 9]])
			column_errors++;
#endif
}


/* Messbau PERF3D: Zeit, Aufrufe und Pixel je Spaltenart (nkc_perf.c) */
#ifdef PERF3D
#define COLUMN_PART(part, call) \
	do { \
		int16_t n_ = dcvars->yh - dcvars->yl + 1; \
		if (n_ <= 0) \
			return; \
		int16_t o_ = nkc_perf3d_col(part, n_); \
		call; \
		nkc_perf3d(o_); \
	} while (0)
#else
#define COLUMN_PART(part, call) call
#endif



void R_DrawColumnSprite(const draw_column_vars_t *dcvars)
{
	COLUMN_PART(P3D_SPRCOL, draw_column(dcvars));
}


/* Wände, Himmel und (unter R_DrawMasked) Gitter */
void R_DrawColumnWall(const draw_column_vars_t *dcvars)
{
	COLUMN_PART(nkc_perf3d_cur == P3D_MASKED ? P3D_SPRCOL : P3D_WALLCOL, draw_column(dcvars));
}


static inline void draw_column_flat(uint8_t color, const draw_column_vars_t *dcvars);

void R_DrawColumnFlat(uint8_t color, const draw_column_vars_t *dcvars)
{
	COLUMN_PART(P3D_FLATCOL, draw_column_flat(color, dcvars));
}


/* Einfarbige Spalte (Böden, Decken, Himmel). Das Schachbrett entsteht erst in
 * I_FinishViewWindow, deshalb anders als beim ST ohne Tausch der Halbbytes. */
static inline void draw_column_flat(uint8_t color, const draw_column_vars_t *dcvars)
{
	int count = (dcvars->yh - dcvars->yl) + 1;

	// Zero length, column does not exceed a pixel.
	if (count <= 0)
		return;

	uint8_t *dest = &viewwindow[dcvars->x + dcvars->yl * VW_STRIDE];

	int l = count >> 3;
	while (l--)
	{
		dest[VW_STRIDE * 0] = color;
		dest[VW_STRIDE * 1] = color;
		dest[VW_STRIDE * 2] = color;
		dest[VW_STRIDE * 3] = color;
		dest[VW_STRIDE * 4] = color;
		dest[VW_STRIDE * 5] = color;
		dest[VW_STRIDE * 6] = color;
		dest[VW_STRIDE * 7] = color;
		dest += VW_STRIDE * 8;
	}

	switch (count & 7)
	{
		case 7: dest[VW_STRIDE * 6] = color; // fall through
		case 6: dest[VW_STRIDE * 5] = color; // fall through
		case 5: dest[VW_STRIDE * 4] = color; // fall through
		case 4: dest[VW_STRIDE * 3] = color; // fall through
		case 3: dest[VW_STRIDE * 2] = color; // fall through
		case 2: dest[VW_STRIDE * 1] = color; // fall through
		case 1: dest[VW_STRIDE * 0] = color;
	}
}


#define FUZZCOLOR1 0x00
#define FUZZCOLOR2 0x08
#define FUZZCOLOR3 0x80
#define FUZZCOLOR4 0x88
#define FUZZTABLE 50

static const uint8_t fuzzcolors[FUZZTABLE] =
{
	FUZZCOLOR1,FUZZCOLOR2,FUZZCOLOR3,FUZZCOLOR4,FUZZCOLOR1,FUZZCOLOR3,FUZZCOLOR2,
	FUZZCOLOR1,FUZZCOLOR3,FUZZCOLOR4,FUZZCOLOR1,FUZZCOLOR3,FUZZCOLOR1,FUZZCOLOR2,
	FUZZCOLOR3,FUZZCOLOR1,FUZZCOLOR3,FUZZCOLOR4,FUZZCOLOR2,FUZZCOLOR4,FUZZCOLOR2,
	FUZZCOLOR1,FUZZCOLOR4,FUZZCOLOR2,FUZZCOLOR3,FUZZCOLOR1,FUZZCOLOR3,FUZZCOLOR1,FUZZCOLOR4,
	FUZZCOLOR3,FUZZCOLOR2,FUZZCOLOR1,FUZZCOLOR3,FUZZCOLOR4,FUZZCOLOR2,FUZZCOLOR1,
	FUZZCOLOR3,FUZZCOLOR4,FUZZCOLOR2,FUZZCOLOR4,FUZZCOLOR2,FUZZCOLOR1,FUZZCOLOR3,
	FUZZCOLOR1,FUZZCOLOR3,FUZZCOLOR4,FUZZCOLOR1,FUZZCOLOR3,FUZZCOLOR2,FUZZCOLOR1
};


static inline void draw_fuzz_column(const draw_column_vars_t *dcvars);

void R_DrawFuzzColumn(const draw_column_vars_t *dcvars)
{
	COLUMN_PART(P3D_FUZZ, draw_fuzz_column(dcvars));
}


static inline void draw_fuzz_column(const draw_column_vars_t *dcvars)
{
	int16_t count = (dcvars->yh - dcvars->yl) + 1;

	// Zero length, column does not exceed a pixel.
	if (count <= 0)
		return;

	uint8_t *dest = &viewwindow[dcvars->x + dcvars->yl * VW_STRIDE];

	static int16_t fuzzpos = 0;

	do
	{
		*dest = fuzzcolors[fuzzpos];
		dest += VW_STRIDE;

		fuzzpos++;
		if (fuzzpos >= FUZZTABLE)
			fuzzpos = 0;
	} while(--count);
}


/* --- 2D: Pixel, Linien, Patches ------------------------------------------------------ */

/* Ein Doom-Pixel: zwei Bildpunkte breit, in geraden Zeilen zwei hoch */
static inline void put_pixel(int16_t x, int16_t y, uint8_t color)
{
	uint16_t v = (uint16_t)(color & 15) * pixmul;
	uint16_t *p = (uint16_t *)(_s_screen + rowoff[y]) + x;
	*p = v;
	if (rowdbl[y])
		p[-LINE / 2] = v;
}


void V_ClearViewWindow(void)
{
	for (int16_t r = 0; r < ST_ROW0; r++)
	{
		uint32_t *d = (uint32_t *)(_s_screen + SCR_ROW(r));
		for (int16_t i = 0; i < SCR_LONGS; i++)
			*d++ = 0;
	}
}


void V_InitDrawLine(void)
{
	// Do nothing
}


void V_ShutdownDrawLine(void)
{
	// Do nothing
}


void V_DrawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint8_t color)
{
	int16_t dx = abs(x1 - x0);
	int16_t sx = x0 < x1 ? 1 : -1;

	int16_t dy = -abs(y1 - y0);
	int16_t sy = y0 < y1 ? 1 : -1;

	int16_t err = dx + dy;

	while (true)
	{
		if ((uint16_t)x0 < SCREENWIDTH && (uint16_t)y0 < SCREENHEIGHT)
			put_pixel(x0, y0, color);

		if (x0 == x1 && y0 == y1)
			break;

		int16_t e2 = 2 * err;

		if (e2 >= dy)
		{
			err += dy;
			x0  += sx;
		}

		if (e2 <= dx)
		{
			err += dx;
			y0  += sy;
		}
	}
}


/*
 * Patches (HUD-Text, Statusleiste): je Pfosten einmal klippen und die Adresse rechnen,
 * dann Zeile für Zeile weiterzählen – gerade Doom-Zeilen sind doppelt, ungerade einfach
 * (siehe rowoff). Vorher ging jeder Pixel einzeln durch put_pixel (Profil 16.12.2026:
 * 3,3 ms je Bild am Tang, fast alles HUD-Meldungen). PATCH_CHECK: mit put_pixel vergleichen.
 */
#define WLINE (LINE / 2)                      /* Zeilenabstand in Wörtern */

static void draw_post(uint16_t *p, int16_t yy, const byte *s, int16_t count)
{
	if (yy & 1)                               /* einfache Zeile */
	{
		*p = pixw[*s++];
		p -= WLINE;
		if (--count == 0)
			return;
	}
	while (count >= 2)                        /* doppelte + einfache Zeile */
	{
		uint16_t v = pixw[*s++];
		p[0] = v;
		p[-WLINE] = v;
		p[-2 * WLINE] = pixw[*s++];
		p -= 3 * WLINE;
		count -= 2;
	}
	if (count)
	{
		uint16_t v = pixw[*s];
		p[0] = v;
		p[-WLINE] = v;
	}
}

#ifdef PATCH_CHECK
static uint32_t patch_errors, patch_pixels;

/* Videoram nach dem Zeichnen mit der Rechnung von put_pixel vergleichen */
static void patch_check(int16_t x, int16_t y, const patch_t *patch)
{
	for (int16_t col = 0; col < patch->width; col++, x++)
	{
		if ((uint16_t)x >= SCREENWIDTH)
			continue;
		const column_t *column = (const column_t *)((const byte *)patch + patch->columnofs[col]);
		while (column->topdelta != 0xff)
		{
			const byte *source = (const byte *)column + 3;
			int16_t yy = y + column->topdelta;
			for (uint16_t count = column->length; count; count--, yy++)
			{
				uint8_t c = *source++;
				if ((uint16_t)yy >= SCREENHEIGHT)
					continue;
				uint16_t v = (uint16_t)(c & 15) * pixmul;
				const uint16_t *p = (const uint16_t *)(_s_screen + rowoff[yy]) + x;
				patch_pixels++;
				if (*p != v || (rowdbl[yy] && p[-WLINE] != v))
					patch_errors++;
			}
			column = (const column_t *)((const byte *)column + column->length + 4);
		}
	}
	static char note[64];
	snprintf(note, sizeof(note), "Patches geprueft: %lu Pixel, %lu Fehler",
	         (unsigned long)patch_pixels, (unsigned long)patch_errors);
	nkc_perf_note = note;
}
#endif

#ifdef ST_COUNT
static uint32_t vdp_calls, vdp_pixels, vdp_hu;
#endif

void V_DrawPatchNotScaled(int16_t x, int16_t y, const patch_t __far* patch)
{
#ifdef ST_COUNT
	{
		static char note2[80];
		vdp_calls++;
		if (_s_screen != ST_BASE)
			vdp_hu++;
		for (int16_t c = 0; c < patch->width; c++)
		{
			const column_t *k = (const column_t *)((const byte *)patch + patch->columnofs[c]);
			while (k->topdelta != 0xff)
			{
				vdp_pixels += k->length;
				k = (const column_t *)((const byte *)k + k->length + 4);
			}
		}
		snprintf(note2, sizeof(note2), "Statusl. %lu mal; Patches: %lu (%lu nicht Statusl.), %lu Pixel",
		         (unsigned long)st_redraws, (unsigned long)vdp_calls, (unsigned long)vdp_hu,
		         (unsigned long)vdp_pixels);
		nkc_perf_note = note2;
	}
#endif
	y -= patch->topoffset;
	x -= patch->leftoffset;

	int16_t width = patch->width;

	for (int16_t col = 0; col < width; col++, x++)
	{
		if ((uint16_t)x >= SCREENWIDTH)
			continue;

		const column_t *column = (const column_t *)((const byte *)patch + patch->columnofs[col]);

		// step through the posts in a column
		while (column->topdelta != 0xff)
		{
			const byte *source = (const byte *)column + 3;
			int16_t yy = y + column->topdelta;
			int16_t count = column->length;

			if (yy < 0)
			{
				source -= yy;
				count += yy;
				yy = 0;
			}
			if (count > SCREENHEIGHT - yy)
				count = SCREENHEIGHT - yy;
			if (count > 0)
				draw_post((uint16_t *)(_s_screen + rowoff[yy]) + x, yy, source, count);

			column = (const column_t *)((const byte *)column + column->length + 4);
		}
	}
#ifdef PATCH_CHECK
	patch_check(x - width, y, patch);
#endif
}


void V_DrawPatchScaled(int16_t x, int16_t y, const patch_t __far* patch)
{
	static const int32_t   DX  = (((int32_t)SCREENWIDTH)<<FRACBITS) / SCREENWIDTH_VGA;
	static const int16_t   DXI = ((((int32_t)SCREENWIDTH_VGA)<<FRACBITS) / SCREENWIDTH) >> 8;
	static const int32_t   DY  = ((((int32_t)SCREENHEIGHT)<<FRACBITS)+(FRACUNIT-1)) / SCREENHEIGHT_VGA;
	static const int16_t   DYI = ((((int32_t)SCREENHEIGHT_VGA)<<FRACBITS) / SCREENHEIGHT) >> 8;

	y -= patch->topoffset;
	x -= patch->leftoffset;

	const int16_t left   = ( x * DX ) >> FRACBITS;
	const int16_t right  = ((x + patch->width)  * DX) >> FRACBITS;
	const int16_t bottom = ((y + patch->height) * DY) >> FRACBITS;

	uint16_t   col = 0;

	for (int16_t dc_x = left; dc_x < right; dc_x++, col += DXI)
	{
		if (dc_x < 0)
			continue;
		else if (dc_x >= (int16_t)SCREENWIDTH)
			break;

		const column_t *column = (const column_t *)((const byte *)patch + patch->columnofs[col >> 8]);

		// step through the posts in a column
		while (column->topdelta != 0xff)
		{
			int16_t dc_yl = (((y + column->topdelta) * DY) >> FRACBITS);

			if ((dc_yl >= SCREENHEIGHT) || (dc_yl > bottom))
				break;

			int16_t dc_yh = (((y + column->topdelta + column->length) * DY) >> FRACBITS);

			int16_t frac = 0;

			const byte *source = (const byte *)column + 3;

			for (int16_t yy = dc_yl; yy < dc_yh; yy++)
			{
				if ((uint16_t)yy < SCREENHEIGHT)
					put_pixel(dc_x, yy, source[frac >> 8]);
				frac += DYI;
			}

			column = (const column_t *)((const byte *)column + column->length + 4);
		}
	}
}


/* --- Hintergründe und Vollbilder (ST-Bitebenen) -------------------------------------- */

/* groups·16 Pixel aus Bitebenen nach d (und d2, falls nicht NULL) */
static void planar_to_vram(const uint8_t *src, int16_t groups, uint32_t *d, uint32_t *d2)
{
	const uint16_t *s = (const uint16_t *)src;
	while (groups--)
	{
		uint16_t p0 = s[0], p1 = s[1], p2 = s[2], p3 = s[3];
		s += 4;
		for (int16_t q = 12; q >= 0; q -= 4)
		{
			int16_t n0 = (p0 >> q) & 15, n1 = (p1 >> q) & 15;
			int16_t n2 = (p2 >> q) & 15, n3 = (p3 >> q) & 15;
			uint32_t a = c2p[0][n0][0] | c2p[1][n1][0] | c2p[2][n2][0] | c2p[3][n3][0];
			uint32_t b = c2p[0][n0][1] | c2p[1][n1][1] | c2p[2][n2][1] | c2p[3][n3][1];
			d[0] = a;
			d[1] = b;
			d += 2;
			if (d2)
			{
				d2[0] = a;
				d2[1] = b;
				d2 += 2;
			}
		}
	}
}


/* Flat 64×64 (je Zeile 4 Gruppen = 32 Byte) über den ganzen Bildschirm kacheln */
void V_DrawBackground(int16_t backgroundnum)
{
	const byte *src = W_GetLumpByNum(backgroundnum);
	uint32_t tile[32];                     /* 64 Pixel = 128 Bildpunkte */

	for (int16_t y = 0; y < SCREENHEIGHT; y++)
	{
		planar_to_vram(&src[(y & 63) * 32], 4, tile, NULL);

		uint32_t *d = (uint32_t *)(_s_screen + rowoff[y]);
		uint32_t *d2 = rowdbl[y] ? d - LLINE : NULL;
		for (int16_t i = 0; i < SCR_LONGS; i++)
		{
			uint32_t v = tile[i & 31];
			d[i] = v;
			if (d2)
				d2[i] = v;
		}
	}

	Z_ChangeTagToCache(src);
}


/* Bild aus Bitebenen, 120 Byte (240 Pixel) je Zeile, ab Doom-Zeile offset / 240 */
void V_DrawRaw(int16_t num, uint16_t offset)
{
	const uint8_t *lump = W_TryGetLumpByNum(num);

	if (lump != NULL)
	{
		const uint8_t *src = lump;
		int16_t y = offset / SCREENWIDTH;
		uint16_t lumpLength = W_LumpLength(num);
		while (lumpLength >= SCREENWIDTH / 2 && y < SCREENHEIGHT)
		{
			uint32_t *d = (uint32_t *)(_s_screen + rowoff[y]);
			planar_to_vram(src, SCREENWIDTH / 16, d, rowdbl[y] ? d - LLINE : NULL);
			src += SCREENWIDTH / 2;
			lumpLength -= SCREENWIDTH / 2;
			y++;
		}
		Z_ChangeTagToCache(lump);
	}
}


/* --- Bildübergang („Melt“) ----------------------------------------------------------- */

/* 30 Streifen zu 8 Doom-Pixeln = 16 Bildpunkte (4 Langwörter), in Bildzeilen gerechnet */
#define WIPE_COLS   30
#define WIPE_BYTES  (SCR_W / WIPE_COLS)

static uint8_t *frontbuffer;
static int16_t *wipe_y_lookup;


void wipe_StartScreen(void)
{
	// Do nothing
}


static inline uint32_t *wipe_ptr(uint8_t *page, int16_t r, int16_t i)
{
	return (uint32_t *)(page + SCR_ROW(r) + i * WIPE_BYTES);
}


static boolean wipe_ScreenWipe(int16_t ticks)
{
	boolean done = true;

	uint8_t *backbuffer = _s_screen;

	for (int16_t i = 0; i < WIPE_COLS; i++)
	{
		/* erst alle Takte durchrechnen, dann den Streifen nur einmal verschieben */
		int16_t y0 = wipe_y_lookup[i];
		int16_t y = y0;
		for (int16_t t = ticks; t; t--)
		{
			if (y < 0)
				y++;
			else if (y < SCR_H)
			{
				int16_t dy = (y < 24) ? y + 1 : SCR_H / 25;
				if (y + dy >= SCR_H)
					dy = SCR_H - y;
				y += dy;
			}
		}
		wipe_y_lookup[i] = y;

		if (y < SCR_H)
			done = false;

		if (y0 < 0)
			y0 = 0;
		int16_t dy = y - y0;
		if (dy <= 0)
			continue;

		// scroll down the old picture by dy, from the bottom up
		uint32_t *s = wipe_ptr(frontbuffer, SCR_H - dy - 1, i);
		uint32_t *d = wipe_ptr(frontbuffer, SCR_H - 1, i);
		for (int16_t j = SCR_H - y; j > 0; j--)
		{
			d[0] = s[0];
			d[1] = s[1];
			d[2] = s[2];
			d[3] = s[3];
			d += LLINE;                    /* eine Bildzeile höher */
			s += LLINE;
		}

		// copy new screen rows y0 .. y-1
		s = wipe_ptr(backbuffer, y0, i);
		d = wipe_ptr(frontbuffer, y0, i);
		for (int16_t j = dy; j; j--)
		{
			d[0] = s[0];
			d[1] = s[1];
			d[2] = s[2];
			d[3] = s[3];
			d -= LLINE;
			s -= LLINE;
		}
	}

	return done;
}


static void wipe_initMelt()
{
	wipe_y_lookup = Z_MallocStatic(WIPE_COLS * sizeof(int16_t));

	wipe_y_lookup[0] = -(M_Random() % 16);
	for (int16_t i = 1; i < WIPE_COLS; i++)
	{
		int16_t r = (M_Random() % 3) - 1;

		wipe_y_lookup[i] = wipe_y_lookup[i - 1] + r;

		if (wipe_y_lookup[i] > 0)
			wipe_y_lookup[i] = 0;
		else if (wipe_y_lookup[i] == -16)
			wipe_y_lookup[i] = -15;
	}
}


void D_Wipe(void)
{
	nkc_perf_mark(PERF_WIPE);

	frontbuffer = nkc_video_page(front_page);

	wipe_initMelt();

	boolean done;
	int32_t wipestart = I_GetTime() - 1;

	do
	{
		int32_t nowtime;
		int16_t tics;
		do
		{
			nowtime = I_GetTime();
			tics = nowtime - wipestart;
		} while (!tics);

		wipestart = nowtime;
		done = wipe_ScreenWipe(tics);

		M_Drawer();                   // menu is drawn even on top of wipes

	} while (!done);

	Z_Free(wipe_y_lookup);

	nkc_perf_mark(PERF_LOGIC);
}
