/*
 * nkc_kbd.c – PS/2-Tastatur im Rohmodus (Tang-Nano-SoC, Andi 03.12.2026).
 *
 * Im ASCII-Modus (Port 0x68/0x69) meldet die Tastatur nur Zeichen, kein Loslassen; Doom
 * leitet das Halten dort aus der Tastenwiederholung ab (i_nkc.c), mehrere Tasten zugleich
 * gehen nicht. Der Rohmodus liefert die Scancodes (Set 2) mit Drücken und Loslassen:
 *
 *   0x6A lesen   Status: b7 Byte da, b6 Senden läuft, b5..b2 Fehler (Lesen löscht),
 *                b1 Umschalten läuft, b0 Modus (1 = roh)
 *   0x6A schr.   Steuerung: b7 FIFO löschen, b2 Interrupt bei Empfang, b0 Modus
 *   0x6B lesen   nächstes Byte (FIFO 16 Byte; ist es voll, hält die Tastatur zurück)
 *
 * Im Rohmodus gibt es keine NKC-Zeichen und keinen Reset über Strg+Alt+Entf. Doom schaltet
 * deshalb auf jedem Weg hinaus zurück (I_Shutdown, atexit, Ausnahmen über nkc_exc_hook);
 * nach einem CPU-Reset ist ohnehin der ASCII-Modus aktiv. Liest der Status 0xFF (alter
 * Bitstream, Port nicht belegt) oder kommt der Rohmodus nicht, bleibt es beim ASCII-Weg.
 *
 * Der Timer-Interrupt (140 Hz) räumt das FIFO in einen Ringpuffer, damit auch bei wenigen
 * Bildern je Sekunde (Tastenwiederholung der Tastatur!) nichts hängen bleibt; I_StartTic
 * wertet ihn aus. Belegung wie im ASCII-Modus, dazu wie im Original: Umschalt rennt,
 * Strg feuert, Alt + links/rechts geht seitwärts; Ziffernblock 8/2/4/6 wie die Cursortasten.
 *   /NORAW  Rohmodus nicht verwenden
 *
 * Copyright (C) 2026 Torsten Bülck und Claude
 *
 * This program is free software; you can redistribute it and/or modify it under the
 * terms of the GNU General Public License as published by the Free Software Foundation;
 * either version 2 of the License, or (at your option) any later version.
 */
#include <stdint.h>
#include <stdlib.h>
#include <strings.h>

#include "doomdef.h"
#include "d_event.h"
#include "d_main.h"
#include "i_system.h"

#include "nkc_kbd.h"
#include "nkc_exc.h"
#include "nkc_timer.h"

#define NKC_IO(port)  (*(volatile uint8_t *)((0xFFFFFF00UL | (uint32_t)(port)) * 2UL))

#define PORT_RAW_CTRL  0x6A
#define PORT_RAW_DATA  0x6B

#define ST_RX       0x80
#define ST_PENDING  0x02
#define ST_RAW      0x01
#define CTRL_FLUSH  0x80
#define CTRL_RAW    0x01

#define SWITCH_MS   500                 /* höchstens so lange auf das Umschalten warten */
#define OFF_LOOPS   400000L             /* Ausschalten ohne Timer (Ausnahme): Schleifen */

#define NONE        0xFF
#define EXT         0x100               /* E0-Codes */

static volatile uint8_t active;         /* Rohmodus an, Interrupt liest das FIFO */
static volatile uint8_t ring[256];      /* Interrupt schreibt bei head, I_StartTic liest bei tail */
static volatile uint8_t head, tail;

static uint8_t prefE0, prefF0, skip;    /* Zustand der Scancode-Folge */
static uint8_t held[512 / 8];           /* gedrückte Tasten (Scancode, E0 → +256) */
static uint8_t count[128];              /* je Doom-Taste: Zahl der gedrückten Tasten dafür */


/* im Timer-Interrupt (140 Hz) */
void nkc_kbd_tick(void)
{
	if (!active)
		return;
	for (int n = 0; n < 16 && (NKC_IO(PORT_RAW_CTRL) & ST_RX); n++)
	{
		uint8_t h = head;
		if ((uint8_t)(h + 1) == tail)
			break;                      /* Ring voll: Rest bleibt im FIFO */
		ring[h] = NKC_IO(PORT_RAW_DATA);
		head = h + 1;
	}
}


/* zurück in den ASCII-Modus; auch ohne Timer und mit gesperrten Interrupts */
void nkc_kbd_off(void)
{
	if (!active)
		return;
	active = 0;
	NKC_IO(PORT_RAW_CTRL) = CTRL_FLUSH;     /* ASCII, FIFO leeren */
	for (long i = 0; i < OFF_LOOPS; i++)
		if ((NKC_IO(PORT_RAW_CTRL) & (ST_PENDING | ST_RAW)) == 0)
			break;
}


int nkc_kbd_active(void)
{
	return active;
}


int nkc_kbd_init(int argc, const char * const *argv)
{
	for (int i = 1; i < argc; i++)
		if (!strcasecmp(argv[i], "-noraw"))
			return 0;

	/* ASCII-Modus und nichts im Gange? 0xFF = Port fehlt (alter Bitstream) */
	if ((NKC_IO(PORT_RAW_CTRL) & (ST_PENDING | ST_RAW)) != 0)
		return 0;

	NKC_IO(PORT_RAW_CTRL) = CTRL_FLUSH | CTRL_RAW;
	int32_t t0 = nkc_timer_ticks;
	while ((NKC_IO(PORT_RAW_CTRL) & (ST_PENDING | ST_RAW)) != ST_RAW)
		if (nkc_timer_ticks - t0 > SWITCH_MS * NKC_TIMER_HZ / 1000)
		{
			NKC_IO(PORT_RAW_CTRL) = CTRL_FLUSH;  /* kam nicht: zurück */
			return 0;
		}

	head = tail = 0;
	active = 1;
	nkc_exc_hook = nkc_kbd_off;
	atexit(nkc_kbd_off);
	return 1;
}


