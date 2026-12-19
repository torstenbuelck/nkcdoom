/*
 * nkc_sprite.S – Sprite zeichnen (R_DrawVisSprite ohne Fuzz) in Assembler, 19.12.2026.
 * Copyright (C) 2026 Torsten Bülck und Claude – GPL v2 oder neuer (wie Doom8088).
 *
 * Die Spaltenschleife von R_DrawVisSprite mit R_DrawMaskedColumn und R_DrawColumnSprite
 * (nkc/i_nkcv.c: draw_column) in einem Stück, Rechnung wie in C (Prüfung über FRAME_CRC):
 *   für jede Spalte x ab vis->x1 (bis VIEWWINDOWWIDTH oder Ende des Patches):
 *     Spalte = patch + columnofs[frac >> 16]
 *     für jeden Abschnitt (topdelta, length):
 *       topscreen = sprtopscreen + spryscale·topdelta, bottomscreen = topscreen + spryscale·length
 *       yh = (bottomscreen - 1) >> 16, yl = (topscreen + 0xFFFF) >> 16, an mfloorclip/mceilingclip
 *       geklippt; bei yl <= yh < VIEWWINDOWHEIGHT die Spalte mit der Colormap zeichnen,
 *       frac16 = (texturemid >> 7) - topdelta·512 + (yl - 64)·fracstep
 *     frac += xiscale
 * spryscale·Byte: 68020 muls.l, 68000 zwei mulu.w (gleiches Ergebnis mod 2^32, kein __mulsi3).
 *
 * Register: a5 Block (nkc_spr.h), a3 Patch, a4 x, a2 Abschnitt, a1 Colormap, a0 Quelle,
 *   a6 Ziel; d2 fracstep << 7, d3 fracstep >> 9, d5 mfloorclip[x], d6 mceilingclip[x].
 * Pixel: move.b 0(a0,d0.w),d4 ; move.b 0(a1,d4.w),n·Zeilenabstand(a6) ; add.w d2,d1 ;
 *   addx.w d3,d0 [; and.w #127,d0] – Blöcke gleich lang (14 bzw. 18 Byte), Einsprung ohne
 *   Tabelle, Ende über die Endadresse (SP_END).
 */
#include "nkc_seg.h"	/* NKC_VW_STRIDE, NKC_VW_LOG */
#include "nkc_spr.h"

#define VIEWH 128	/* VIEWWINDOWHEIGHT, geprüft in r_draw.c */
#define CENTERY 64

/* dst = spryscale · src (src: Byte, oberes Wort 0), tmp wird zerstört */
	.macro	MULSCALE src, dst, tmp
#if defined(__mc68020__)
	move.l	SP_SCALE(%a5),\dst
	muls.l	\src,\dst
#else
	move.l	SP_SCALE(%a5),\dst
	move.w	\dst,\tmp
	mulu.w	\src,\tmp		/* untere Hälfte · src */
	swap	\dst
	mulu.w	\src,\dst		/* obere Hälfte · src */
	swap	\dst
	clr.w	\dst
	add.l	\tmp,\dst
#endif
	.endm

/* 16 Pixel, Block 0 von Hand kodiert (gas machte aus 0(%a6) (%a6), dann wären die Blöcke
 * ungleich lang); m = Maske (and.w #127,%d0) oder leer */
	.macro	PIXBLOCKS m
	move.b	0(%a0,%d0.w),%d4
	.word	0x1D71,0x4000,0x0000	/* move.b 0(%a1,%d4.w),0(%a6) */
	add.w	%d2,%d1
	addx.w	%d3,%d0
	\m
	.irp	n,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
	move.b	0(%a0,%d0.w),%d4
	move.b	0(%a1,%d4.w),\n*NKC_VW_STRIDE(%a6)
	add.w	%d2,%d1
	addx.w	%d3,%d0
	\m
	.endr
	.endm

	.text
	.even
	.globl	nkc_vissprite
nkc_vissprite:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	move.l	48(%sp),%a5
	move.l	SP_PATCH(%a5),%a3
	move.l	SP_COLORMAP(%a5),%a1
	move.w	SP_X(%a5),%a4
	move.w	SP_FRACSTEP(%a5),%d3
	move.w	%d3,%d2
	lsl.w	#7,%d2			/* fracstep << 7 */
	lsr.w	#8,%d3
	lsr.w	#1,%d3			/* fracstep >> 9 */

.Lcol:
	cmp.w	#VIEWWINDOWWIDTH,%a4
	jge	.Ldone
	move.l	SP_FRAC(%a5),%d0
	swap	%d0			/* frac >> 16 (frac >= 0) */
#if defined(__mc68020__)
	move.l	8(%a3,%d0.w*4),%d0	/* columnofs[] */
#else
	add.w	%d0,%d0
	add.w	%d0,%d0
	move.l	8(%a3,%d0.w),%d0
#endif
	lea	0(%a3,%d0.l),%a2	/* erster Abschnitt */
	move.l	SP_FCLIP(%a5),%a0
#if defined(__mc68020__)
	move.w	(%a0,%a4.w*2),%d5
	move.l	SP_CCLIP(%a5),%a0
	move.w	(%a0,%a4.w*2),%d6
#else
	move.w	%a4,%d0
	add.w	%d0,%d0
	move.w	0(%a0,%d0.w),%d5
	move.l	SP_CCLIP(%a5),%a0
	move.w	0(%a0,%d0.w),%d6
