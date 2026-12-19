/*-----------------------------------------------------------------------------
 *
 *  Doom8088 für den NKC (Tang-Nano-SoC, JADOS)
 *
 *  Copyright (C) 2025-2026 Frenkel Smeijers (i_dummy.c, i_ast.c als Vorlage)
 *  Copyright (C) 2026 Torsten Bülck und Claude
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU General Public License
 *  as published by the Free Software Foundation; either version 2
 *  of the License, or (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 * DESCRIPTION:
 *      Systemteil (i_system.h) für den NKC unter JADOS:
 *      Speicher, Zeit (FPGA-Timer), Ton (AY-3-8910), Tastatur (PS/2 bzw. KEY), Ende.
 *
 *-----------------------------------------------------------------------------*/

#include <stdarg.h>
#include <string.h>

#include "doomdef.h"
#include "nkc_video.h"
#include "doomtype.h"
#include "compiler.h"
#include "d_main.h"
#include "d_event.h"
#include "i_system.h"

#include "globdata.h"

#include "nkc_exc.h"
#include "nkc_kbd.h"
#include "nkc_mouse.h"
#include "nkc_joy.h"
#include "nkc_perf.h"
#include "nkc_timer.h"
#include "nkc_texcache.h"
#include "w_wad.h"
#include "z_zone.h"
#include "nkc/nkc.h"     /* _mem_top */
#include "nkc_log.h"

// I/O des 68000 im NKC: (0xFFFFFF00 | Port) · 2
#define NKC_IO(port)  (*(volatile uint8_t *)((0xFFFFFF00UL | (uint32_t)(port)) * 2UL))


void I_InitGraphicsHardwareSpecificCode(void);
void I_ShutdownGraphics(void);


static boolean isGraphicsModeSet = false;

// Befehlszeile (split_cmdline, unten)
#define MAX_WORDS 16
static char  line_buf[128];
static const char *words[MAX_WORDS + 1];
static int   myargc_nkc;


//**************************************************************************************
//
// Screen code
//

void I_InitGraphics(void)
{
	nkc_log_save_as("DOOMSTRT.TXT");   // Startprotokoll, bevor die Grafik den Schirm übernimmt
	I_InitGraphicsHardwareSpecificCode();
	isGraphicsModeSet = true;
}


//**************************************************************************************
//
// Keyboard code
//
// PS/2-Tastatur des Tang Nano bzw. KEY-Karte (PS2Keyboard.vhd, PS2_Decoder.vhd):
// Port 0x68 Bit 7 = 0 -> Zeichen in Bit 6–0, Lesen von 0x69 quittiert (FIFO).
// Es gibt nur Tastendrücke als ASCII/WordStar-Codes, kein Loslassen. Gehaltene Tasten
// wiederholen (Tang Nano: nach 250 ms, 30/s). Doom braucht aber „gedrückt“ und
// „losgelassen“: Eine Taste gilt als gedrückt bis kurz nach dem letzten Zeichen –
// zuerst KEY_FIRST (überbrückt die Anfangsverzögerung), nach einer Wiederholung nur
// noch KEY_REPEAT. /KEYDELAY n setzt die erste Haltezeit in ms (Emulation: Wiederholung
// des Desktops, z. B. 600 ms -> /KEYDELAY 650).
// Kann der SoC den PS/2-Rohmodus (Ports 0x6A/0x6B), übernimmt nkc_kbd.c: echtes Drücken und
// Loslassen, mehrere Tasten zugleich (/NORAW: hier bleiben).
//
// Belegung (Strg allein, Umschalt und Alt liefern keine Zeichen):
//   Cursor                gehen/drehen       Strg+Cursor hoch/runter  rennen
//   Strg+Cursor links/re. seitwärts          , . < >                  seitwärts
//   Leertaste             Feuer              Return                   Benutzen/Auswahl
//   ESC                   Menü               Tab                      Karte
//   - +                   Karte verkleinern/vergrößern
//   Bild auf/ab, [ ]      Waffe zurück/vor   Buchstaben               Cheats, j/n
//   W A S D               vor, seitwärts links, zurück, seitwärts rechts (Umschalt: rennen)
//   E                     Benutzen           F10                      Ende
//   Maus (nkc_mouse.c)    drehen; links Feuer, rechts vorwärts, Mitte benutzen
//   Joystick (nkc_joy.c)  IOE Port A mit /J, /JN, /JA: gehen, drehen, Feuer; im Menü Cursor/Return
//

