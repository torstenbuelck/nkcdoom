/*
 * nkc_joy.c – Joystick an der IOE (Port 0x30, Eingabeport A) für Doom.
 *
 * Wie Mondbuggy: Bit 0–4 = vier Richtungen und ein Feuerknopf, Belegung je nach Karte:
 *   /J    echte IOE (Nutzer):     Bit 0 links, 1 rechts, 2 hoch, 3 runter, 4 Feuer
 *   /JN   NKC-Buch und Emulation: Bit 0 rechts, 1 links, 2 hoch, 3 runter, 4 Feuer
 *   /JA   Atari:                  Bit 0 hoch, 1 runter, 2 links, 3 rechts, 4 Feuer
 * Ohne Schalter bleibt der Joystick aus (ohne IOE liest Port 0x30 irgendetwas).
 * Die Polarität ergibt sich beim Start aus dem Ruhewert (Stick dabei nicht bewegen):
 * überwiegend gesetzte Bits → gedrückt = 0 (echte IOE), sonst gedrückt = 1 (Emulation).
 *
 * Im Spiel geht der Joystick direkt in den Spielbefehl (über I_MouseTiccmd, also
 * patches/g_game.c.patch), damit er sich nicht mit der Haltezählung der Tastatur in die
 * Quere kommt: hoch/runter gehen (Umschalt bzw. Strg+Cursor rennt), links/rechts drehen
 * (erst langsam, nach 6 Spieltakten schnell, wie die Tasten), Feuer schießt.
 * In Menü, Titel und Zwischenbildern erzeugt er Tastendrücke: Richtungen = Cursor (gehalten
 * mit Wiederholung), Feuer = Return (Auswahl; auf dem Titel öffnet jede Taste das Menü).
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
#include "d_main.h"
#include "globdata.h"

#include "nkc_joy.h"
#include "nkc_timer.h"

#define NKC_IO(port)  (*(volatile uint8_t *)((0xFFFFFF00UL | (uint32_t)(port)) * 2UL))

#define PORT_IOE_A    0x30

/* normierte Bits (unabhängig von der Karte) */
#define J_UP     0x01
#define J_DOWN   0x02
#define J_LEFT   0x04
#define J_RIGHT  0x08
#define J_FIRE   0x10
#define J_ALL    0x1F

#define SLOWTURNTICS  6                       /* wie g_game.c */
#define REPEAT_FIRST  (NKC_TIMER_HZ * 3 / 10) /* Menü: Wiederholung nach 300 ms … */
#define REPEAT_NEXT   (NKC_TIMER_HZ / 10)     /* … dann alle 100 ms */

typedef struct {
	const char *name;
	uint8_t up, down, left, right, fire;      /* Bitmasken am Port */
} layout_t;

static const layout_t layouts[] = {
	{ "IOE",          0x04, 0x08, 0x01, 0x02, 0x10 },
	{ "NKC-Buch",     0x04, 0x08, 0x02, 0x01, 0x10 },
	{ "Atari",        0x01, 0x02, 0x04, 0x08, 0x10 },
};

static const layout_t *layout;              /* NULL = aus */
static uint8_t invert;                      /* 0x1F: gedrückt = 0 */
static volatile uint8_t fire_latch;         /* Feuer seit der letzten Abfrage gedrückt */

/* Menü-Tasten: je normiertem Bit die gerade gedrückt gemeldete Doom-Taste */
static const int16_t menu_key[5] = { KEYD_UP, KEYD_DOWN, KEYD_LEFT, KEYD_RIGHT, KEYD_A };
static uint8_t  menu_down;                  /* normierte Bits, für die ein keydown aus ist */
static int32_t  menu_repeat;                /* Timer-Takt der nächsten Wiederholung */

/* Spiel */
static int32_t  last_tic;
static int16_t  turnheld;
static uint8_t  tic_bits;


static uint8_t joy_read(void)
{
	uint8_t raw = (uint8_t)((NKC_IO(PORT_IOE_A) ^ invert) & J_ALL);
	uint8_t b = 0;
	if (raw & layout->up)    b |= J_UP;
	if (raw & layout->down)  b |= J_DOWN;
	if (raw & layout->left)  b |= J_LEFT;
	if (raw & layout->right) b |= J_RIGHT;
	if (raw & layout->fire)  b |= J_FIRE;
	return b;
}


