/*
 * nkc_log.h – Bildschirmausgabe mitschreiben (Rückkanal für Tests).
 *
 * Wird per -include vor jede Quelldatei gesetzt: printf und vprintf gehen dann über
 * nkc_log_*, schreiben auf die Konsole und zusätzlich in einen Puffer. nkc_log_save()
 * legt den Puffer beim Programmende als DOOMLOG.TXT auf dem aktuellen Laufwerk ab,
 * vor dem Umschalten auf die Grafik zusätzlich als DOOMSTRT.TXT (Startprotokoll).
 *
 * Copyright (C) 2026 Torsten Bülck und Claude – GPL v2 oder neuer (wie Doom8088).
 */
#ifndef NKC_LOG_H
#define NKC_LOG_H

#include <stdarg.h>
#include <stdio.h>

int  nkc_log_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
int  nkc_log_vprintf(const char *fmt, va_list ap);
int  nkc_log_only(const char *fmt, ...) __attribute__((format(printf, 1, 2)));   /* ohne Schirm */
void nkc_log_save(void);                    /* DOOMLOG.TXT (Programmende) */
void nkc_log_save_as(const char *file);

#define printf  nkc_log_printf
#define vprintf nkc_log_vprintf

#endif
