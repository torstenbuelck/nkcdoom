/*
 * nkc_texcache.h – Texturspalten-Cache (17.12.2026).
 * Copyright (C) 2026 Torsten Bülck und Claude – GPL v2 oder neuer (wie Doom8088).
 *
 * Je Wandtextur eine Tabelle Spalte → Zeiger auf eine
 * eigene Kopie der 128 Byte, die R_DrawColumnWall liest. Ersetzt beim zweiten und jedem
 * weiteren Zugriff R_GetColumn/W_TryGetLumpByNum bzw. den Hash-Cache von R_ComposeColumn.
 * Kopien statt Zeiger in die Patches: Z_Malloc wirft Lumps mit PU_CACHE auch bei genug
 * freiem Speicher hinaus. Nur mit großer Zone (7-MB-Bitstreams), sonst bleibt alles beim Alten.
 */
#ifndef NKC_TEXCACHE_H
#define NKC_TEXCACHE_H

#include <stdint.h>

#define TC_MAXTEX 512
#define TC_COLBYTES 128

extern const uint8_t **nkc_texcols[TC_MAXTEX];

/* Umgerechnete Spalten (19.12.2026): je Textur und Colormap (0..33, fullcolormap + 256 * n)
 * eine Tabelle Spalte → 128 Byte, schon durch die Colormap gelaufen. Doom8088ST kennt keinen
 * Lichtabfall mit der Entfernung, eine Wand hat eine Colormap. nkc/nkc_segloop.S zeichnet
 * daraus ohne Colormap-Zugriff je Pixel. nkc_texmap_none: Ersatz (alles NULL) für
 * Texturnummern ab TC_MAXTEX. */
#define TC_MAXCM 34
/* liegt am Anfang des Cache-Bereichs (68 KB; in .bss sprengte es mit dem Profiler die 512 KB
 * von rm_ram1.ld), NULL ohne Cache */
extern const uint8_t **(*nkc_texmap)[TC_MAXCM];
extern const uint8_t **nkc_texmap_none[TC_MAXCM];

/* Bereich festlegen (aus I_ZoneBase); ohne Aufruf ist der Cache aus */
void nkc_texcache_init(uint8_t *base, uint32_t size);

/* Tabelle einer Textur anlegen (width Spalten, alle leer); NULL = Cache aus */
const uint8_t **nkc_texcache_table(int16_t texnum, int16_t width);

/* 128 Byte ab src kopieren, Texturen unter 128 Zeilen wiederholt (Doom8088 liest Index
 * frac >> 9 & 127; dahinter lägen Reste, wiederholt ist es bei Höhe 2^n richtig umgebrochen).
 * NULL = Bereich war voll, alles geleert (Tabelle nicht mehr benutzen). */
const uint8_t *nkc_texcache_put(const uint8_t *src, int16_t height);

/* wie nkc_texcache_put, aber aus einer Patchspalte: nur der erste Abschnitt (wie das Original
 * ab Zeile 0), höchstens so lang wie er ist, dann wiederholt – liest nichts außerhalb der
 * Patchdaten, auch wenn der Patch kürzer als die Textur ist. NULL bei leerer Spalte. */
const uint8_t *nkc_texcache_put_column(const uint8_t *column, int16_t height);

/* umgerechnete Kopie der Cache-Spalte src (Spalte col von width) für Colormap cm anlegen;
 * ist der Bereich voll, wird alles geleert und nichts angelegt */
void nkc_texcache_map(int16_t texnum, int16_t cm, int16_t width, int16_t col,
                      const uint8_t *src, const uint8_t *colormap);

/* Belegung und Zahl der Leerungen ausgeben (Aufstellung beim Ende) */
void nkc_texcache_report(void);

#endif