const char *nkc_joy_init(int argc, const char * const *argv)
{
	layout = NULL;
	for (int i = 1; i < argc; i++)
	{
		if (!stricmp(argv[i], "-j"))
			layout = &layouts[0];
		else if (!stricmp(argv[i], "-jn"))
			layout = &layouts[1];
		else if (!stricmp(argv[i], "-ja"))
			layout = &layouts[2];
	}
	if (!layout)
		return NULL;

	/* Ruhewert: überwiegend gesetzte Bits → Leitungen ziehen bei Druck auf 0 */
	uint8_t rest = (uint8_t)(NKC_IO(PORT_IOE_A) & J_ALL);
	int ones = 0;
	for (uint8_t m = 1; m <= 0x10; m <<= 1)
		if (rest & m)
			ones++;
	invert = ones >= 3 ? J_ALL : 0;
	last_tic = nkc_timer_ticks >> 2;
	return layout->name;
}


/* im Timer-Interrupt (140 Hz): kurzes Feuer zwischen zwei Doom-Takten nicht verlieren */
void nkc_joy_tick(void)
{
	if (layout)
		fire_latch |= (uint8_t)(joy_read() & J_FIRE);
}


static void post(evtype_t type, int16_t key)
{
	d_event_t ev;
	ev.type  = type;
	ev.data1 = key;
	D_PostEvent(&ev);
}


void nkc_joy_events(void)
{
	if (!layout)
		return;

	uint8_t now = joy_read();
	int32_t t = nkc_timer_ticks;
	int menu = _g_menuactive || _g_gamestate != GS_LEVEL || _g_demoplayback;
#ifdef JOY_LOG
	{
		static uint8_t last = 0xFF;
		if (now != last)
			nkc_log_only("JOY %ld: %02x (Port %02x, Menue %d)\r\n", (long)t, now,
			             NKC_IO(PORT_IOE_A), menu);
		last = now;
	}
#endif

	/* Loslassen immer melden (auch wenn das Menü inzwischen zu ist) */
	for (int i = 0; i < 5; i++)
	{
		uint8_t m = 1 << i;
		if ((menu_down & m) && !(now & m))
		{
			menu_down &= ~m;
			post(ev_keyup, menu_key[i]);
		}
	}
	if (!menu)
		return;
	fire_latch = 0;     /* Feuer aus dem Menü (Auswahl) nicht als ersten Schuss mitnehmen */

	/* neu gedrückt: keydown; gehaltene Richtung wiederholen (durchs Menü blättern) */
	uint8_t pressed = now & ~menu_down;
	if (pressed)
	{
		for (int i = 0; i < 5; i++)
			if (pressed & (1 << i))
				post(ev_keydown, menu_key[i]);
		menu_down |= pressed;
		menu_repeat = t + REPEAT_FIRST;
	}
	else if ((menu_down & (J_UP | J_DOWN | J_LEFT | J_RIGHT)) && t - menu_repeat >= 0)
	{
		for (int i = 0; i < 4; i++)
			if (menu_down & (1 << i))
				post(ev_keydown, menu_key[i]);
		menu_repeat = t + REPEAT_NEXT;
	}
}


void nkc_joy_ticcmd(ticcmd_t *cmd, int16_t *forward, int16_t speed)
{
	static const int16_t angleturn[3] = { 640, 1280, 320 };   /* g_game.c, + langsam */
	static const int8_t  forwardmove[2] = { 0x19, 0x32 };

	if (!layout)
		return;

	/*
	 * Mehrere Aufrufe je Bild bauen in dasselbe netcmd (siehe nkc_mouse.c): nur je neuem
	 * Spieltakt lesen und zählen, in allen Aufrufen dasselbe einsetzen.
	 */
	int32_t now = nkc_timer_ticks >> 2;
	if (now != last_tic)
	{
		int32_t tics = now - last_tic;
		last_tic = now;
		uint16_t sr = nkc_irq_off();
		tic_bits = (uint8_t)(joy_read() | fire_latch);
		fire_latch = 0;
		nkc_irq_restore(sr);
		if (tic_bits & (J_LEFT | J_RIGHT))
			turnheld = (int16_t)(turnheld + (tics > 100 ? 100 : tics));
		else
			turnheld = 0;
	}

	int16_t tspeed = turnheld < SLOWTURNTICS ? 2 : speed;
	if (tic_bits & J_RIGHT)
		cmd->angleturn -= angleturn[tspeed];
	if (tic_bits & J_LEFT)
		cmd->angleturn += angleturn[tspeed];
	if (tic_bits & J_UP)
		*forward += forwardmove[speed];
	if (tic_bits & J_DOWN)
		*forward -= forwardmove[speed];
	if (tic_bits & J_FIRE)
		cmd->buttons |= BT_ATTACK;
}
