/*
 * nkc_mouse.c – PS/2-Maus des Tang-Nano-SoC für Doom (Drehen, Tasten).
 *
 * PS2Mouse.vhd, Ports 0x88–0x8F (Emulation: mouse.c):
 *   0x8B Tasten: Bit 7 links, 6 rechts, 5 Mitte, gedrückt = 0
 *   0x8C runter, 0x8D hoch, 0x8E rechts, 0x8F links: 8-Bit-Zähler (je Richtung,
 *        Betrag der PS/2-Bewegung / 4)
 *   Schreiben 0x8D: Zähler in die Register übernehmen; Schreiben 0x8E: Zähler löschen
 *
 * Doom8088 hat keine Mausunterstützung mehr; patches/g_game.c.patch ruft in
 * G_BuildTiccmd I_MouseTiccmd() auf. Belegung wie im Original-Doom (mouseb_fire = links,
 * mouseb_forward = Mitte) mit einer Änderung: rechts = vorwärts, weil die Tastatur des NKC
 * kein Halten mehrerer Tasten kennt; die mittlere Taste ist Benutzen.
 *   /NOMOUSE        Maus aus
 *   /MOUSESPEED n   Drehung je Zählschritt (Standard 128, wie das Original bei 4 PS/2-
 *                   Schritten je Zählschritt: 512 Schritte = 360°; die Hardware liefert
 *                   etwa einen Schritt je mm, die Emulation einen je Bildpunkt)
 *   /MOUSEY         Maus vor/zurück = gehen (wie das Original; Standard aus)
 * Die Tasten fragt zusätzlich der Timer-Interrupt ab (nkc_mouse_tick), damit kurze Klicks
 * zwischen zwei Doom-Takten nicht verloren gehen.
 *
 * Copyright (C) 2026 Torsten Bülck und Claude
 *
 * This program is free software; you can redistribute it and/or modify it under the
 * terms of the GNU General Public License as published by the Free Software Foundation;
 * either version 2 of the License, or (at your option) any later version.
 */
#include <stdint.h>
#include <stdlib.h>

#include "doomdef.h"
#include "d_ticcmd.h"
#include "d_event.h"

#include "nkc_mouse.h"
#include "nkc_joy.h"
#include "nkc_timer.h"

#define NKC_IO(port)  (*(volatile uint8_t *)((0xFFFFFF00UL | (uint32_t)(port)) * 2UL))

#define PORT_M_KEYS   0x8B
#define PORT_M_DOWN   0x8C
#define PORT_M_UP     0x8D          /* schreiben: übernehmen */
#define PORT_M_RIGHT  0x8E          /* schreiben: löschen */
#define PORT_M_LEFT   0x8F

#define BTN_LEFT      0x80
#define BTN_RIGHT     0x40
#define BTN_MIDDLE    0x20

/* nach längerer Pause (Menü, Ladezeit) die aufgelaufene Bewegung verwerfen (Spieltakte, 35 Hz) */
#define STALE_TICS    (35 / 4)

static int enabled = 1;
static int mouse_y;
static int16_t speed_x = 128;
static int32_t last_poll;           /* Spieltakt der letzten Abfrage */
static volatile uint8_t pressed;     /* seit der letzten Abfrage gedrückte Tasten (Bits = 1) */


/* im Timer-Interrupt (140 Hz): kurze Klicks zwischen zwei Doom-Takten nicht verlieren */
void nkc_mouse_tick(void)
{
	if (enabled)
		pressed |= (uint8_t)~NKC_IO(PORT_M_KEYS);
}


void nkc_mouse_init(int argc, const char * const *argv)
{
	for (int i = 1; i < argc; i++)
	{
		if (!stricmp(argv[i], "-nomouse"))
			enabled = 0;
		else if (!stricmp(argv[i], "-mousey"))
			mouse_y = 1;
		else if (!stricmp(argv[i], "-mousespeed") && i + 1 < argc)
		{
			int v = atoi(argv[i + 1]);
			if (v > 0 && v < 1000)
				speed_x = (int16_t)v;
		}
	}
	if (enabled)
		NKC_IO(PORT_M_RIGHT) = 0;          /* Zähler löschen */
	last_poll = nkc_timer_ticks >> 2;
}


int nkc_mouse_enabled(void)
{
	return enabled;
}


void I_MouseTiccmd(ticcmd_t *cmd, int16_t *forward, int16_t speed)
{
	nkc_joy_ticcmd(cmd, forward, speed);     /* Joystick an der IOE (nkc_joy.c) */

	if (!enabled)
		return;

	/*
	 * Doom8088 baut je Bild für jeden verstrichenen Spieltakt einen Befehl, direkt
	 * hintereinander, in dasselbe netcmd (memset je Aufruf); alle Takte des Bildes nehmen
	 * den zuletzt gebauten. Würden wir bei jedem Aufruf lesen und löschen, fände der letzte
	 * 0 vor – Drehung und kurze Klicks gingen bei mehr als einem Takt je Bild verloren
	 * (am Tang praktisch immer, in der schnellen Emulation nie). Deshalb nur lesen, wenn ein
	 * neuer Spieltakt begonnen hat, und den Wert je Takt in allen Aufrufen einsetzen.
	 */
	static int16_t turn_tic, fwd_tic;
	static uint8_t buttons;
	int32_t now = nkc_timer_ticks >> 2;           /* Spieltakte (I_GetTime) */

	if (now != last_poll)
	{
		NKC_IO(PORT_M_UP) = 0;                 /* Zähler übernehmen */
		uint8_t right = NKC_IO(PORT_M_RIGHT);
		uint8_t left  = NKC_IO(PORT_M_LEFT);
		uint8_t up    = NKC_IO(PORT_M_UP);
		uint8_t down  = NKC_IO(PORT_M_DOWN);
		uint16_t sr = nkc_irq_off();
		buttons = (uint8_t)(pressed | (uint8_t)~NKC_IO(PORT_M_KEYS));
		pressed = 0;
		nkc_irq_restore(sr);
		NKC_IO(PORT_M_RIGHT) = 0;              /* löschen */

		int32_t tics = now - last_poll;
		last_poll = now;
		if (tics > STALE_TICS)
			turn_tic = fwd_tic = 0;
		else
		{
			int16_t dx = (int16_t)right - (int16_t)left;
			int16_t dy = (int16_t)up - (int16_t)down;
			turn_tic = (int16_t)(-(int32_t)dx * speed_x / tics);
			fwd_tic  = mouse_y ? (int16_t)(dy * 2 / tics) : 0;
		}
	}

	cmd->angleturn += turn_tic;
	*forward += fwd_tic;
	if (buttons & BTN_LEFT)
		cmd->buttons |= BT_ATTACK;
	if (buttons & BTN_RIGHT)
		*forward += speed ? 0x32 : 0x19;   /* forwardmove[speed] */
	if (buttons & BTN_MIDDLE)
		cmd->buttons |= BT_USE;
}
