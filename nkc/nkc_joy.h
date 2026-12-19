/*
 * nkc_joy.h – Joystick an der IOE (siehe nkc_joy.c).
 * Copyright (C) 2026 Torsten Bülck und Claude – GPL v2 oder neuer (wie Doom8088).
 */
#ifndef NKC_JOY_H
#define NKC_JOY_H

#include "d_ticcmd.h"

const char *nkc_joy_init(int argc, const char * const *argv);  /* Name der Belegung oder NULL */
void nkc_joy_tick(void);                    /* im Timer-Interrupt */
void nkc_joy_events(void);                  /* in I_StartTic: Menü, Titel, Zwischenbilder */
void nkc_joy_ticcmd(ticcmd_t *cmd, int16_t *forward, int16_t speed);   /* im Spiel */

#endif
