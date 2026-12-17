/*
 * wadio.h – WAD-Zugriff über JADOS statt stdio (nur für w_wad.c, per -include).
 *
 * Die newlib des NKC kennt keine Dateien (open/read/lseek nur für Konsole und
 * Schnittstelle). w_wad.c braucht nur fopen, fseek und fread; diese werden hier auf
 * die JADOS-Funktionen in jfile.c umgelenkt.
 *
 * Copyright (C) 2026 Torsten Bülck und Claude – GPL v2 oder neuer (wie Doom8088).
 */
#ifndef NKC_WADIO_H
#define NKC_WADIO_H

#include <stdint.h>
#include <stdio.h>

FILE *jfile_open(const char *name);
int   jfile_seek(FILE *fp, uint32_t pos);
void  jfile_read(void *dest, uint32_t length, FILE *fp);

#define fopen(name, mode)        jfile_open(name)
#define fseek(fp, pos, whence)   jfile_seek(fp, pos)
#define fread(p, size, n, fp)    jfile_read(p, (uint32_t)(size) * (n), fp)

#endif
