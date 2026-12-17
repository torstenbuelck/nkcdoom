/*
 * nkc_mouse.h – PS/2-Maus des Tang-Nano-SoC (siehe nkc_mouse.c).
 * Copyright (C) 2026 Torsten Bülck und Claude – GPL v2 oder neuer (wie Doom8088).
 */
#ifndef NKC_MOUSE_H
#define NKC_MOUSE_H

#include "d_ticcmd.h"

void nkc_mouse_init(int argc, const char * const *argv);
int  nkc_mouse_enabled(void);
void nkc_mouse_tick(void);                  /* im Timer-Interrupt */
void I_MouseTiccmd(ticcmd_t *cmd, int16_t *forward, int16_t speed);

#endif