/*
 * Scancode (Set 2, E0-Codes + EXT) → Doom-Taste bzw. Zeichen. Buchstaben nach deutscher
 * Belegung (0x1A = y, 0x35 = z), wie der ASCII-Modus des SoC.
 */
static uint8_t action_of(uint16_t code)
{
	switch (code)
	{
		case EXT | 0x75: case 0x75: case 0x1D: return KEYD_UP;      /* Cursor, KP 8, W */
		case EXT | 0x72: case 0x72: case 0x1B: return KEYD_DOWN;    /* Cursor, KP 2, S */
		case EXT | 0x6B: case 0x6B:            return KEYD_LEFT;
		case EXT | 0x74: case 0x74:            return KEYD_RIGHT;
		case 0x1C: case 0x41:                  return KEYD_L;       /* A , */
		case 0x23: case 0x49:                  return KEYD_R;       /* D . */
		case 0x12: case 0x59:                  return KEYD_SPEED;   /* Umschalt */
		case 0x14: case EXT | 0x14: case 0x29: return KEYD_B;       /* Strg, Leertaste */
		case 0x11: case EXT | 0x11:            return KEYD_STRAFE;  /* Alt, AltGr */
		case 0x5A: case EXT | 0x5A: case 0x24: return KEYD_A;       /* Return, E */
		case 0x76:                             return KEYD_START;   /* ESC */
		case 0x0D:                             return KEYD_SELECT;  /* Tab */
		case 0x4A: case 0x7B:                  return KEYD_MINUS;   /* - */
		case 0x5B: case 0x79:                  return KEYD_PLUS;    /* + */
		case EXT | 0x7D:                       return KEYD_BRACKET_LEFT;   /* Bild auf */
		case EXT | 0x7A:                       return KEYD_BRACKET_RIGHT;  /* Bild ab */
		default:                               return NONE;
	}
}


static const struct { uint8_t code, ch; } chars[] = {
	{0x1C,'a'}, {0x32,'b'}, {0x21,'c'}, {0x23,'d'}, {0x24,'e'}, {0x2B,'f'}, {0x34,'g'},
	{0x33,'h'}, {0x43,'i'}, {0x3B,'j'}, {0x42,'k'}, {0x4B,'l'}, {0x3A,'m'}, {0x31,'n'},
	{0x44,'o'}, {0x4D,'p'}, {0x15,'q'}, {0x2D,'r'}, {0x1B,'s'}, {0x2C,'t'}, {0x3C,'u'},
	{0x2A,'v'}, {0x1D,'w'}, {0x22,'x'}, {0x1A,'y'}, {0x35,'z'},
	{0x45,'0'}, {0x16,'1'}, {0x1E,'2'}, {0x26,'3'}, {0x25,'4'}, {0x2E,'5'}, {0x36,'6'},
	{0x3D,'7'}, {0x3E,'8'}, {0x46,'9'},
};

static uint8_t char_of(uint16_t code)
{
	for (unsigned i = 0; i < sizeof(chars) / sizeof(chars[0]); i++)
		if (chars[i].code == code)
			return chars[i].ch;
	return 0;
}


static void post(evtype_t type, int16_t key)
{
	d_event_t ev;
	ev.type  = type;
	ev.data1 = key;
	D_PostEvent(&ev);
}


/* Taste gedrückt bzw. losgelassen; mehrere Tasten für dieselbe Doom-Taste werden gezählt */
static void key_event(uint16_t code, int release)
{
	uint8_t bit = 1 << (code & 7);
	int was = held[code >> 3] & bit;
	uint8_t keys[2] = { action_of(code), char_of(code) };
	if (!keys[1])
		keys[1] = NONE;

	if (!release)
	{
		if (code == 0x09)               /* F10 */
			I_Quit();
		held[code >> 3] |= bit;
		for (int i = 0; i < 2; i++)
			if (keys[i] != NONE)
			{
				if (!was)
					count[keys[i]]++;
				post(ev_keydown, keys[i]);  /* Wiederholung: erneut (Menü) */
			}
	}
	else if (was)                       /* Loslassen ohne Drücken (z. B. Return beim Start) überhören */
	{
		held[code >> 3] &= ~bit;
		for (int i = 0; i < 2; i++)
			if (keys[i] != NONE && count[keys[i]] && --count[keys[i]] == 0)
				post(ev_keyup, keys[i]);
	}
}


/* in I_StartTic: gesammelte Bytes auswerten */
void nkc_kbd_events(void)
{
	while (tail != head)
	{
		uint8_t b = ring[tail];
		tail = tail + 1;

		if (skip)                       /* Pause: E1 14 77 E1 F0 14 F0 77 */
		{
			skip--;
			continue;
		}
		switch (b)
		{
			case 0xE0: prefE0 = 1; continue;
			case 0xF0: prefF0 = 1; continue;
			case 0xE1: skip = 7; prefE0 = prefF0 = 0; continue;
			case 0x00: case 0xAA: case 0xEE: case 0xFA: case 0xFC: case 0xFE: case 0xFF:
				prefE0 = prefF0 = 0;    /* Antworten, Selbsttest, Fehler */
				continue;
		}
		uint16_t code = b | (prefE0 ? EXT : 0);
		int release = prefF0;
		prefE0 = prefF0 = 0;
		if (code == (EXT | 0x12) || code == (EXT | 0x59))
			continue;                   /* unechtes Umschalt (Druck, Cursorblock bei NumLock) */
		key_event(code, release);
	}
}
