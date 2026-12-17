// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Torsten Bülck und Claude
//
// dp2wav – PC-Speaker-Effekte (DP*-Lumps) eines Doom8088ST-WADs so hörbar machen,
// wie der NKC sie spielt: je Takt (140 Hz) ein Periodenwert für Ton A des AY-3-8910
// mit 2 MHz, Lautstärke wie in nkc/i_nkc.c. Klang über Ayumi (wie die Emulation).
//
//   dp2wav WAD AUSGABE.wav [-pc] LUMP...      z. B. dp2wav DOOMST16.WAD x.wav DPPISTOL DPSHOTGN
//
// -pc: zum Vergleich ein idealer PC-Lautsprecher (Rechteck mit derselben Frequenz).
// Zwischen den Effekten 0,4 s Pause.

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ayumi.h"

#define RATE    44100
#define TICK    140
#define VOLUME  10

static uint8_t *wad;
static long wadlen;

static unsigned be16(const uint8_t *p) { return (p[0] << 8) | p[1]; }
static unsigned long be32(const uint8_t *p) { return ((unsigned long)be16(p) << 16) | be16(p + 2); }

// Doom8088-WAD: Kopf "IWAD", int16 Anzahl, int16 0, int32 Verzeichnis;
// Eintrag: int32 Position, uint16 Größe, 2 Byte, 8 Byte Name
static const uint8_t *find(const char *name, unsigned *size)
{
	unsigned n = be16(wad + 4);
	unsigned long dir = be32(wad + 8);
	for (unsigned i = 0; i < n; i++) {
		const uint8_t *e = wad + dir + 16 * i;
		if (strncmp((const char *)e + 8, name, 8) == 0) {
			*size = be16(e + 4);
			return wad + be32(e);
		}
	}
	return NULL;
}

static void put16(FILE *f, unsigned v) { fputc(v & 0xFF, f); fputc((v >> 8) & 0xFF, f); }
static void put32(FILE *f, uint32_t v) { put16(f, v & 0xFFFF); put16(f, v >> 16); }

static short *buf;
static long nsamp, cap;

static void emit(double v)
{
	if (nsamp == cap) {
		cap = cap ? cap * 2 : RATE;
		buf = realloc(buf, cap * sizeof *buf);
	}
	if (v > 1) v = 1;
	if (v < -1) v = -1;
	buf[nsamp++] = (short)(v * 32000);
}

int main(int argc, char **argv)
{
	if (argc < 4) {
		fprintf(stderr, "dp2wav WAD AUSGABE.wav [-pc] LUMP...\n");
		return 1;
	}
	FILE *f = fopen(argv[1], "rb");
	if (!f) { perror(argv[1]); return 1; }
	fseek(f, 0, SEEK_END); wadlen = ftell(f); fseek(f, 0, SEEK_SET);
	wad = malloc(wadlen);
	if (fread(wad, 1, wadlen, f) != (size_t)wadlen) return 1;
	fclose(f);

	int pc = 0, first = 3;
	if (strcmp(argv[3], "-pc") == 0) { pc = 1; first = 4; }

	struct ayumi ay;
	ayumi_configure(&ay, 0, 2000000, RATE);
	ayumi_set_pan(&ay, 0, 0.5, 0);
	ayumi_set_mixer(&ay, 0, 0, 1, 0);         // Ton A an, Rauschen aus
	ayumi_set_mixer(&ay, 1, 1, 1, 0);
	ayumi_set_mixer(&ay, 2, 1, 1, 0);
	double phase = 0;
	const int per_tick = RATE / TICK;

	for (int a = first; a < argc; a++) {
		unsigned size;
		const uint8_t *l = find(argv[a], &size);
		if (!l) { fprintf(stderr, "%s nicht gefunden\n", argv[a]); continue; }
		unsigned len = be16(l);
		printf("%-8s %3u Takte (%.2f s):", argv[a], len, len / (double)TICK);
		for (unsigned t = 0; t < len; t++) {
			unsigned period = be16(l + 2 + 2 * t);
			if (t < 12) printf(" %u", period);
			double hz = period ? 2000000.0 / 16 / period : 0;
			ayumi_set_tone(&ay, 0, period);
			ayumi_set_volume(&ay, 0, VOLUME);
			for (int s = 0; s < per_tick; s++) {
				if (pc) {
					if (hz > 0) {
						phase += hz / RATE;
						phase -= floor(phase);
						emit(phase < 0.5 ? 0.25 : -0.25);
					} else
						emit(0);
				} else {
					ayumi_process(&ay);
					ayumi_remove_dc(&ay);
					emit(ay.left * 1.5);
				}
			}
		}
		printf("%s\n", len > 12 ? " ..." : "");
		ayumi_set_volume(&ay, 0, 0);
		for (int s = 0; s < RATE * 4 / 10; s++) {
			if (pc) emit(0);
			else { ayumi_process(&ay); ayumi_remove_dc(&ay); emit(ay.left * 1.5); }
		}
	}

	f = fopen(argv[2], "wb");
	if (!f) { perror(argv[2]); return 1; }
	fwrite("RIFF", 1, 4, f); put32(f, 36 + nsamp * 2); fwrite("WAVEfmt ", 1, 8, f);
	put32(f, 16); put16(f, 1); put16(f, 1); put32(f, RATE); put32(f, RATE * 2);
	put16(f, 2); put16(f, 16); fwrite("data", 1, 4, f); put32(f, nsamp * 2);
	fwrite(buf, 2, nsamp, f);
	fclose(f);
	return 0;
}