#define PORT_KEY_DATA  0x68
#define PORT_KEY_DIP   0x69

#define KEY_FIRST_MS   300
#define KEY_REPEAT_MS  100
#define MS_TO_TICKS(ms) (((ms) * NKC_TIMER_HZ + 999) / 1000)

#define NKEYS 128                    // Doom-Tastencodes: KEYD_* (0..15) und Zeichen

static int32_t keyDeadline[NKEYS];   // Takt, bis zu dem die Taste als gedrückt gilt; 0 = nicht
static int32_t keyFirst  = MS_TO_TICKS(KEY_FIRST_MS);
static int32_t keyRepeat = MS_TO_TICKS(KEY_REPEAT_MS);
static uint8_t keyPrefix;            // 0x0B/0x11: zweites Byte einer F-Tasten-Folge folgt


static void I_PostKey(evtype_t type, int16_t key)
{
	d_event_t ev;
	ev.type  = type;
	ev.data1 = key;
	D_PostEvent(&ev);
}


static void I_PressKey(int16_t key, int32_t now)
{
	if (key < 0 || key >= NKEYS)
		return;
	if (keyDeadline[key] == 0)
	{
		I_PostKey(ev_keydown, key);
		keyDeadline[key] = now + keyFirst;
	}
	else
		keyDeadline[key] = now + keyRepeat;   // Wiederholung: gehalten
	if (keyDeadline[key] == 0)
		keyDeadline[key] = 1;
}


void I_InitKeyboard(void)
{
	int16_t p = M_CheckParm("-keydelay");
	if (p && p < myargc_nkc - 1)
	{
		int32_t ms = atoi(words[p + 1]);
		if (ms > 0)
			keyFirst = MS_TO_TICKS(ms);
	}
	nkc_mouse_init(myargc_nkc, words);
	if (nkc_mouse_enabled())
		printf("\tMaus: an (/NOMOUSE aus)\r\n");
	const char *joy = nkc_joy_init(myargc_nkc, words);
	if (joy)
		printf("\tJoystick: IOE Port A, Belegung %s\r\n", joy);

	// alte Zeichen verwerfen
	for (int16_t n = 0; n < 32 && !(NKC_IO(PORT_KEY_DATA) & 0x80); n++)
		(void)NKC_IO(PORT_KEY_DIP);

	// PS/2-Rohmodus (nkc_kbd.c): Drücken und Loslassen, mehrere Tasten zugleich
	if (nkc_kbd_init(myargc_nkc, words))
		printf("\tTastatur: PS/2 roh (/NORAW aus)\r\n");
	else
		printf("\tTastatur: ASCII\r\n");
}


