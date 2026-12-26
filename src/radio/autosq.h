/* Open-UV5R-Mini: AUTO squelch (the choice after level 9): the noise floor of each frequency, learned while listening.
 *
 * The squelch opens AUTOSQ_MARGIN over the floor, and the chip's own noise and glitch limits still have to agree. No
 * hardware in here: radio.c gives it the readings and writes the two levels to REG_78 (tests/autosq_host.c).
 *
 * Levels are raw RSSI, 0.5 dB a count, dBm = raw / 2 - 160. The numbers come from one NRF radio (hardware V1.0,
 * 2026-12-22, docs/RADIO.md); the NRFB was not measured. The floors are in RAM: learned again after a restart. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define SQUELCH_AUTO     10u     /* gVfo.squelch; 0-9 are the levels */
#define SQUELCH_CHOICES  11u

#define AUTOSQ_MARGIN    12u     /* 6 dB: 0.1 % of the quiet readings were further over their floor */
#define AUTOSQ_HYST      6u      /* closes 3 dB under the open level */
#define AUTOSQ_CAP       24u     /* 12 dB: a carrier further over the band's noise is a station, never learned */
#define AUTOSQ_WAIT      4u      /* ticks after tuning before a reading counts (the level took up to 33 ms) */
#define AUTOSQ_HOLD_MS   30000u  /* a weak carrier heard this long is a part of the floor */

void AUTOSQ_Init(void);
/* tuned: a frequency (10 Hz units), narrow or wide, and which band's noise it starts from (0-4) */
void AUTOSQ_Tune(uint32_t freq, bool narrow, uint8_t band);
/* every 10 ms: the level, REG_65's noise and its open limit, the chip's squelch, a receive tone heard. True: the levels
 * may have changed */
bool AUTOSQ_Sample(uint16_t rssi, uint8_t noise, uint8_t noise_open, bool open, bool tone);
void AUTOSQ_Levels(uint8_t *open, uint8_t *close);

/* The fast scan's look, 3 ms after tuning: the level still climbs then, so these are compared with looks at the same
 * frequency only. 1: a signal, 0: none, -1: not looked at before (the caller decides, and says with AUTOSQ_LookWas) */
int  AUTOSQ_Look(uint32_t freq, uint16_t rssi);
void AUTOSQ_LookWas(uint32_t freq, uint16_t rssi, bool hit);
void AUTOSQ_LookReal(void);      /* the chip's squelch opened on the last hit */
