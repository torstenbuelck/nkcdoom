/*
 * nkc_timer.h – 140-Hz-Takt über den FPGA-Timer (siehe nkc_timer.c).
 * Copyright (C) 2026 Torsten Bülck und Claude – GPL v2 oder neuer (wie Doom8088).
 */
#ifndef NKC_TIMER_H
#define NKC_TIMER_H

#include <stdint.h>

#define NKC_TIMER_HZ 140

extern volatile int32_t nkc_timer_ticks;
extern void (*nkc_timer_callback)(void);   /* im Interrupt, je Takt */

/* Abtasten (nkc_timer_samples(1)): je Interrupt ein Wert aus nkc_snd_ptr..nkc_snd_end,
   über nkc_snd_tab (256 × 4 Byte: Lautstärke A, B, C) in die AY-Register 8–10 */
#define NKC_SAMPLE_RATE 11905
extern const uint8_t * volatile nkc_snd_ptr;
extern const uint8_t * volatile nkc_snd_end;
extern const uint8_t * volatile nkc_snd_tab;

void     nkc_timer_start(void);
void     nkc_timer_samples(int on);         /* Abtasttakt 11905 Hz ein/aus */
void     nkc_timer_stop(void);
uint16_t nkc_timer_sr(void);
uint32_t nkc_timer_us(void);                /* laufende Zeit in µs (Messungen) */

/* Interrupts sperren (Maske 7) und alten SR zurückgeben bzw. wiederherstellen */
uint16_t nkc_irq_off(void);
void     nkc_irq_restore(uint16_t sr);

#endif