void I_StartTic(void)
{
	nkc_joy_events();
	if (nkc_kbd_active())
	{
		nkc_kbd_events();
		return;
	}

	int32_t now = nkc_timer_ticks;

	for (int16_t n = 0; n < 16; n++)
	{
		uint8_t k = NKC_IO(PORT_KEY_DATA);
		if (k & 0x80)
			break;
		(void)NKC_IO(PORT_KEY_DIP);         // quittieren
		uint8_t c = k & 0x7f;

		if (keyPrefix)
		{
			// F-Tasten u. a.: 0x0B bzw. 0x11 + Buchstabe; F10 = 0x0B 'X'
			uint8_t pre = keyPrefix;
			keyPrefix = 0;
			if (pre == 0x0B && c == 'X')
				I_Quit();
			continue;
		}

		switch (c)
		{
			case 0x0B:
			case 0x11: keyPrefix = c; break;

			case 0x05: I_PressKey(KEYD_UP,    now); break;      // Cursor hoch
			case 0x18: I_PressKey(KEYD_DOWN,  now); break;      // Cursor runter
			case 0x13: I_PressKey(KEYD_LEFT,  now); break;      // Cursor links
			case 0x04: I_PressKey(KEYD_RIGHT, now); break;      // Cursor rechts
			case 0x1A: I_PressKey(KEYD_UP,    now);             // Strg+hoch: rennen
			           I_PressKey(KEYD_SPEED, now); break;
			case 0x17: I_PressKey(KEYD_DOWN,  now);             // Strg+runter
			           I_PressKey(KEYD_SPEED, now); break;
			case 0x01: case ',': case '<':
			           I_PressKey(KEYD_L, now); break;          // seitwärts links
			case 0x06: case '.': case '>':
			           I_PressKey(KEYD_R, now); break;          // seitwärts rechts
			case ' ':  I_PressKey(KEYD_B, now); break;          // Feuer
			case 0x0D: I_PressKey(KEYD_A, now); break;          // Benutzen, Auswahl
			case 0x1B: I_PressKey(KEYD_START,  now); break;     // Menü
			case 0x09: I_PressKey(KEYD_SELECT, now); break;     // Karte
			case '-':  I_PressKey(KEYD_MINUS,  now); break;
			case '+':  I_PressKey(KEYD_PLUS,   now); break;
			case 0x12: case '[':
			           I_PressKey(KEYD_BRACKET_LEFT,  now); break;  // Bild auf
			case 0x03: case ']':
			           I_PressKey(KEYD_BRACKET_RIGHT, now); break;  // Bild ab

			default:
			{
				boolean shift = 'A' <= c && c <= 'Z';    // Umschalt gehalten
				if (shift)
					c += 'a' - 'A';
				if ('a' <= c && c <= 'z')
				{
					// WASD + E; der Buchstabe selbst geht zusätzlich durch (Cheats)
					int16_t action = -1;
					switch (c)
					{
						case 'w': action = KEYD_UP;   break;
						case 's': action = KEYD_DOWN; break;
						case 'a': action = KEYD_L;    break;
						case 'd': action = KEYD_R;    break;
						case 'e': action = KEYD_A;    break;
					}
					if (action >= 0)
					{
						I_PressKey(action, now);
						if (shift && action != KEYD_A)
							I_PressKey(KEYD_SPEED, now);   // Umschalt+WASD: rennen
					}
					I_PressKey(c, now);
				}
				break;
			}
		}
	}

	// losgelassen: keine Wiederholung mehr innerhalb der Haltezeit
	for (int16_t key = 0; key < NKEYS; key++)
		if (keyDeadline[key] && now - keyDeadline[key] >= 0)
		{
			keyDeadline[key] = 0;
			I_PostKey(ev_keyup, key);
		}
}


