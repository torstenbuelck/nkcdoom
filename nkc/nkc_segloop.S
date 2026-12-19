/*
 * nkc_segloop.S – R_RenderSegLoop (r_draw.c) in Assembler, 19.12.2026.
 * Copyright (C) 2026 Torsten Bülck und Claude – GPL v2 oder neuer (wie Doom8088).
 *
 * Gleiche Rechnung wie die C-Fassung in Doom8088ST/r_draw.c (FLAT_SPAN, ohne FLAT_WALL),
 * Schritt für Schritt; Prüfung über make EXTRA=-DFRAME_CRC (gleiche Summe wie mit C).
 * Zustand im Block nkc_seg (nkc/nkc_seg.h); Dooms Variablen der Schleife liegen dort selbst.
 * 68020: divu.l/muls.l; 68000: __udivsi3/__mulsi3 wie gcc (nur für die Emulation).
 *
 * Am TG68 kostet jeder Speicherzugriff 7–12 Takte (BENCH, 16./19.12.2026), ein Registerbefehl 3.
 * Deshalb gibt es die Schleife in 30 Fassungen (Makro SEGVAR): Die Schalter eines Wandstücks
 * (Decke keine/einfarbig/Himmel, Boden ja/nein, Wand einseitig/zweiseitig mit oben/unten)
 * stehen fest, statt sie in jeder Spalte aus dem Block zu lesen; die Hülle in r_draw.c wählt
 * die Fassung (S_VARIANT). Boden, Decke und die Texturspalte stehen direkt in der Schleife.
 * Wände aus umgerechneten Spalten (nkc_texmap, ohne Colormap je Pixel, .Lwallm); fehlt eine,
 * zeichnet nkc_seg_miss (C) wie bisher und legt sie an.
 * Marken nkc_seg_* (ohne .L) teilen die Zeit im Profiler (make PROFILE=1) auf die Abschnitte auf.
 *
 * Register in der Schleife (über Aufrufe erhalten):
 *   a5 Block   a2 &ceilingclip[x]   a3 &floorclip[x]   a4 x
 *   d6 topfrac  d5 bottomfrac  d4 yl  d3 yh  d2 cc_rwx  d7 fc_rwx
 *   dc.x steht nur vor Aufrufen nach C (R_DrawSky, nkc_seg_miss) im Block.
 */
#include "nkc_seg.h"

#define NKC_VIEWH 128	/* VIEWWINDOWHEIGHT, geprüft in r_draw.c */
#define CENTERY 64	/* VIEWWINDOWHEIGHT / 2 */

	.text
	.even
	.globl	nkc_segloop
nkc_segloop:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	move.l	48(%sp),%a5
	move.w	S_X(%a5),%d0
	cmp.w	S_STOPX(%a5),%d0
	jge	.Lend
	move.w	%d0,%a4			/* x */
	ext.l	%d0
	add.l	%d0,%d0
	move.l	S_CEILCLIP(%a5),%a2
	add.l	%d0,%a2
	move.l	S_FLOORCLIP(%a5),%a3
	add.l	%d0,%a3
	move.l	S_TOPFRAC(%a5),%d6
	move.l	S_BOTFRAC(%a5),%d5
	move.w	S_VARIANT(%a5),%d0
	add.w	%d0,%d0
	move.w	.Lvtab(%pc,%d0.w),%d0
	jmp	.Lvtab(%pc,%d0.w)
.Lvtab:
	.irp	c,0,1,2
	.irp	f,0,1
	.irp	w,0,1,2,3,4
	.word	.Lv\c\f\w-.Lvtab
	.endr
	.endr
	.endr

.Lfin:
	move.l	%d6,S_TOPFRAC(%a5)
	move.l	%d5,S_BOTFRAC(%a5)
.Lend:
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts


/* Einfarbige Spalte wie R_DrawColumnFlat (nkc/i_nkcv.c): d0.w = yl, d1.w = yh (yl <= yh),
 * Farbe im unteren Byte des Wortes coloroff(a5). Einsprung in einen 16fach entrollten Block
 * (Platz k = -Anzahl & 15, jeder Befehl 4 Byte), Ende über die Endadresse in a6.
 * Ändert d0, d1, a0, a6. */
	.macro	FLAT coloroff
	sub.w	%d0,%d1
	addq.w	#1,%d1			/* Anzahl */
	lsl.w	#NKC_VW_LOG,%d0
	add.w	%a4,%d0
	lea	viewwindow,%a0
	add.w	%d0,%a0			/* Ziel = viewwindow + x + yl * Zeilenabstand */
	move.w	%d1,%d0
	lsl.w	#NKC_VW_LOG,%d0
	lea	0(%a0,%d0.w),%a6	/* Endadresse */
	move.b	\coloroff+1(%a5),%d0	/* Farbe */
	neg.w	%d1
	and.w	#15,%d1			/* k */
	lsl.w	#NKC_VW_LOG,%d1
	sub.w	%d1,%a0			/* k Plätze vor dem ersten Pixel */
	lsr.w	#NKC_VW_LOG-2,%d1	/* 4 k: alle Blöcke 4 Byte, keine Tabelle */
	jmp	.Lfb\@(%pc,%d1.w)
.Lfb\@:
	.word	0x1140,0		/* move.b %d0,0(%a0) – gas machte daraus (%a0), 2 Byte */
	.irp	n,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
	move.b	%d0,\n*NKC_VW_STRIDE(%a0)
	.endr
	lea	16*NKC_VW_STRIDE(%a0),%a0
	cmp.l	%a6,%a0
	jcs	.Lfb\@
	.endm


/* d0 = (rw_distance · d0) >> 16 im unteren Wort, Produkt 32 Bit (Überlauf wie in C
 * abgeschnitten). Ändert d1 (68000: auch a0, a1). */
	.macro	TANMUL
	move.w	S_DISTANCE(%a5),%d1
	ext.l	%d1
#if defined(__mc68020__)
	muls.l	%d1,%d0
#else
	move.l	%d1,-(%sp)
	move.l	%d0,-(%sp)
	jsr	__mulsi3
	addq.l	#8,%sp
#endif
	swap	%d0
	.endm

/* texturecolumn (S_TEXCOL) und dc.fracstep für Spalte x:
 * ang = (rw_centerangle + xtoviewangleTable[x]) >> 3, vier Bereiche der Tangente,
 * texturecolumn = rw_offset ± (rw_distance · tan) >> 16 (Produkt 32 Bit wie in C),
 * fracstep = FixedReciprocal(rw_scale) >> COLEXTRABITS. Ändert d0, d1, a0, a1. */
	.macro	TEXCOLUMN
	lea	xtoviewangleTable,%a0
#if defined(__mc68020__)
	move.w	(%a0,%a4.w*2),%d0
#else
	move.w	%a4,%d0
	add.w	%d0,%d0
	move.w	0(%a0,%d0.w),%d0
#endif
	add.w	S_CENTERANG(%a5),%d0
	lsr.w	#3,%d0
	cmp.w	#1024,%d0
	jcc	1f
	move.w	#1023,%d1		/* 0..1023: part_4[1023 - ang], addieren */
	sub.w	%d0,%d1
	move.l	S_TAN4(%a5),%a0
#if defined(__mc68020__)
	move.l	(%a0,%d1.w*4),%d0
#else
	add.w	%d1,%d1
	add.w	%d1,%d1
	move.l	0(%a0,%d1.w),%d0
#endif
	jra	.Ltadd\@
1:
	cmp.w	#2048,%d0
	jcc	2f
	move.w	#2047,%d1		/* 1024..2047: part_3[2047 - ang], addieren */
	sub.w	%d0,%d1
	move.l	S_TAN3(%a5),%a0
	moveq	#0,%d0
