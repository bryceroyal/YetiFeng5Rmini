/* Open-UV5R-Mini: a scan and signals without the receive tone set there: somebody else's on a shared frequency, or a
 * repeater between two calls. A stop takes 0.7 s to find that out, on every pass. So after some of these in a row the scan
 * goes past the same signal, for more and more passes. Where the tone was heard before, it is rather the end of a call
 * (a repeater that stays on, or says its name, without the tone): somebody may answer any moment, so for the first stops
 * it is not passed for longer than a second.
 *
 * It is still looked at on every pass: when it goes for a second, or gets clearly stronger, the next stop there is a normal
 * one. Not when a single look misses it: a weak one flickers, and took 40 % of the scan's time that way (calculated). The
 * count goes back slowly, one for every 5 s without a signal: in somebody else's conversation the pauses are 1 to 2 s, and
 * with a short list, which passes in 0.2 s, each of them wiped it out (287 stops in 16 min, radio, 2026-12-30).
 * No hardware in here (tests/tonewait_host.c). */
#ifndef RADIO_TONEWAIT_H
#define RADIO_TONEWAIT_H

#include <stdbool.h>
#include <stdint.h>

#define TONEWAIT_N       8u      /* signals at a time; one more takes the place of the one longest ago */
#define TONEWAIT_FREE    2u      /* stops in a row before any pass is left out: a tone can be missed once */
#define TONEWAIT_MOST    16u     /* passes: 1, 2, 4, 8, 16 */
#define TONEWAIT_MS      5000u   /* and never longer than this, for a long list */
#define TONEWAIT_GONE_MS 1000u   /* without a signal: the next one is somebody else */
#define TONEWAIT_QUIET_MS 5000u  /* without a signal, for one stop less in the count */
#define TONEWAIT_TAIL    20u     /* stops after a call with the tone, about half a minute */
#define TONEWAIT_TAIL_MS 1000u   /* and never longer than this between them */
#define TONEWAIT_LOUDER  12u     /* 6 dB: somebody else, perhaps with the tone */

/* key: a channel's number or a frequency (10 Hz units, all above the channels); look: the raw level of the scan's look */
void TONEWAIT_Clear(void);                                              /* a new scan */
void TONEWAIT_Missed(uint32_t key, uint16_t look, uint32_t now_ms);     /* a signal, and the tone did not come */
void TONEWAIT_Heard(uint32_t key, uint32_t now_ms);                     /* it did */
bool TONEWAIT_Stop(uint32_t key, bool hit, uint16_t look, uint32_t now_ms);   /* each look: hit, and worth a stop */

#endif