//**************************************************************************************
//
// Audio: Soundeffekte über den AY-3-8910 des NKC (Ports 0x50 Register, 0x51 Daten)
//
// Zwei Wege:
//
// Digital (Standard, wenn das WAD die NKC-Effekte hat, siehe tools/mksfx.py): Die DS*-Lumps
// enthalten die Originalsamples aus DOOM1.WAD, vorzeichenlos 8 Bit, 11905 Hz, vorn "NK" +
// Abtastrate. Ausgegeben wird im Timer-Interrupt (nkc_timer.c, alle 84 µs) über die
// Lautstärkeregister: R7 = 0x3F schaltet Ton und Rauschen aller Kanäle ab, dann liefert
// jeder Kanal Gleichspannung in Höhe seiner Lautstärke (jt49 im Tang-SoC wie der echte AY:
// (Ton | aus) & (Rauschen | aus)). Die Summe dreier Kanäle trifft 0..400 fast linear
// (jt49-Kennlinie, mittlerer Fehler 0,5); die Mitte 200 ist die Stille. Die Tabelle je
// Effekt rechnet die Lautstärke von Doom (0..120, nach Entfernung) mit ein.
//
// PC-Lautsprecher (/PCFX, altes WAD oder langsame CPU): Nach i_ast.c (Atari ST, YM2149):
// Die DP*-Lumps enthalten je Takt (140 Hz) einen 12-Bit-Tonperiodenwert für Kanal A, von
// jWadUtil schon für einen 2-MHz-PSG umgerechnet. Der AY des NKC läuft ebenfalls mit 2 MHz
// (Mondbuggy: C1 = Periode 3822). R7 = 0x3E: nur Ton A, I/O-Ports als Eingang.
//

#define PORT_AY_ADR   0x50
#define PORT_AY_DATA  0x51

#define AY_R0_TONE_A_LO  0
#define AY_R1_TONE_A_HI  1
#define AY_R7_MIXER      7
#define AY_R8_VOLUME_A   8
#define AY_R9_VOLUME_B   9
#define AY_R10_VOLUME_C  10

#define SFX_VOLUME       10            /* PC-Lautsprecher: 0..15; der ST nimmt 7 */

#define DAC_MAX          400           /* Summe der drei Kanäle: 0..DAC_MAX */
#define DAC_CENTER       200           /* Stille */
#define DOOM_VOL_MAX     120           /* snd_SfxVolume (15) · 8 */
#define CPU_SLOW_US      20000         /* Probeschleife länger → PC-Lautsprecher */

static int16_t firstsfx;
static const uint8_t *sndLump = NULL;
static boolean soundInitialized = false;
static boolean digitalSound = false;

static volatile int16_t PCFX_LengthLeft;
static const uint16_t * volatile PCFX_Sound = NULL;
static uint16_t PCFX_LastSample = 0;

// jt49: Lautstärke 0..15 → linearer Ausgang (jt49_exp.v, comp = 0, Index {v, v[3]})
static const uint8_t ay_level[16] = { 0, 1, 2, 3, 4, 7, 9, 15, 22, 31, 37, 63, 90, 127, 180, 255 };

// je Zielwert 0..DAC_MAX die beste Einstellung A, B, C (Bytes in dieser Reihenfolge, dann 0)
static uint32_t dac_combo[DAC_MAX + 1];
// Tabelle des laufenden Effekts: Abtastwert → dac_combo[…]
static uint32_t dac_tab[256];


static void ay_write(uint8_t reg, uint8_t val)
{
	NKC_IO(PORT_AY_ADR) = reg;
	NKC_IO(PORT_AY_DATA) = val;
}


static void ay_dac(uint32_t combo)
{
	uint16_t sr = nkc_irq_off();
	ay_write(AY_R8_VOLUME_A, combo >> 24);
	ay_write(AY_R9_VOLUME_B, (combo >> 16) & 0xff);
	ay_write(AY_R10_VOLUME_C, (combo >> 8) & 0xff);
	nkc_irq_restore(sr);
}


static void dac_init(void)
{
	static uint16_t best[3 * 255 + 1];       // Summe → 1 + (a << 8 | b << 4 | c), 0 = keine

	memset(best, 0, sizeof(best));
	for (int16_t a = 0; a < 16; a++)
		for (int16_t b = 0; b < 16; b++)
			for (int16_t c = 0; c < 16; c++)
			{
				int16_t sum = ay_level[a] + ay_level[b] + ay_level[c];
				if (!best[sum])
					best[sum] = 1 + ((a << 8) | (b << 4) | c);
			}

	for (int16_t t = 0; t <= DAC_MAX; t++)
	{
		uint16_t v = 0;
		for (int16_t d = 0; !v; d++)
		{
			if (t - d >= 0 && best[t - d])
				v = best[t - d];
			else if (best[t + d])
				v = best[t + d];
		}
		v--;
		dac_combo[t] = ((uint32_t)(v >> 8) << 24) | ((uint32_t)((v >> 4) & 15) << 16)
		             | ((uint32_t)(v & 15) << 8);
	}
}