#if defined(__mc68020__)
	move.w	(%a0,%d1.w*2),%d0
#else
	add.w	%d1,%d1
	move.w	0(%a0,%d1.w),%d0
#endif
	jra	.Ltadd\@
2:
	cmp.w	#3072,%d0
	jcc	3f
	sub.w	#2048,%d0		/* 2048..3071: part_3[ang - 2048], abziehen */
	move.l	S_TAN3(%a5),%a0
#if defined(__mc68020__)
	move.w	(%a0,%d0.w*2),%d1
#else
	add.w	%d0,%d0
	move.w	0(%a0,%d0.w),%d1
#endif
	moveq	#0,%d0
	move.w	%d1,%d0
	jra	.Ltsub\@
3:
	sub.w	#3072,%d0		/* ab 3072: part_4[ang - 3072], abziehen */
	move.l	S_TAN4(%a5),%a0
#if defined(__mc68020__)
	move.l	(%a0,%d0.w*4),%d0
#else
	add.w	%d0,%d0
	add.w	%d0,%d0
	move.l	0(%a0,%d0.w),%d0
#endif
.Ltsub\@:
	TANMUL
	move.w	S_OFFSET(%a5),%d1
	sub.w	%d0,%d1
	jra	.Ltdone\@
.Ltadd\@:
	TANMUL
	move.w	S_OFFSET(%a5),%d1
	add.w	%d0,%d1
.Ltdone\@:
	move.w	%d1,S_TEXCOL(%a5)
#if defined(__mc68020__)
	moveq	#-1,%d0
	divu.l	S_SCALE(%a5),%d0
#else
	move.l	S_SCALE(%a5),-(%sp)
	moveq	#-1,%d0
	move.l	%d0,-(%sp)
	jsr	__udivsi3
	addq.l	#8,%sp
#endif
	lsr.l	#7,%d0
	move.w	%d0,S_DC+DC_FRACSTEP(%a5)
	.endm


/* Eine Fassung der Schleife: c Decke (0 keine, 1 einfarbig, 2 Himmel), f Boden (0/1),
 * w Wand (0 einseitig, 1 zweiseitig ohne oben/unten, 2 nur oben, 3 nur unten, 4 beides). */
	.macro	SEGVAR c, f, w
.Ll\@:
	/* yh = bottomfrac >> 16, yl = (topfrac + FRACUNIT - 1) >> 16 */
	move.l	%d5,%d3
	swap	%d3
	move.l	%d6,%d4
	add.l	#0xffff,%d4
	swap	%d4
	move.w	(%a2),%d2		/* cc_rwx */
	move.w	(%a3),%d7		/* fc_rwx */
	move.w	%d2,%d0
	addq.w	#1,%d0			/* top = cc_rwx + 1 */
	cmp.w	%d0,%d4
	jge	1f
	move.w	%d0,%d4			/* yl = top */
1:
	.if	\c
	move.w	%d4,%d2
	subq.w	#1,%d2			/* bottom = yl - 1 */
	cmp.w	%d7,%d2
	jlt	2f
	move.w	%d7,%d2
	subq.w	#1,%d2			/* bottom = fc_rwx - 1 */
2:
	/* cc_rwx = bottom steht schon in d2 */
	cmp.w	%d2,%d0
	jgt	.Lnc\@			/* top > bottom */
	.if	\c == 2
	/* Himmel: R_DrawSky wie in C (ändert dc.colormap usw.) */
	move.w	%a4,S_DC+DC_X(%a5)
	move.w	%d0,S_DC+DC_YL(%a5)
	move.w	%d2,S_DC+DC_YH(%a5)
	pea	S_DC(%a5)
	jsr	R_DrawSky
	addq.l	#4,%sp
	.else
	move.w	%d2,%d1
	FLAT	S_CEILCOLOR
	.endif
