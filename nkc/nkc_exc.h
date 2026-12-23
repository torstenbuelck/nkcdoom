/*
 * nkc_exc.h – Ausnahmen des 68000 abfangen und melden (siehe nkc_exc.c).
 * Copyright (C) 2026 Torsten Bülck und Claude – GPL v2 oder neuer (wie Doom8088).
 */
#ifndef NKC_EXC_H
#define NKC_EXC_H

void nkc_exc_install(void);
void nkc_exc_restore(void);
extern void (*nkc_exc_hook)(void);   /* bei einer Ausnahme vor der Meldung (Tastatur zurück) */
extern void (*nkc_exc_hook_video)(void);   /* ebenso, Grafikmodus zurück (8 bpp) */

#endif
