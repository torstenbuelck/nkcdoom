/*
 * nkc_perf.h – Zeitmessung je Bildphase (siehe nkc_perf.c).
 * Copyright (C) 2026 Torsten Bülck und Claude – GPL v2 oder neuer (wie Doom8088).
 */
#ifndef NKC_PERF_H
#define NKC_PERF_H

#include <stdint.h>

/* Phase, die mit der Marke beginnt */
enum
{
	PERF_LOGIC,     /* Ende des Bildwechsels → D_Display: Spiellogik, Eingabe, Laden */
	PERF_RENDER,    /* D_Display → I_FinishViewWindow: 3D-Sicht ins RAM (bzw. ganzes Bild) */
	PERF_CONVERT,   /* I_FinishViewWindow: Sicht in den Videoram */
	PERF_2D,        /* danach bis Bildwechsel: Statusleiste, HUD, Menü, Seitenwechsel */
	PERF_WIPE,      /* Melt */
	PERF_PHASES
};

void nkc_perf_mark(int16_t phase);
void nkc_perf_frame(void);           /* Ende des Bildwechsels: Bild zählen, PERF_LOGIC */
void nkc_perf_view(void);            /* dieses Bild hatte eine 3D-Sicht */
void nkc_perf_report(void);
extern const char *nkc_perf_note;            /* Zusatzzeile in der Aufstellung (Messschalter) */

/*
 * Messbau PERF3D (make PERF3D=1): das 3D-Zeichnen aufgeteilt. Jede Zeit zählt nur zum
 * gerade laufenden Teil (ohne verschachtelte), Wechsel über nkc_perf3d. Gesetzt in
 * patches/r_draw.c.patch und in den Spaltenroutinen (i_nkcv.c).
 */
enum
{
	P3D_BSP,        /* BSP-Lauf: Knoten, Bounding Boxes, Unterbereiche, Linien clippen */
	P3D_SPRPROJ,    /* Dinge eines Unterbereichs als Sprites erfassen (R_AddSprites) */
	P3D_WALLRANGE,  /* Wandabschnitt vorbereiten (R_StoreWallRange ohne Schleife) */
	P3D_SEGLOOP,    /* Spaltenschleife der Wände (R_RenderSegLoop ohne Zeichnen) */
	P3D_TEXCOL,     /* Texturspalte holen (R_DrawSegTextureColumn: Patch, Cache) */
	P3D_WALLCOL,    /* Wand- und Himmelspalten zeichnen */
	P3D_FLATCOL,    /* Boden und Decke (einfarbige Spalten) */
	P3D_MASKED,     /* Sprites sortieren, clippen; Waffe (R_DrawMasked ohne Zeichnen) */
	P3D_SPRCOL,     /* Spalten von Sprites, Waffe, Gittern */
	P3D_FUZZ,       /* Unsichtbare (Fuzz) */
	P3D_PARTS
};

#ifdef PERF3D
extern int16_t nkc_perf3d_cur;                      /* laufender Teil, -1: außerhalb */
int16_t nkc_perf3d(int16_t part);                    /* wechseln, gibt den vorigen Teil zurück */
int16_t nkc_perf3d_col(int16_t part, int16_t count); /* ebenso, zählt Aufruf und Pixel */
#define P3D_ENTER(part)  int16_t p3d_old_ = nkc_perf3d(part)
#define P3D_LEAVE()      nkc_perf3d(p3d_old_)
#define P3D_SET(part)    nkc_perf3d(part)
#else
#define P3D_ENTER(part)  do { } while (0)
#define P3D_LEAVE()      do { } while (0)
#define P3D_SET(part)    do { } while (0)
#endif

#endif
