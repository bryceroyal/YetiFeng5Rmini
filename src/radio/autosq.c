/* Open-UV5R-Mini: AUTO squelch, see autosq.h. */
#include "radio/autosq.h"

#define OTHERS     64u           /* a power of 2 */
#define LATELY     4u
#define NEAR       100000u       /* 1 MHz: noise further off says nothing */
#define BANDS      5u
#define FIRST      16            /* readings averaged before the slow filter */
#define START      88u           /* -116 dBm: a band's noise before any was heard */
#define TOP        200u          /* -60 dBm: never asks for more */
#define LOOK_OVER  8u            /* a look 4 dB over the earlier ones is a hit, as RADIO_ProbeHit's HIT_OVER_NOISE */
#define FLOOR_LOW  70            /* -125 dBm */
#define LOOK_LOW   60u           /* -130 dBm */
#define LOOK_UNDER 28u           /* noise reads 7 to 10 dB less in a look than when tuned to: no floor is 14 dB over it */
#define AGAIN      500u          /* looks between two stops on signals a stop did not open on: 3 % of a scan at most */
#define HELD_STEP  6000u         /* ms of a carrier in a step of the state */

/* What is known of a channel, 16 bits (all 0: nothing). The levels are rounded up or down by chance, so that small steps
 * add up right over many visits although less than a step of them is kept.
 *   0-5    the floor, 1 dB steps from -125 dBm
 *   6-12   the scan's look, 0 = none: 0.5 dB steps from -129.5 dBm, 1 dB from -82 to -51 dBm
 *   13-15  the state: 0 no floor yet, 1 a few readings, 2-7 all of them and 0 to 30 s of a carrier
 * By channel number, as a frequency beside each would take more room than all of this. */
static uint16_t s_chan[AUTOSQ_CHANNELS];
/* The same in bits 0-15 for other frequencies (a VFO, an app), and for the weak carriers the channels learned, as
 * several channels can have one frequency. Bits 16-28 and the place say which: 2.5 kHz steps, narrow or wide. */
static uint32_t s_other[OTHERS];
/* A VFO scan passes more frequencies than that, but side by side: each is held against the looks just before it, and
 * only one that turned out different (a hit without a call) gets a place of its own. */
static uint32_t s_near_f;        /* the last look at a frequency without a channel */
static uint16_t s_near;          /* the average of those looks, 8ths; 0 = none */
static struct { uint32_t freq; int16_t n; } s_lately[LATELY];   /* channels loaded, the last one first */
#define NONE       0xFFFFFFFFu   /* no key */

static uint16_t s_band_floor[BANDS];

static uint32_t s_key;           /* tuned to; NONE = nothing yet */
static int16_t  s_ch;            /* the channel that is, or -1 */
static int32_t  s_level;         /* its floor, 256ths of a count */
static uint8_t  s_n, s_band, s_wait;
static bool     s_toned;         /* a receive tone is set */
static bool     s_mixed;         /* a carrier was heard since tuning: not the band's plain noise */
static uint16_t s_held_ms;
static uint32_t s_rand;
static int16_t  s_hit_ch;
static uint32_t s_hit;           /* the fast scan's last hit, until the squelch opens on it */
static uint16_t s_hit_level;
static uint8_t  s_hit_was;       /* what the looks there read before it, 0 = not known */
static uint8_t  s_top;           /* tuned to a hit: the most its noise can be */
static bool     s_again;         /* the hit is such a second stop */
static uint16_t s_again_wait;

void AUTOSQ_Init(void)
{
	for (unsigned i = 0; i < AUTOSQ_CHANNELS; i++)
		s_chan[i] = 0;
	for (unsigned i = 0; i < OTHERS; i++)
		s_other[i] = 0;
	for (unsigned i = 0; i < LATELY; i++)
		s_lately[i].freq = 0;
	for (unsigned i = 0; i < BANDS; i++)
		s_band_floor[i] = START * 8u;
	s_key = NONE;
	s_level = (int32_t)START * 256;
	s_n = s_band = s_wait = 0;
	s_mixed = s_toned = false;
	s_held_ms = 0;
	s_hit = NONE;
	s_hit_level = 0;
	s_hit_was = 0;
	s_top = 255;
	s_again = false;
	s_again_wait = 0;
	s_near = 0;
	s_ch = s_hit_ch = -1;
}

/* A key is 19 bits: 18 of frequency (to 655 MHz) and narrow. Mixed, one to one: 6 bits of place and 13 to tell it by. */
static uint32_t key_of(uint32_t freq, bool narrow)
{
	uint32_t k = ((freq + 125u) / 250u & 0x3FFFFu) | (narrow ? 0x40000u : 0u);

	k = (k ^ k >> 10) * 0x2C1B5u & 0x7FFFFu;
	return (k ^ k >> 9) * 0x1D4EDu & 0x7FFFFu;
}

/* 0 to n - 1 by chance, n a power of 2 */
static uint32_t chance(uint32_t n)
{
	s_rand = s_rand * 1664525u + 1013904223u;
	return s_rand >> 16 & (n - 1u);
}