// Tabelle für einen Effekt mit Lautstärke vol (0..120): Abtastwert 128 = Mitte
static void dac_table(int16_t vol)
{
	if (vol > DOOM_VOL_MAX)
		vol = DOOM_VOL_MAX;
	if (vol < 0)
		vol = 0;
	int32_t amp = (int32_t)DAC_CENTER * vol / DOOM_VOL_MAX;
	for (int16_t s = 0; s < 256; s++)
		dac_tab[s] = dac_combo[DAC_CENTER + (int16_t)(((int32_t)(s - 128) * amp) / 128)];
}


// Ausgang langsam von einem Wert zum anderen fahren (kein Knacken beim Ein- und Ausschalten)
static void dac_ramp(int16_t from, int16_t to)
{
	int16_t step = from < to ? 2 : -2;
	for (int16_t t = from; t != to; t += step)
	{
		ay_dac(dac_combo[t]);
		uint32_t t0 = nkc_timer_us();
		while (nkc_timer_us() - t0 < 200)
			;
	}
	ay_dac(dac_combo[to]);
}


static void digital_stop(void)
{
	uint16_t sr = nkc_irq_off();
	nkc_snd_end = 0;
	nkc_snd_ptr = 0;
	nkc_irq_restore(sr);
}


// Dauer einer festen Schleife in µs (20000 × subq/bne: 68000 bei 10 MHz ≈ 36 ms)
static uint32_t cpu_probe_us(void)
{
	uint32_t t0 = nkc_timer_us();
	__asm__ volatile (
		"	move.l #20000,%%d0\n"
		"1:	subq.l #1,%%d0\n"
		"	bne.s 1b\n"
		: : : "d0", "cc");
	return nkc_timer_us() - t0;
}


// im Timer-Interrupt, 140-mal je Sekunde
static void PCFX_Service(void)
{
	if (PCFX_Sound)
	{
		uint16_t value = *PCFX_Sound++;

		if (value != PCFX_LastSample)
		{
			// 0 = Pause. Der ST schreibt Periode 0 (Ultraschall); wir schalten ab.
			if (value == 0)
				ay_write(AY_R8_VOLUME_A, 0);
			else
			{
				if (PCFX_LastSample == 0)
					ay_write(AY_R8_VOLUME_A, SFX_VOLUME);
				ay_write(AY_R0_TONE_A_LO, value & 0xff);
				ay_write(AY_R1_TONE_A_HI, (value >> 8) & 0x0f);
			}
			PCFX_LastSample = value;
		}

		if (--PCFX_LengthLeft == 0)
		{
			ay_write(AY_R8_VOLUME_A, 0);
			PCFX_Sound      = NULL;
			PCFX_LastSample = 0;
		}
	}
}


static void PCFX_Stop(void)
{
	if (PCFX_Sound == NULL)
		return;

	uint16_t sr = nkc_irq_off();
	ay_write(AY_R8_VOLUME_A, 0);
	PCFX_Sound      = NULL;
	PCFX_LastSample = 0;
	nkc_irq_restore(sr);
}


typedef struct {
	uint16_t	length;
	uint16_t	data[];
} pcspkmuse_t;


