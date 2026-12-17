/*
 * nkc_kbd.h – PS/2-Tastatur im Rohmodus (siehe nkc_kbd.c).
 * Copyright (C) 2026 Torsten Bülck und Claude – GPL v2 oder neuer (wie Doom8088).
 */
#ifndef NKC_KBD_H
#define NKC_KBD_H

int  nkc_kbd_init(int argc, const char * const *argv);  /* 1 = Rohmodus an */
int  nkc_kbd_active(void);
void nkc_kbd_tick(void);                    /* im Timer-Interrupt */
void nkc_kbd_events(void);                  /* in I_StartTic */
void nkc_kbd_off(void);                     /* zurück in den ASCII-Modus */

#endif
