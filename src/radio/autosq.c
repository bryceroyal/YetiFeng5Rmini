/* Open-UV5R-Mini: AUTO squelch, see autosq.h. */
#include "radio/autosq.h"

#define FLOORS     96u
#define LOOKS      128u          /* a power of 2 */
#define BANDS      5u
#define FIRST      16            /* readings averaged before the slow filter */
#define START      88u           /* -116 dBm: a band's noise before any was heard */
#define TOP        200u          /* -60 dBm: never asks for more */
#define LOOK_OVER  8u            /* a look 4 dB over the earlier ones is a hit, as RADIO_ProbeHit's HIT_OVER_NOISE */
#define NARROW     0x80000000u

/* Small, as the system has about 1 KB of RAM left. A frequency is a 16-bit hash (0: a free place): two with the same one
 * are rare and only cost learning again. known: readings / 4 in bits 5-7 (4: all), seconds of a carrier in 0-4 */
static struct { uint16_t tag; uint8_t level, known; } s_known[FLOORS];
static struct { uint8_t tag, level; } s_look[LOOKS];
static uint16_t s_band_floor[BANDS];

static uint32_t s_key;           /* tuned to; 0 = nothing yet */
static int32_t  s_level;         /* its floor, 256ths of a count */
static uint8_t  s_n, s_band, s_wait, s_next;
static bool     s_mixed;         /* a carrier was heard since tuning: not the band's plain noise */
static uint16_t s_held_ms;
static uint32_t s_hit_f;         /* the fast scan's last hit, until the squelch opens on it */
static uint16_t s_hit_level;

void AUTOSQ_Init(void)
{
	for (unsigned i = 0; i < FLOORS; i++)
		s_known[i].tag = 0;
	for (unsigned i = 0; i < LOOKS; i++)
		s_look[i].tag = 0;
	for (unsigned i = 0; i < BANDS; i++)
		s_band_floor[i] = START * 8u;
	s_key = 0;
	s_level = (int32_t)START * 256;
	s_n = s_band = s_wait = s_next = 0;
	s_mixed = false;
	s_held_ms = 0;
	s_hit_f = 0;
	s_hit_level = 0;
}

static uint32_t hash(uint32_t key) { return key * 2654435761u; }

static uint16_t tag_of(uint32_t key)
{
	uint16_t t = (uint16_t)(hash(key) >> 16);
	return t ? t : 1u;
}

static void keep(void)
{
	uint16_t tag = tag_of(s_key);
	unsigned i, held = s_held_ms / 1000u;

	if (!s_key || (s_n < 4u && s_held_ms < 1000u))
		return;
	for (i = 0; i < FLOORS && s_known[i].tag != tag; i++)
		;
	if (i == FLOORS) {
		i = s_next;
		s_next = (uint8_t)((s_next + 1u) % FLOORS);
	}
	s_known[i].tag = tag;
	s_known[i].level = (uint8_t)((s_level + 128) / 256);
	s_known[i].known = (uint8_t)(s_n / 4u << 5 | (held > 31u ? 31u : held));   /* a scan hears a carrier a few seconds a visit */
}

void AUTOSQ_Tune(uint32_t freq, bool narrow, uint8_t band)
{
	uint32_t key = freq | (narrow ? NARROW : 0u);
	uint16_t tag = tag_of(key);

	s_wait = AUTOSQ_WAIT;
	if (key == s_key)
		return;
	keep();
	s_key = key;
	s_band = band < BANDS ? band : 0;
	s_n = 0;
	s_held_ms = 0;
	s_mixed = false;
	s_level = (int32_t)s_band_floor[s_band] * 32;
	for (unsigned i = 0; i < FLOORS; i++)
		if (s_known[i].tag == tag) {
			s_level = (int32_t)s_known[i].level * 256;
			s_n = (uint8_t)((s_known[i].known >> 5) * 4u);
			s_held_ms = (uint16_t)((s_known[i].known & 31u) * 1000u);
			break;
		}
}

