/* Open-UV5R-Mini: AUTO squelch (the choice after level 9): the noise floor of each frequency, learned while listening.
 *
 * The squelch opens AUTOSQ_MARGIN over the floor, and the noise and glitch limits still have to agree. No
 * hardware in here: radio.c gives it the readings and writes the two levels to REG_78 (tests/autosq_host.c).
 *
 * Levels are raw RSSI, 0.5 dB a count, dBm = raw / 2 - 160. The numbers come from one NRF radio (hardware V1.0,
 * 2026-12-22, docs/RADIO.md); the NRFB was not measured. The floors are in RAM, with room for every channel: learned
 * again after a restart. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define SQUELCH_AUTO     10u     /* gVfo.squelch; 0-9 are the levels */
#define SQUELCH_CHOICES  11u
#define AUTOSQ_CHANNELS  999u    /* as CHANNEL_COUNT (store/channels.h) */

#define AUTOSQ_MARGIN    10u     /* 5 dB: 4 let the noise of a charger in, 6 lost much more of a weak station (RE-NOTES) */
#define AUTOSQ_MARGIN_HELD 20u   /* 10 dB over a carrier learned as the floor: fading moves it more than noise moves */
#define AUTOSQ_HYST      6u      /* closes 3 dB under the open level */
#define AUTOSQ_QUIET     42u     /* REG_65 from here on may be a pause: silence in the wide filter on VHF reads 43 to 50 */
#define AUTOSQ_CAP       24u     /* 12 dB: a carrier further over the band's noise is a station, never learned */
#define AUTOSQ_WAIT      4u      /* ticks after tuning before a reading counts (the level took up to 33 ms) */
#define AUTOSQ_HOLD_MS   30000u  /* a weak carrier heard this long is a part of the floor */

void AUTOSQ_Init(void);
/* channel n (0-based) was loaded, on this frequency: what is learned there is kept by its number */
void AUTOSQ_Channel(uint16_t n, uint32_t freq);
void AUTOSQ_Forget(uint16_t n);  /* written anew */
/* tuned: a frequency (10 Hz units), narrow or wide, which band's noise it starts from (0-4), and whether a receive tone
 * is set: a weak carrier learned there may be somebody else's call, so it says nothing about other channels */
void AUTOSQ_Tune(uint32_t freq, bool narrow, uint8_t band, bool toned);
/* every 10 ms: the level, REG_65's noise and its open limit, the squelch, a receive tone heard. True: the levels
 * may have changed */
bool AUTOSQ_Sample(uint16_t rssi, uint8_t noise, uint8_t noise_open, bool open, bool tone);
void AUTOSQ_Levels(uint8_t *open, uint8_t *close);

/* The fast scan's look, 3 ms after tuning: the level still climbs then, so these are compared with looks at the same
 * frequency only. 1: a signal, 0: none, -1: not looked at before (the caller decides, and says with AUTOSQ_LookWas) */
int  AUTOSQ_Look(uint32_t freq, bool narrow, uint16_t rssi);
bool AUTOSQ_LookAgain(uint32_t freq, bool narrow, uint16_t rssi);   /* after a 1, a second reading: still a signal? */
void AUTOSQ_LookWas(uint32_t freq, bool narrow, uint16_t rssi, bool hit);
void AUTOSQ_LookReal(void);      /* the chip's squelch opened on the last hit */