// über patches/i_audio.c.patch aus I_StartSound, mit der Lautstärke von Doom (0..120)
void DMX_PlayVol(sfxenum_t id, int16_t vol)
{
	if (!soundInitialized)
		return;

	if (digitalSound)
	{
		digital_stop();

		if (sndLump != NULL)
			Z_ChangeTagToCache(sndLump);

		int16_t num = firstsfx + id;
		sndLump = W_GetLumpByNum(num);
		uint16_t len = W_LumpLength(num);
		if (len <= 4)
			return;

		dac_table(vol);
		uint16_t sr = nkc_irq_off();
		nkc_snd_tab = (const uint8_t *)dac_tab;
		nkc_snd_ptr = sndLump + 4;               // hinter "NK" + Abtastrate
		nkc_snd_end = sndLump + len;
		nkc_irq_restore(sr);
		return;
	}

	PCFX_Stop();

	if (sndLump != NULL)
		Z_ChangeTagToCache(sndLump);

	sndLump = W_GetLumpByNum(firstsfx + id);

	uint16_t sr = nkc_irq_off();
	PCFX_LengthLeft = ((const pcspkmuse_t*)sndLump)->length;
	PCFX_Sound = ((const pcspkmuse_t*)sndLump)->data;
	PCFX_LastSample = 0;       // erster Wert ≠ 0 schaltet die Lautstärke ein
	nkc_irq_restore(sr);
}


void DMX_Play(sfxenum_t id)
{
	DMX_PlayVol(id, DOOM_VOL_MAX);
}


void DMX_Init(void)
{
}


void DMX_Init2(void)
{
	ay_write(AY_R8_VOLUME_A, 0);
	ay_write(AY_R9_VOLUME_B, 0);
	ay_write(AY_R10_VOLUME_C, 0);

	// NKC-Effekte im WAD? (tools/mksfx.py: DS*-Lumps beginnen mit "NK" + Abtastrate)
	int16_t ds = W_GetNumForName("DSPISTOL");
	boolean nkcWad = W_LumpLength(ds) > 4 && W_GetFirstInt16(ds) == 0x4E4B;   // "NK"
	uint32_t probe = cpu_probe_us();
	const char *why;

	if (M_CheckParm("-pcfx"))
		why = "/PCFX";
	else if (!nkcWad)
		why = "WAD ohne NKC-Effekte";
	else if (probe > CPU_SLOW_US && !M_CheckParm("-digi"))
		why = "CPU zu langsam, /DIGI erzwingt";
	else
		why = NULL;

	digitalSound = why == NULL;
	if (digitalSound)
	{
		firstsfx = ds - 1;
		dac_init();
		ay_write(AY_R7_MIXER, 0x3F);          // Ton und Rauschen aus: Lautstärke = Pegel
		nkc_timer_samples(1);
		dac_ramp(0, DAC_CENTER);
		printf("\tTon: digital, %u Hz (Probe %lu us)\r\n", NKC_SAMPLE_RATE, (unsigned long)probe);
	}
	else
	{
		firstsfx = W_GetNumForName("DPPISTOL") - 1;
		ay_write(AY_R7_MIXER, 0x3E);
		printf("\tTon: PC-Lautsprecher (%s, Probe %lu us)\r\n", why, (unsigned long)probe);
	}
	soundInitialized = true;
}


void DMX_Shutdown(void)
{
	if (!soundInitialized)
		return;
	soundInitialized = false;
	if (digitalSound)
	{
		digital_stop();
		dac_ramp(DAC_CENTER, 0);
		nkc_timer_samples(0);
	}
	else
		PCFX_Stop();
	ay_write(AY_R8_VOLUME_A, 0);
	ay_write(AY_R9_VOLUME_B, 0);
	ay_write(AY_R10_VOLUME_C, 0);
	ay_write(AY_R7_MIXER, 0x3F);
}


//**************************************************************************************
//
// Returns time in 1/35th second tics.
//
// FPGA-Timer mit Interrupt, 140 Hz (nkc_timer.c); Doom-Zeit = Takte / 4.
//

static boolean isTimerSet;


// im Timer-Interrupt, 140-mal je Sekunde
static void I_TimerService(void)
{
	if (soundInitialized && !digitalSound)
		PCFX_Service();
	nkc_mouse_tick();
	nkc_joy_tick();
	nkc_kbd_tick();
}


