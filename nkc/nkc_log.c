/*
 * nkc_log.c – Bildschirmausgabe mitschreiben und als DOOMLOG.TXT speichern.
 *
 * Copyright (C) 2026 Torsten Bülck und Claude
 *
 * This program is free software; you can redistribute it and/or modify it under the
 * terms of the GNU General Public License as published by the Free Software Foundation;
 * either version 2 of the License, or (at your option) any later version.
 */
#include "nkc_log.h"

/* nkc_log.h kommt per -include auch hierher; hier sind die echten Funktionen gemeint */
#undef printf
#undef vprintf

#include <stdint.h>
#include <string.h>

#include "nkc/nkc.h"
#include "jados.h"

#define LOG_SIZE 16384u         /* ganze JADOS-Sektoren */
#define LOG_NAME "DOOMLOG.TXT"

static char log_buf[LOG_SIZE] __attribute__((aligned(4)));
static unsigned log_len;


/* nur ins Protokoll, nicht auf den Schirm: Während Doom läuft, würde die Konsole sonst
 * rollen, und der Hardscroll verschiebt auch die Doom-Seite (Prüfbauten). */
int nkc_log_only(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	int m = 0;
	if (log_len < LOG_SIZE - 1)
	{
		m = vsnprintf(log_buf + log_len, LOG_SIZE - 1 - log_len, fmt, ap);
		if (m > 0)
		{
			log_len += (unsigned)m;
			if (log_len > LOG_SIZE - 1)
				log_len = LOG_SIZE - 1;
		}
	}
	va_end(ap);
	return m;
}


int nkc_log_vprintf(const char *fmt, va_list ap)
{
	va_list ap2;
	va_copy(ap2, ap);
	int n = vprintf(fmt, ap);
	if (log_len < LOG_SIZE - 1)
	{
		int m = vsnprintf(log_buf + log_len, LOG_SIZE - 1 - log_len, fmt, ap2);
		if (m > 0)
		{
			log_len += (unsigned)m;
			if (log_len > LOG_SIZE - 1)
				log_len = LOG_SIZE - 1;
		}
	}
	va_end(ap2);
	return n;
}


int nkc_log_printf(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	int n = nkc_log_vprintf(fmt, ap);
	va_end(ap);
	return n;
}


/* JADOS-Textdateien enden am ersten 0-Byte; der Rest des Sektors ist 0.
 * Schreiben über jados.h (ERASE, CREATE, WRITEREC, CLOSE wie tools/join.c), nicht über
 * jd_filesave aus nkc.h: dessen Registerliste ist unvollständig (siehe jados.h). */
void nkc_log_save_as(const char *file)
{
	static jdfcb_t fcb __attribute__((aligned(4)));
	char name[16];
	fflush(stdout);
	strncpy(name, file, sizeof(name) - 1);
	name[sizeof(name) - 1] = 0;
	uint8_t r = jados_fillfcb(&fcb, name);
	if (r != 0)
	{
		printf("%s: FILLFCB Fehler %u\r\n", file, r);
		return;
	}
	jados_erase(&fcb);                       /* 2 = gab es nicht */
	r = jados_fillfcb(&fcb, name);
	if (r == 0)
		r = jados_create(&fcb);
	if (r != 0)
	{
		printf("%s: CREATE Fehler %u\r\n", file, r);
		return;
	}
	unsigned len = (log_len + JD_BLOCKSIZE) & ~(JD_BLOCKSIZE - 1);   /* mit 0-Byte */
	if (len > LOG_SIZE)
		len = LOG_SIZE;
	jados_setdta(&fcb, log_buf);
	for (unsigned i = 0; i < len / JD_BLOCKSIZE && r == 0; i++)
		r = jados_writerec(&fcb);
	uint8_t c = jados_close(&fcb);
	if (r != 0 || c != 0)
		printf("%s: Schreibfehler %u/%u\r\n", file, r, c);
}


void nkc_log_save(void)
{
	nkc_log_save_as(LOG_NAME);
}
