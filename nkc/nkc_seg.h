/*
 * nkc_seg.h – R_RenderSegLoop in Assembler (nkc/nkc_segloop.S), 19.12.2026.
 * Copyright (C) 2026 Torsten Bülck und Claude – GPL v2 oder neuer (wie Doom8088).
 *
 * Die Hülle in r_draw.c (patches/r_draw.c.patch) füllt vor jedem Aufruf einen Block mit
 * allem, was die Schleife braucht (die Variablen dort sind static), und holt danach die
 * fortgeschriebenen Werte zurück. Die Abstände gelten für C und Assembler; r_draw.c prüft
 * sie mit _Static_assert gegen die Struktur.
 */
#ifndef NKC_SEG_H
#define NKC_SEG_H

/* draw_column_vars_t (r_main.h) */
#define DC_X          0
#define DC_YL         2
#define DC_YH         4
#define DC_FRACSTEP   6
#define DC_TEXMID     8
#define DC_SOURCE    12
#define DC_COLORMAP  16
#define DC_SIZE      20

/* je Wandteil (Mitte, oben, unten): Textur, Nummer, Spaltenmaske, &nkc_texmap[Nummer][0],
 * texturemid (rw_*texturemid liegen hier, siehe r_draw.c.patch) */
#define TIER_TEX      0
#define TIER_NUM      4
#define TIER_MASK     6
#define TIER_MAPBASE  8
#define TIER_TEXMID  12
#define TIER_SIZE    16

/* Felder mit * sind Dooms Variablen selbst (r_draw.c.patch: #define rw_scale nkc_seg.scale usw.),
 * die übrigen setzt die Hülle vor jedem Aufruf. */
#define S_DC          0
#define S_STOPX      20	/* * rw_stopx */
#define S_VARIANT    22	/* Fassung der Schleife (Sprungtabelle), aus den Schaltern */
#define S_MIDTEX     24
#define S_TOPTEX     26
#define S_BOTTEX     28
#define S_CEILCOLOR  30	/* * ceilingplane_color */
#define S_FLOORCOLOR 32	/* * floorplane_color */
#define S_CENTERANG  34	/* * rw_centerangle */
#define S_OFFSET     36	/* * rw_offset */
#define S_DISTANCE   38	/* * rw_distance */
#define S_TEXCOL     40
#define S_DIDSOLID   42
#define S_X          44
#define S_MASKED     46
#define S_TOPFRAC    48	/* * topfrac … pixlowstep */
#define S_TOPSTEP    52
#define S_BOTFRAC    56
#define S_BOTSTEP    60
#define S_SCALE      64
#define S_SCALESTEP  68
#define S_PIXHIGH    72
#define S_PIXHIGHST  76
#define S_PIXLOW     80
#define S_PIXLOWST   84
#define S_CEILCLIP   88
#define S_FLOORCLIP  92
#define S_SOLIDCOL   96
#define S_MASKEDCOL 100
#define S_TAN3      104
#define S_TAN4      108
#define S_MIDTIER   112
#define S_TOPTIER   128
#define S_BOTTIER   144
#define S_SIZE      160

/* Fassungen: Decke (0 keine, 1 einfarbig, 2 Himmel) · 10 + Boden (0/1) · 5 + Wand (0 einseitig,
 * 1 zweiseitig ohne oben/unten, 2 nur oben, 3 nur unten, 4 oben und unten) */
#define SEG_VARIANTS 30

/* Zeilenabstand der Sicht im RAM (VW_STRIDE in nkc/i_nkcv.c, dort geprüft) */
#if VIEWWINDOWWIDTH == 120
#define NKC_VW_STRIDE 128
#define NKC_VW_LOG 7
#elif VIEWWINDOWWIDTH == 60
#define NKC_VW_STRIDE 64
#define NKC_VW_LOG 6
#elif VIEWWINDOWWIDTH == 30
#define NKC_VW_STRIDE 32
#define NKC_VW_LOG 5
#else
#error unsupported VIEWWINDOWWIDTH value
#endif

#ifndef __ASSEMBLER__
#include <stdint.h>

typedef struct {
	const void *tex;
	int16_t num;
	uint16_t mask;
	const uint8_t ***mapbase;
	int32_t texmid;
} nkc_tier_t;

/* braucht draw_column_vars_t aus r_main.h */
typedef struct {
	draw_column_vars_t dc;
	int16_t stopx, variant;
	int16_t midtexture, toptexture, bottomtexture;
	int16_t ceilcolor, floorcolor;
	uint16_t centerangle;
	int16_t offset, distance;
	int16_t texcol;
	int16_t didsolid;
	int16_t x;
	int16_t masked;
	int32_t topfrac, topstep, bottomfrac, bottomstep;
	int32_t scale, scalestep;
	int32_t pixhigh, pixhighstep, pixlow, pixlowstep;
	int16_t *ceilclip, *floorclip;
	uint8_t *solidcol;
	int16_t *maskedcol;
	const uint16_t *tan3;
	const int32_t *tan4;
	nkc_tier_t mid, top, bot;
} nkc_seg_t;

extern nkc_seg_t nkc_seg;

void nkc_segloop(nkc_seg_t *s);
/* fehlt die umgerechnete Spalte: zeichnen wie bisher und anlegen (r_draw.c.patch) */
void nkc_seg_miss(const void *tex, int16_t texture, int16_t texcolumn, draw_column_vars_t *dcvars);
#endif

#endif