.Lnc\@:
	.endif

	move.w	%d7,%d1
	subq.w	#1,%d1			/* bottom = fc_rwx - 1 */
	cmp.w	%d1,%d3
	jle	4f
	move.w	%d1,%d3			/* yh = bottom */
4:
	.if	\f
	move.w	%d3,%d7			/* top = max(yh, cc_rwx) + 1 */
	cmp.w	%d2,%d7
	jge	5f
	move.w	%d2,%d7
5:
	addq.w	#1,%d7			/* fc_rwx = top */
	cmp.w	%d1,%d7
	jgt	.Lnf\@
	move.w	%d7,%d0
	FLAT	S_FLOORCOLOR
.Lnf\@:
	.endif

	/* texturecolumn, fracstep (segtextured: immer mit Wandteil, sonst nur maskiert) */
	.if	\w == 1
	tst.w	S_MASKED(%a5)
	jeq	.Lnt\@
	.endif
	TEXCOLUMN
.Lnt\@:

	.if	\w == 0
	/* einseitige Wand */
	move.w	%d4,%d0
	move.w	%d3,%d1
	lea	S_MIDTIER(%a5),%a0
	jbsr	.Ltexcol
	move.w	#NKC_VIEWH,%d2
	moveq	#-1,%d7
	.else
	/* zweiseitig: oben */
	.if	(\w == 2) + (\w == 4)	/* kein | : beim m68k-gas Kommentarzeichen */
	move.l	S_PIXHIGH(%a5),%d0
	move.l	%d0,%d1
	add.l	S_PIXHIGHST(%a5),%d1
	move.l	%d1,S_PIXHIGH(%a5)
	swap	%d0			/* mid = pixhigh >> 16 */
	cmp.w	%d7,%d0
	jlt	6f
	move.w	%d7,%d0
	subq.w	#1,%d0			/* mid = fc_rwx - 1 */
6:
	cmp.w	%d4,%d0
	jlt	7f			/* mid < yl */
	move.w	%d0,%d2			/* cc_rwx = mid */
	move.w	%d0,%d1
	move.w	%d4,%d0
	lea	S_TOPTIER(%a5),%a0
	jbsr	.Ltexcol
	jra	8f
7:
	move.w	%d4,%d2
	subq.w	#1,%d2			/* cc_rwx = yl - 1 */
8:
	.elseif	\c
	move.w	%d4,%d2
	subq.w	#1,%d2
	.endif
	/* unten */
	.if	(\w == 3) + (\w == 4)
	move.l	S_PIXLOW(%a5),%d0
	move.l	%d0,%d1
	add.l	S_PIXLOWST(%a5),%d1
	move.l	%d1,S_PIXLOW(%a5)
	add.l	#0xffff,%d0
	swap	%d0			/* mid = (pixlow + FRACUNIT - 1) >> 16 */
	cmp.w	%d2,%d0
	jgt	1f
	move.w	%d2,%d0
	addq.w	#1,%d0			/* mid = cc_rwx + 1 */
1:
	cmp.w	%d3,%d0
	jgt	2f			/* mid > yh */
	move.w	%d0,%d7			/* fc_rwx = mid */
	move.w	%d3,%d1
	lea	S_BOTTIER(%a5),%a0
	jbsr	.Ltexcol
	jra	3f
2:
	move.w	%d3,%d7
	addq.w	#1,%d7			/* fc_rwx = yh + 1 */
3:
	.elseif	\f
	move.w	%d3,%d7
	addq.w	#1,%d7
	.endif
	/* Spalte zu? (markceiling || markfloor) && fc_rwx <= cc_rwx + 1 */
	.if	(\c != 0) + (\f != 0)
	move.w	%d2,%d0
	addq.w	#1,%d0
	cmp.w	%d0,%d7
	jgt	4f
	move.l	S_SOLIDCOL(%a5),%a0
	move.b	#1,0(%a0,%a4.w)
	move.w	#1,S_DIDSOLID(%a5)