void AUTOSQ_Channel(uint16_t n, uint32_t freq)
{
	unsigned i = 0;

	if (n >= AUTOSQ_CHANNELS)
		return;
	while (i < LATELY - 1u && !(s_lately[i].freq && s_lately[i].n == (int16_t)n))
		i++;
	for (; i; i--)
		s_lately[i] = s_lately[i - 1u];
	s_lately[0].freq = freq;
	s_lately[0].n = (int16_t)n;
}

void AUTOSQ_Forget(uint16_t n)
{
	if (n >= AUTOSQ_CHANNELS)
		return;
	s_chan[n] = 0;
	for (unsigned i = 0; i < LATELY; i++)
		if (s_lately[i].n == (int16_t)n)
			s_lately[i].freq = 0;
	if (s_ch == (int16_t)n)
		s_key = NONE;
	if (s_hit_ch == (int16_t)n)
		s_hit = NONE;
}

static uint32_t margin(bool carrier)      /* over a floor that is a carrier learned, or noise */
{
	return carrier ? AUTOSQ_MARGIN_HELD : AUTOSQ_MARGIN;
}

static int16_t channel_at(uint32_t freq)
{
	for (unsigned i = 0; i < LATELY; i++)
		if (s_lately[i].freq == freq)
			return s_lately[i].n;
	return -1;
}

static uint16_t get(int16_t ch, uint32_t key)
{
	uint32_t w = s_other[key >> 13];

	return ch >= 0 ? s_chan[ch] : w >> 16 == (key & 0x1FFFu) ? (uint16_t)w : 0;
}

static void put(int16_t ch, uint32_t key, uint16_t w)
{
	uint32_t *p = &s_other[key >> 13], mine = (key & 0x1FFFu) << 16;

	if (ch >= 0)
		s_chan[ch] = w;
	else if ((*p & 0x1FFF0000u) == mine || (uint16_t)*p >> 13 < 3u || w >> 13 >= 3u || !chance(16))
		*p = mine | w;                /* a carrier learned there seldom makes room for one that was not */
}

static void keep(void)
{
	uint32_t held;
	int32_t floor;
	uint16_t w;

	if (s_key == NONE)
		return;
	if (s_n < 4u && s_held_ms < 1000u && (!s_mixed || s_ch < 0 || get(s_ch, s_key) >> 13))
		return;                          /* too short; but a signal and nothing known: the band's noise stands in */
	/* a scan hears a carrier a few seconds a visit: these add up by chance too */
	held = (s_held_ms + chance(8192) * HELD_STEP / 8192u) / HELD_STEP;
	floor = (s_level + (int32_t)chance(512)) / 512 - FLOOR_LOW / 2;
	floor = floor < 0 ? 0 : floor > 63 ? 63 : floor;
	w = (uint16_t)((get(s_ch, s_key) & 0x1FC0u) | (uint32_t)floor | (held || s_n >= FIRST ? 2u + held : 1u) << 13);
	put(s_ch, s_key, w);
	if (s_ch >= 0 && !s_toned && held == AUTOSQ_HOLD_MS / HELD_STEP)
		put(-1, s_key, w);
}

void AUTOSQ_Tune(uint32_t freq, bool narrow, uint8_t band, bool toned)
{
	uint32_t key = key_of(freq, narrow), state;
	int16_t ch = channel_at(freq);
	uint16_t w;

	s_wait = AUTOSQ_WAIT;
	s_top = s_hit == key && s_hit_was && s_hit_was < 255u - LOOK_UNDER ? (uint8_t)(s_hit_was + LOOK_UNDER) : 255u;
	if (key == s_key && ch == s_ch)
		return;
	keep();
	s_key = key;
	s_ch = ch;
	s_toned = toned;
	s_band = band < BANDS ? band : 0;
	s_n = 0;
	s_held_ms = 0;
	s_mixed = false;
	s_level = (int32_t)s_band_floor[s_band] * 32;
	w = get(ch, key);
	if (w >> 13 == 0 && !toned)                   /* a carrier learned on another channel here */
		w = get(-1, key);
	state = w >> 13;
	if (state) {
		s_level = ((int32_t)(w & 63u) * 2 + FLOOR_LOW) * 256;
		s_n = state == 1u ? 4u : FIRST;
		s_held_ms = (uint16_t)(state < 2u ? 0 : (state - 2u) * HELD_STEP);
		if (state < 3u && s_level > (int32_t)s_top * 256)      /* a call was taken for the noise once */
			s_level = (int32_t)s_top * 256;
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

	if (s_key == NONE)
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
		/* a call can read as noisy as this for a moment; the looks before it know better */
		if (s_level > (int32_t)s_top * 256 && was <= (int32_t)s_top * 256)
			s_level = (int32_t)s_top * 256;
	} else {                              /* something is there, too weak to open */
		s_mixed = true;
		/* or a pause that reads under the open limit: else the calls of a weak talker add up to a steady carrier */
		if (noise >= AUTOSQ_QUIET && s_held_ms < AUTOSQ_HOLD_MS)
			s_held_ms = s_held_ms > 10u ? (uint16_t)(s_held_ms - 10u) : 0;
		if ((int32_t)rssi * 256 < s_level)
			toward(rssi, 5);
		else if (weak)
			toward(rssi, 10);
	}
	return s_level != was;
}

