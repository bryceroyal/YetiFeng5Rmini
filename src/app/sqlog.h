/* Open-UV5R-Mini: the squelch log: each time the squelch opened, for how long and why it closed, and the scan stops
 * where it did not open. For finding out why a call was cut or missed (docs/RADIO.md). A stop where the noise reading says
 * that nothing is there is only counted: a noisier place makes hundreds of them, and they pushed the calls out.
 *
 * It is written only when something of that happens: no work between, no chip reads while a signal is heard, nothing in
 * the flash. The last SQLOG_N are in RAM until the radio is switched off. Nothing here makes text of them: the RADIO
 * DIAG app does, which gets the table with SYS_Feature (0: this system has no log). */
#ifndef APP_SQLOG_H
#define APP_SQLOG_H

#include <stdbool.h>
#include <stdint.h>

#ifndef SQ_LOG
#define SQ_LOG 1                              /* -DSQ_LOG=0: left out */
#endif

#define SQLOG_N 128u                          /* a power of two */
#define SQLOG_NOISE    50u                    /* REG_65 at a stop that did not open: from here on it was noise */
#define SQLOG_SPANS    64u                    /* counts of those, one for each SQLOG_SPAN_MS */
#define SQLOG_SPAN_MS  120000u

/* why it ended */
enum { SQ_LEFT = 0,                           /* the radio went elsewhere with it open: the scan, a key, transmitting */
       SQ_GONE,                               /* the level fell under the close level */
       SQ_NOISE,                              /* the level is still there: closed on noise or glitches */
       SQ_TONE,                               /* the level is still there: the receive tone was missing for 200 ms */
       SQ_STOP,                               /* a scan stop, and it never opened */
       SQ_STOP_TONE,                          /* the same with a signal there: another tone, or none */
       SQ_NOTHING };                          /* not to be logged */

/* a: 0-15 the second it opened (the uptime's low 16 bits), 16-25 the channel (0-based; 1020 and up: a frequency, and its
 *    bits 16-17), 26-28 why, 29-31 times: the sound was cut and came back, for SQ_LEFT found again within 5 s (one record
 *    for all of it), for a stop the same once more; 7 is 7 or more
 * b: 0-7 how long: 0-99 in 0.1 s, 100-189 is 10-99 s, 190 and up 100 s and more in 10 s; 8-15 the level heard, dBm + 160;
 *    a channel: 16-22 REG_65's noise at the end, 23-30 the level at the end (0: not known);
 *    a frequency: 16-31 its low bits, in 2.5 kHz */
typedef struct { uint32_t a, b; } SqLog_t;
_Static_assert(sizeof(SqLog_t) == 8, "an app reads these");

/* for apps: SYS_Feature(SYS_FEATURE_SQLOG, 1). The numbers from 0xF000 are this fork's own, away from the project's */
#define SYS_FEATURE_SQLOG 0xF001u
#define SQLOG_FEATURE_REV 2u                  /* 2: noise, span */
typedef struct {
	uint16_t size, rev;
	const SqLog_t  *log;                      /* log[i % n] is record i */
	const uint16_t *count;                    /* made since power-on: the newest is count - 1 */
	uint32_t n;
	const uint8_t  *noise;                    /* noise[s % SQLOG_SPANS]: stops at noise in span s of the uptime, 255 and more: 255 */
	const uint32_t *span;                     /* the newest span with one; the SQLOG_SPANS - 1 before it are there too */
} SqLogFeature_t;
extern const SqLogFeature_t SQLOG_FEATURE;

/* what a record is about: a channel (0-based), or with ch < 0 a frequency (10 Hz) */
uint32_t SQLOG_Id(int ch, uint32_t freq);
/* end: from RADIO_SqEnd; from, now: gAppsUptimeMs when it opened and closed (a stop: twice the same) */
void     SQLOG_Add(uint32_t id, uint32_t end, uint32_t from, uint32_t now);

#endif