int32_t I_GetTime(void)
{
	return nkc_timer_ticks >> 2;
}


void I_InitTimer(void)
{
	nkc_timer_callback = I_TimerService;
	nkc_timer_start();
	isTimerSet = true;
	printf("\tTimer: %d Hz, SR 0x%04x\r\n", NKC_TIMER_HZ, nkc_timer_sr());
}


static void I_ShutdownTimer(void)
{
	nkc_timer_stop();
	isTimerSet = false;
}


//**************************************************************************************
//
// Memory
//
// Der Heap von newlib reicht vom Programmende (_end) bis zur RAM-Obergrenze, die JADOS
// meldet (Trap 62, in crt0 nach _mem_top). Davon bekommt die Zone von Doom fast alles;
// ein kleiner Rest bleibt für newlib (Puffer von stdio).
//

#define ZONE_RESERVE (16 * 1024L)
#define ZONE_STEP    1024L
#ifndef TEXCACHE_SIZE
#ifdef FRAME_CRC
#define TEXCACHE_SIZE    (1024 * 1024L)     /* Zone ab 0x200000 wie beim Bezugswert */
#else
/* seit 19.12.2026 auch umgerechnete Spalten je Colormap: Timedemo belegt ≈ 770 KB */
#define TEXCACHE_SIZE    (2048 * 1024L)
#endif
#endif
#ifndef TEXCACHE_MINZONE
#define TEXCACHE_MINZONE (3 * 1024 * 1024L)
#endif

/* _mem_top kommt aus nkc/nkc.h */
extern char _end;

uint8_t __far* I_ZoneBase(uint32_t *heapSize)
{
	uint32_t size = (uint32_t)(_mem_top - &_end);
	size = size > ZONE_RESERVE ? size - ZONE_RESERVE : 0;
	size &= ~(PARAGRAPH_SIZE - 1);

	uint8_t* ptr = NULL;
	while (size >= ZONE_STEP && (ptr = malloc(size)) == NULL)
		size -= ZONE_STEP;

	if (!ptr)
		I_Error("I_ZoneBase: kein Speicher");

	// align ptr
	uint32_t m = (uint32_t) ptr;
	if ((m & (PARAGRAPH_SIZE - 1)) != 0)
	{
		uint32_t skip = PARAGRAPH_SIZE - (m & (PARAGRAPH_SIZE - 1));
		ptr  += skip;
		size -= PARAGRAPH_SIZE;
	}
	size &= ~(PARAGRAPH_SIZE - 1);

#ifdef FRAME_CRC
	// Prüfbau Bildvergleich: feste Adressen (Cache ab 0x100000, Zone dahinter), unabhängig von
	// der Programmgröße. Doom liest bei nahen Sprites über das Ende eines Abschnitts hinaus;
	// was dort steht, hängt von der Lage der Zone ab (17.12.2026).
	if (ptr < (uint8_t *)0x100000 && ptr + size > (uint8_t *)0x400000)
	{
		size -= (uint8_t *)0x100000 - ptr;
		ptr = (uint8_t *)0x100000;
	}
	// Reste früherer Programme löschen: Die Emulation startet mit Nullen, am Tang stünden dort
	// sonst die Daten des letzten Laufs, und die gelesenen Bytes hinter den Abschnitten
	// hingen davon ab (19.12.2026: CRC am Tang anders als in der Emulation).
	memset(ptr, 0, size);
#endif

	// Texturspalten-Cache (nkc_texcache.c) vor der Zone, nur wenn genug Speicher da ist
	if (size >= TEXCACHE_MINZONE + TEXCACHE_SIZE)
	{
		nkc_texcache_init(ptr, TEXCACHE_SIZE);
		ptr  += TEXCACHE_SIZE;
		size -= TEXCACHE_SIZE;
		printf("\tTexturspalten-Cache: %lu KB\r\n", (unsigned long)(TEXCACHE_SIZE / 1024));
	}

	// Paartabelle des Umsetzens (nkc/i_nkcv.c, 68020 Sicht 120) vom Ende; die Zone bleibt, wo sie ist
	uint32_t vwbytes = nkc_vw_reserve();
	if (vwbytes && size >= TEXCACHE_MINZONE + vwbytes)
	{
		size -= vwbytes;
		nkc_vw_memory(ptr + size);
		printf("\tUmsetz-Tabelle: %lu KB\r\n", (unsigned long)(vwbytes / 1024));
	}

	printf("\tZone: %lu KB ab 0x%06lx (RAM bis 0x%06lx)\r\n",
	       (unsigned long)(size / 1024), (unsigned long)ptr, (unsigned long)_mem_top);

	*heapSize = size;
	return ptr;
}


