/*
 * nkc_video.h – Videoram, Seiten und CLUT der Farb-GDP des NKC (siehe nkc_video.c).
 * Copyright (C) 2026 Torsten Bülck und Claude – GPL v2 oder neuer (wie Doom8088).
 */
#ifndef NKC_VIDEO_H
#define NKC_VIDEO_H

#include <stdint.h>

#define NKC_VRAM        ((uint8_t *)0x800000UL)
#define NKC_VRAM_PAGE   0x40000UL
#define NKC_VRAM_LINE   512           /* Bytes je Zeile */
#define NKC_VRAM_LINES  256           /* 16-Farben-Modus; Zeile 255 = oben */

/* Doom zeichnet abwechselnd auf Seite 2 und 3; 0 und 1 gehören der Konsole */
#define NKC_PAGE_A      2
#define NKC_PAGE_B      3

static inline uint8_t *nkc_video_page(int page)
{
	return NKC_VRAM + (uint32_t)page * NKC_VRAM_PAGE;
}

int  nkc_video_init(int try_8bpp);    /* 1 = 8 bpp (512×256, 256 Farben) erkannt und an */
void nkc_video_emergency(void);       /* Ausnahme: Konsole, Reg. 15 und Farben zurück */
void nkc_video_report(void);          /* Zeilen fürs Protokoll (CLUT 9 Bit, Reg. 15) */
void nkc_video_shutdown(void);
void nkc_video_show(int page);
void nkc_video_setrgb(int index, uint8_t r, uint8_t g, uint8_t b);
int  nkc_video_clut_9bit(void);   /* älterer Bitstream: CLUT nur mit 9 Bit */

/* in nkc/i_nkcv.c: Speicher für die Paartabelle des Umsetzens (0 = keine), aus I_ZoneBase */
uint32_t nkc_vw_reserve(void);
void nkc_vw_memory(void *p);

#endif