/* a part of the way to the reading, 1 / 2^shift; one reading counts for 4 dB at most (a station's first ticks, before
 * the noise reading has followed) */
static void toward(uint16_t rssi, unsigned shift)
{
	int32_t d = (int32_t)rssi * 256 - s_level;

	if (d > 8 * 256)
		d = 8 * 256;
	if (d < -8 * 256)
		d = -8 * 256;
	s_level += d / (int32_t)(1u << shift);
}

bool AUTOSQ_Sample(uint16_t rssi, uint8_t noise, uint8_t noise_open, bool open, bool tone)
{
	int32_t was = s_level;
	bool weak;

	if (!s_key)
		return false;
	if (s_wait) {
		s_wait--;
		return false;
	}
	weak = rssi <= s_band_floor[s_band] / 8u + AUTOSQ_CAP;
	if (open) {
		s_mixed = true;
		if (!weak || tone)
			s_held_ms = 0;                 /* a station, or somebody with our tone */
		else if (s_held_ms < AUTOSQ_HOLD_MS)
			s_held_ms = (uint16_t)(s_held_ms + 10u);
		else {
			toward(rssi, 5);
			s_n = FIRST;                   /* known now, also where the noise alone is never heard */
		}
	} else if (noise >= noise_open) {     /* no signal: this is the floor */
		s_held_ms = s_held_ms > 100u ? (uint16_t)(s_held_ms - 100u) : 0;
		if (s_n < FIRST) {
			s_n++;
			s_level += ((int32_t)rssi * 256 - s_level) / s_n;
			if (s_n == FIRST && !s_mixed) {
				int32_t b = s_band_floor[s_band];
				s_band_floor[s_band] = (uint16_t)(b + (s_level / 32 - b) / 4);
			}
		} else
			toward(rssi, (int32_t)rssi * 256 > s_level ? 6 : 5);
	} else {                              /* something is there, too weak to open */
		s_mixed = true;
		if ((int32_t)rssi * 256 < s_level)
			toward(rssi, 5);
		else if (weak)
			toward(rssi, 10);
	}
	return s_level != was;
}

void AUTOSQ_Levels(uint8_t *open, uint8_t *close)
{
	uint32_t o = (uint32_t)(s_level + 128) / 256u + AUTOSQ_MARGIN;

	if (o > TOP)
		o = TOP;
	*open = (uint8_t)o;
	*close = (uint8_t)(o - AUTOSQ_HYST);
}

/* a place by frequency; two that share one take turns, and are then found as without AUTO */
static unsigned look_at(uint32_t freq, uint8_t *tag)
{
	uint32_t h = hash(freq);

	*tag = (uint8_t)(h >> 16);
	if (!*tag)
		*tag = 1u;
	return h >> 24 & (LOOKS - 1u);
}

static void look_put(uint32_t freq, uint16_t rssi)
{
	uint8_t tag;
	unsigned i = look_at(freq, &tag);

	s_look[i].tag = tag;
	s_look[i].level = (uint8_t)(rssi > 255u ? 255u : rssi);
}

int AUTOSQ_Look(uint32_t freq, uint16_t rssi)
{
	uint8_t tag;
	unsigned i;

	if (s_hit_f)                          /* the last hit came to nothing: that level is what is there without a call */
		look_put(s_hit_f, s_hit_level);
	s_hit_f = 0;
	i = look_at(freq, &tag);
	if (s_look[i].tag != tag)
		return -1;
	if (rssi >= s_look[i].level + LOOK_OVER) {
		s_hit_f = freq;
		s_hit_level = rssi;
		return 1;
	}
	look_put(freq, (uint16_t)((s_look[i].level * 3u + rssi + 2u) / 4u));
	return 0;
}

void AUTOSQ_LookWas(uint32_t freq, uint16_t rssi, bool hit)
{
	if (hit) {
		s_hit_f = freq;
		s_hit_level = rssi;
	} else
		look_put(freq, rssi);
}

void AUTOSQ_LookReal(void) { s_hit_f = 0; }