//**************************************************************************************
//
// Exit code
//

static void I_Shutdown(void)
{
	nkc_kbd_off();

	if (isGraphicsModeSet)
		I_ShutdownGraphics();

	I_ShutdownSound();

	if (isTimerSet)
		I_ShutdownTimer();
}


void I_Quit(void)
{
	I_Shutdown();

	nkc_perf_report();
	if (nkc_video_clut_9bit())
		nkc_log_printf("CLUT: nur 9 Bit (aelterer Bitstream)\r\n");
	printf("\r\n");
	nkc_log_save();
	exit(0);
}


void I_Error(const char *error, ...)
{
	va_list argptr;

	I_Shutdown();

	nkc_perf_report();
	if (nkc_video_clut_9bit())
		nkc_log_printf("CLUT: nur 9 Bit (aelterer Bitstream)\r\n");
	va_start(argptr, error);
	nkc_log_vprintf(error, argptr);
	va_end(argptr);
	nkc_log_printf("\r\n");
	nkc_log_save();
	exit(1);
}


//**************************************************************************************
//
// Befehlszeile: crt0 liefert in argv[0] die ganze Parameterzeile von JADOS (Trap 25) und
// höchstens vier einzelne Parameter. Deshalb argv[0] selbst in Wörter zerlegen
// (wie split_cmdline in Mondbuggy). Doom erwartet in argv[0] den Programmnamen.
// Schalter dürfen auch mit '/' beginnen (JADOS-üblich): /TIMEDEMO = -TIMEDEMO.
//



static int split_cmdline(int argc, char **argv)
{
	int n = 0;
	words[n++] = "DOOM";

	if (argc < 1 || !argv[0])
		return n;

	strncpy(line_buf, argv[0], sizeof(line_buf) - 1);
	char *p = line_buf;
	while (*p && n < MAX_WORDS)
	{
		while (*p == ' ' || *p == '\t')
			p++;
		if (!*p)
			break;
		if (*p == '/')
			*p = '-';           // DOS-artige Schalter: /TIMEDEMO = -TIMEDEMO
		words[n++] = p;
		while (*p && *p != ' ' && *p != '\t')
			p++;
		if (*p)
			*p++ = 0;
	}
	words[n] = NULL;
	return n;
}


int main(int argc, char **argv)
{
	nkc_exc_install();
	setvbuf(stdout, NULL, _IONBF, 0);   /* Ausgabe sofort, nicht erst bei vollem Puffer */
	printf("Doom8088: NKC Edition\r\n");

	register uint32_t sp asm("sp");
	printf("\tProgramm 0x000400-0x%06lx, Stapel 0x%06lx\r\n",
	       (unsigned long)&_end, (unsigned long)sp);

	int n = split_cmdline(argc, argv);
	myargc_nkc = n;
	printf("\tParameter:");
	for (int i = 1; i < n; i++)
		printf(" '%s'", words[i]);
	printf("\r\n");
	D_DoomMain(n, words);
	return 0;
}