4:
	.endif
	/* maskierte Mitte: texturecolumn merken */
	tst.w	S_MASKED(%a5)
	jeq	5f
	move.l	S_MASKEDCOL(%a5),%a0
	move.w	%a4,%d0
	add.w	%d0,%d0
	move.w	S_TEXCOL(%a5),0(%a0,%d0.w)
5:
	.endif

	move.l	S_SCALESTEP(%a5),%d0
	add.l	%d0,S_SCALE(%a5)
	add.l	S_TOPSTEP(%a5),%d6
	add.l	S_BOTSTEP(%a5),%d5
	move.w	%d7,(%a3)+
	move.w	%d2,(%a2)+
	addq.w	#1,%a4
	cmp.w	S_STOPX(%a5),%a4
	jlt	.Ll\@
	jra	.Lfin
	.endm

nkc_seg_vars:
	.irp	c,0,1,2
	.irp	f,0,1
	.irp	w,0,1,2,3,4
.Lv\c\f\w:
	SEGVAR	\c,\f,\w
	.endr
	.endr
	.endr


/* Wandspalte zeichnen; d0.w = yl, d1.w = yh, a0 = Wandteil (TIER_*); fracstep, texcol und
 * colormap im Block. Umgerechnete Spalte (nkc_texmap) für die aktuelle dc.colormap da?
 * Dann .Lwallm. Sonst über C (nkc_seg_miss). Spalte = texturecolumn & Maske (bei
 * zusammengesetzten Texturen schon & 0xfffc). Ändert d0, d1, a0, a1, a6. */
nkc_seg_texcol:
.Ltexcol:
	movem.l	%d2-%d4,-(%sp)
	move.l	S_DC+DC_COLORMAP(%a5),%d2
	sub.l	#fullcolormap,%d2
	lsr.l	#6,%d2			/* Colormap-Nummer * 4 */
	move.l	TIER_MAPBASE(%a0),%a1
	move.l	0(%a1,%d2.w),%d2
	jeq	.Ltexslow
	move.l	%d2,%a1
	moveq	#0,%d2
	move.w	S_TEXCOL(%a5),%d2
	and.w	TIER_MASK(%a0),%d2
#if defined(__mc68020__)
	move.l	(%a1,%d2.l*4),%d2
#else
	add.l	%d2,%d2
	add.l	%d2,%d2
	move.l	0(%a1,%d2.l),%d2
#endif
	jeq	.Ltexslow
	move.l	%d2,%a1
	jra	.Lwallm
nkc_seg_texslow:
.Ltexslow:
	move.w	%a4,S_DC+DC_X(%a5)
	move.w	%d0,S_DC+DC_YL(%a5)
	move.w	%d1,S_DC+DC_YH(%a5)
	move.l	TIER_TEXMID(%a0),S_DC+DC_TEXMID(%a5)
	pea	S_DC(%a5)
	move.w	S_TEXCOL(%a5),%d0
	ext.l	%d0
	move.l	%d0,-(%sp)
	move.w	TIER_NUM(%a0),%d0
	ext.l	%d0
	move.l	%d0,-(%sp)
	move.l	TIER_TEX(%a0),-(%sp)
	jsr	nkc_seg_miss
	lea	16(%sp),%sp
	movem.l	(%sp)+,%d2-%d4
	rts

/* Wandspalte aus einer umgerechneten Spalte (a1, 128 Byte, Farbe schon durch die Colormap)
 * wie draw_column in nkc/i_nkcv.c, nur ohne Colormap: je Pixel
 *   move.b 0(a0,d0.w),n*Zeilenabstand(a6) ; add.w d2,d1 ; addx.w d3,d0 [; and.w #127,d0]
 * frac (16 Bit) zerlegt in d0 = frac >> 9 (Index) und d1 = frac << 7; Maske nur, wenn frac
 * in der Spalte überläuft. Eingang d0 = yl, d1 = yh, a0 = Wandteil (texturemid), d2-d4 gerettet. */