void AUTOSQ_Levels(uint8_t *open, uint8_t *close)
{
	uint32_t o = (uint32_t)(s_level + 128) / 256u + margin(s_held_ms >= AUTOSQ_HOLD_MS);

	if (o > TOP)
		o = TOP;
	*open = (uint8_t)o;
	*close = (uint8_t)(o - AUTOSQ_HYST);
}

/* what the looks at this frequency read before, 0 if there were none */
static uint8_t look_of(int16_t ch, uint32_t key)
{
	unsigned l = get(ch, key) >> 6 & 127u;

	return (uint8_t)(!l ? 0 : l <= 96u ? LOOK_LOW + l : LOOK_LOW + 96u + (l - 96u) * 2u);
}

static void look_put(int16_t ch, uint32_t key, unsigned level)
{
	unsigned l = level <= LOOK_LOW ? 1u : level - LOOK_LOW;

	if (l > 96u)
		l = 96u + (l - 96u + chance(2)) / 2u;
	if (l > 127u)
		l = 127u;
	put(ch, key, (uint16_t)((get(ch, key) & 0xE03Fu) | l << 6));
}

/* what to hold a look against: the frequency's own, else for one without a channel its neighbours' */
static uint8_t look_ref(int16_t ch, uint32_t key, uint32_t freq, bool *own)
{
	uint8_t was = look_of(ch, key);

	*own = was || ch >= 0;
	if (*own || !s_near || (freq > s_near_f ? freq - s_near_f : s_near_f - freq) > NEAR)
		return was;
	return (uint8_t)(s_near / 8u);
}

/* A stop where the squelch did not open leaves the signal's level behind as the usual one, so that a scan does not stop on
 * the same thing every time. But a call that failed once was then passed over until its carrier dropped (2026-12-26). So
 * what would still open the squelch gets another stop now and then; a carrier that was learned is its own floor. */
static bool once_more(int16_t ch, uint32_t key, uint8_t was, uint16_t rssi)
{
	uint16_t w = get(ch, key);
	uint32_t o = (w & 63u) * 2u + (uint32_t)FLOOR_LOW + margin(w >> 13 == 2u + AUTOSQ_HOLD_MS / HELD_STEP);

	if (s_again_wait || !(w >> 13) || was < o || rssi < o || chance(2))
		return false;
	s_again_wait = AGAIN;
	return true;
}

/* noise was read: a quarter of the way for its own, an eighth for the neighbours' */
static void look_noise(int16_t ch, uint32_t key, uint32_t freq, uint8_t was, bool own, uint16_t rssi)
{
	if (own)
		look_put(ch, key, (was * 3u + rssi + chance(4)) / 4u);
	else {
		s_near = (uint16_t)(s_near - s_near / 8u + rssi);
		s_near_f = freq;
	}
}

int AUTOSQ_Look(uint32_t freq, bool narrow, uint16_t rssi)
{
	uint32_t key = key_of(freq, narrow);
	int16_t ch = channel_at(freq);
	uint8_t was;
	bool own;

	if (rssi > 255u)
		rssi = 255u;
	if (s_hit != NONE) {                  /* the last hit came to nothing: that level is what is there without a call */
		look_put(s_hit_ch, s_hit, s_hit_level);
		keep();                          /* the floor heard at that stop, for once_more */
	}
	s_hit = NONE;
	if (s_again_wait)
		s_again_wait--;
	was = look_ref(ch, key, freq, &own);
	if (!was)
		return -1;
	s_again = rssi < was + LOOK_OVER && once_more(ch, key, was, rssi);
	if (s_again || rssi >= was + LOOK_OVER) {
		s_hit_was = s_again ? 0 : was;
		s_hit = key;
		s_hit_ch = ch;
		s_hit_level = rssi;
		return 1;
	}
	look_noise(ch, key, freq, was, own, rssi);
	return 0;
}

bool AUTOSQ_LookAgain(uint32_t freq, bool narrow, uint16_t rssi)
{
	uint32_t key = key_of(freq, narrow);
	int16_t ch = channel_at(freq);
	bool own;
	uint8_t was = look_ref(ch, key, freq, &own);

	if (!was || s_again || rssi >= was + LOOK_OVER)
		return true;
	s_hit = NONE;                        /* only noise: the level before stays, with this one in it */
	look_noise(ch, key, freq, was, own, rssi);
	return false;
}

void AUTOSQ_LookWas(uint32_t freq, bool narrow, uint16_t rssi, bool hit)
{
	uint32_t key = key_of(freq, narrow);
	int16_t ch = channel_at(freq);

	if (hit) {
		s_hit_was = 0;
		s_hit = key;
		s_hit_ch = ch;
		s_hit_level = rssi;
	} else if (ch >= 0)
		look_put(ch, key, rssi);
	else {
		s_near = (uint16_t)((rssi > 255u ? 255u : rssi ? rssi : 1u) * 8u);
		s_near_f = freq;
	}
}

void AUTOSQ_LookReal(void) { s_hit = NONE; }
