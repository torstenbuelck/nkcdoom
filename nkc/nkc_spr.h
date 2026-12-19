/*
 * nkc_spr.h – Sprite-Spalten in Assembler (nkc/nkc_sprite.S), 19.12.2026.
 * Copyright (C) 2026 Torsten Bülck und Claude – GPL v2 oder neuer (wie Doom8088).
 *
 * R_DrawVisSprite (patches/r_draw.c.patch) füllt den Block und ruft nkc_vissprite statt der
 * Spaltenschleife mit R_DrawMaskedColumn/R_DrawColumnSprite (nicht für Fuzz). Abstände für
 * C und Assembler; r_draw.c prüft sie mit _Static_assert.
 */
#ifndef NKC_SPR_H
#define NKC_SPR_H

#define SP_PATCH     0	/* const patch_t * */
#define SP_COLORMAP  4
#define SP_FRAC      8	/* vis->startfrac, läuft mit */
#define SP_XISCALE  12
#define SP_TOPSCREEN 16	/* sprtopscreen */
#define SP_SCALE    20	/* spryscale */
#define SP_FCLIP    24	/* mfloorclip */
#define SP_CCLIP    28	/* mceilingclip */
#define SP_X        32	/* vis->x1 */
#define SP_FRACSTEP 34
#define SP_B7       36	/* (uint16_t)(texturemid >> COLEXTRABITS) */
#define SP_PAD      38
#define SP_END      40	/* nur nkc_sprite.S: Endadresse der laufenden Spalte */
#define SP_SIZE     44

#ifndef __ASSEMBLER__
#include <stdint.h>

typedef struct {
	const void *patch;
	const uint8_t *colormap;
	int32_t frac, xiscale;
	int32_t topscreen, scale;
	const int16_t *fclip, *cclip;
	int16_t x;
	uint16_t fracstep;
	uint16_t b7;
	int16_t pad;
	uint8_t *end;
} nkc_spr_t;

void nkc_vissprite(nkc_spr_t *p);
#endif

#endif