nkc_seg_wall:
.Lwallm:
	move.w	%d1,%d4
	sub.w	%d0,%d4			/* Anzahl - 1 */
	jlt	.Lwmend
	move.w	%d0,%d1
	lsl.w	#NKC_VW_LOG,%d1
	add.w	%a4,%d1
	lea	viewwindow,%a6
	add.w	%d1,%a6			/* Ziel */
	move.w	S_DC+DC_FRACSTEP(%a5),%d3
	sub.w	#CENTERY,%d0
	mulu.w	%d3,%d0			/* (yl - CENTERY) * fracstep, untere 16 Bit */
	move.l	TIER_TEXMID(%a0),%d1
	asr.l	#7,%d1			/* texturemid >> COLEXTRABITS */
	add.w	%d1,%d0			/* frac */
	move.l	%a1,%a0			/* Spalte */
	move.w	%d4,%d1
	mulu.w	%d3,%d1
	moveq	#0,%d2
	move.w	%d0,%d2
	add.l	%d2,%d1			/* frac + (Anzahl - 1) * fracstep */
	swap	%d1
	tst.w	%d1
	jne	.Lwmmask

	/* ohne Maske */
	move.w	%d4,%d1
	not.w	%d1
	and.w	#15,%d1			/* k = -Anzahl & 15 */
	lsl.w	#NKC_VW_LOG,%d1
	sub.w	%d1,%a6			/* k Plätze vor dem ersten Pixel */
	lsr.w	#NKC_VW_LOG-1,%d1
	move.w	.Lwut(%pc,%d1.w),%a1
	lsr.w	#4,%d4			/* Durchläufe - 1 */
	move.w	%d3,%d2
	lsl.w	#7,%d2			/* fracstep << 7 */
	lsr.w	#8,%d3
	lsr.w	#1,%d3			/* fracstep >> 9 */
	move.w	%d0,%d1
	lsl.w	#7,%d1
	lsr.w	#8,%d0
	lsr.w	#1,%d0
	jmp	.Lwut(%pc,%a1.w)
nkc_seg_wallpix:
.Lwut:
	.irp	n,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
	.word	.Lwu\n-.Lwut
	.endr
	.irp	n,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
.Lwu\n:
	move.b	0(%a0,%d0.w),\n*NKC_VW_STRIDE(%a6)
	add.w	%d2,%d1
	addx.w	%d3,%d0
	.endr
	lea	16*NKC_VW_STRIDE(%a6),%a6
	dbra	%d4,.Lwu0
	movem.l	(%sp)+,%d2-%d4
	rts

	/* mit Maske */
nkc_seg_wallmask:
.Lwmmask:
	move.w	%d4,%d1
	not.w	%d1
	and.w	#15,%d1
	lsl.w	#NKC_VW_LOG,%d1
	sub.w	%d1,%a6
	lsr.w	#NKC_VW_LOG-1,%d1
	move.w	.Lwmt(%pc,%d1.w),%a1
	lsr.w	#4,%d4
	move.w	%d3,%d2
	lsl.w	#7,%d2
	lsr.w	#8,%d3
	lsr.w	#1,%d3
	move.w	%d0,%d1
	lsl.w	#7,%d1
	lsr.w	#8,%d0
	lsr.w	#1,%d0
	jmp	.Lwmt(%pc,%a1.w)
nkc_seg_wallmpix:
.Lwmt:
	.irp	n,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
	.word	.Lwk\n-.Lwmt
	.endr
	.irp	n,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
.Lwk\n:
	move.b	0(%a0,%d0.w),\n*NKC_VW_STRIDE(%a6)
	add.w	%d2,%d1
	addx.w	%d3,%d0
	and.w	#127,%d0
	.endr
	lea	16*NKC_VW_STRIDE(%a6),%a6
	dbra	%d4,.Lwk0
.Lwmend:
	movem.l	(%sp)+,%d2-%d4
	rts