#endif

.Lpost:
	moveq	#0,%d0
	move.b	(%a2),%d0		/* topdelta */
	cmp.w	#0xff,%d0
	jeq	.Lnextcol
	MULSCALE %d0,%d1,%d4
	add.l	SP_TOPSCREEN(%a5),%d1	/* topscreen */
	moveq	#0,%d7
	move.b	1(%a2),%d7		/* length */
	MULSCALE %d7,%d4,%d0
	add.l	%d1,%d4			/* bottomscreen */
	subq.l	#1,%d4
	swap	%d4			/* yh = (bottomscreen - 1) >> 16 */
	add.l	#0xffff,%d1
	swap	%d1			/* yl = (topscreen + FRACUNIT - 1) >> 16 */
	cmp.w	%d5,%d4
	jlt	1f
	move.w	%d5,%d4
	subq.w	#1,%d4			/* yh = mfloorclip[x] - 1 */
1:
	cmp.w	%d6,%d1
	jgt	2f
	move.w	%d6,%d1
	addq.w	#1,%d1			/* yl = mceilingclip[x] + 1 */
2:
	cmp.w	%d4,%d1
	jgt	.Lnextpost		/* yl > yh */
	cmp.w	#VIEWH,%d4
	jge	.Lnextpost		/* yh >= VIEWWINDOWHEIGHT */
	sub.w	%d1,%d4
	move.w	%d4,%d7			/* Anzahl - 1 */
	/* frac16 = (texturemid >> 7) - topdelta · 512 + (yl - CENTERY) · fracstep */
	move.w	%d1,%d4
	sub.w	#CENTERY,%d4
	mulu.w	SP_FRACSTEP(%a5),%d4
	add.w	SP_B7(%a5),%d4
	moveq	#0,%d0
	move.b	(%a2),%d0
	lsl.w	#8,%d0
	add.w	%d0,%d0
	sub.w	%d0,%d4
	/* Ziel, Endadresse */
	lsl.w	#NKC_VW_LOG,%d1
	add.w	%a4,%d1
	lea	viewwindow,%a6
	add.w	%d1,%a6
	move.w	%d7,%d0
	addq.w	#1,%d0
	lsl.w	#NKC_VW_LOG,%d0
	lea	0(%a6,%d0.w),%a0
	move.l	%a0,SP_END(%a5)
	/* frac läuft über? frac + (Anzahl - 1) · fracstep > 0xFFFF → mit Maske */
	move.w	%d7,%d0
	mulu.w	SP_FRACSTEP(%a5),%d0
	moveq	#0,%d1
	move.w	%d4,%d1
	add.l	%d1,%d0
	swap	%d0
	tst.w	%d0
	jne	.Lmask

	/* ohne Maske: k = -Anzahl & 15 Plätze vor dem ersten Pixel, Einsprung k · 14 */
	move.w	%d7,%d1
	not.w	%d1
	and.w	#15,%d1
	move.w	%d1,%d0
	lsl.w	#NKC_VW_LOG,%d0
	sub.w	%d0,%a6
	move.w	%d1,%d7
	lsl.w	#4,%d7
	add.w	%d1,%d1
	sub.w	%d1,%d7			/* k · 14 */
	move.w	%d4,%d1
	lsl.w	#7,%d1			/* frac << 7 */
	move.w	%d4,%d0
	lsr.w	#8,%d0
	lsr.w	#1,%d0			/* frac >> 9 */
	moveq	#0,%d4
	lea	3(%a2),%a0		/* Quelle */
	jmp	.Lu(%pc,%d7.w)
.Lu:
	PIXBLOCKS
	lea	16*NKC_VW_STRIDE(%a6),%a6
	cmp.l	SP_END(%a5),%a6
	jcs	.Lu
	jra	.Lnextpost

	/* mit Maske: Blöcke 18 Byte, Einsprung k · 18 */
.Lmask:
	move.w	%d7,%d1
	not.w	%d1
	and.w	#15,%d1
	move.w	%d1,%d0
	lsl.w	#NKC_VW_LOG,%d0
	sub.w	%d0,%a6
	move.w	%d1,%d7
	lsl.w	#4,%d7
	add.w	%d1,%d1
	add.w	%d1,%d7			/* k · 18 */
	move.w	%d4,%d1
	lsl.w	#7,%d1
	move.w	%d4,%d0
	lsr.w	#8,%d0
	lsr.w	#1,%d0
	moveq	#0,%d4
	lea	3(%a2),%a0
	jmp	.Lm(%pc,%d7.w)
.Lm:
	PIXBLOCKS "and.w #127,%d0"
	lea	16*NKC_VW_STRIDE(%a6),%a6
	cmp.l	SP_END(%a5),%a6
	jcs	.Lm

.Lnextpost:
	moveq	#0,%d0
	move.b	1(%a2),%d0
	lea	4(%a2,%d0.w),%a2	/* nächster Abschnitt: length + 4 */
	jra	.Lpost

.Lnextcol:
	move.l	SP_FRAC(%a5),%d0
	add.l	SP_XISCALE(%a5),%d0
	move.l	%d0,SP_FRAC(%a5)
	jmi	.Ldone			/* frac < 0 */
	swap	%d0
	cmp.w	(%a3),%d0
	jge	.Ldone			/* (frac >> 16) >= patch->width */
	addq.w	#1,%a4
	jra	.Lcol

.Ldone:
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts
