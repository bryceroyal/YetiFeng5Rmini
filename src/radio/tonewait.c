/* Open-UV5R-Mini: the scan's wait for a tone that does not come. See radio/tonewait.h. */
#include "radio/tonewait.h"
#include "radio/radio.h"

typedef struct {
	uint32_t key : 27, tail : 5;      /* tail: stops left after a call with the tone */
	uint16_t at;                      /* the last stop, in 16 ms */
	uint8_t  look;
	uint8_t  missed : 3, left : 5;    /* stops in a row, passes still to go by; a free place has no tail and no stops */
	uint16_t quiet;                   /* since when nothing is there, in 16 ms and never 0 then; 0: a signal is */
} Wait_t;
static Wait_t s_w[TONEWAIT_N];
static uint8_t s_n;                       /* places in use: 0 most of the time, and then nothing is looked for */

static bool used(const Wait_t *w)
{
	return w->missed || w->tail;
}

static Wait_t *find(uint32_t key)
{
	if (s_n)
		for (unsigned i = 0; i < TONEWAIT_N; i++)
			if (used(&s_w[i]) && s_w[i].key == key)
				return &s_w[i];
	return 0;
}

/* the key's place, else a free one or the one longest ago, with nothing counted */
static Wait_t *place(uint32_t key, uint16_t now)
{
	Wait_t *w = find(key);

	if (w)
		return w;
	w = &s_w[0];
	for (unsigned i = 0; i < TONEWAIT_N && used(w); i++)
		if (!used(&s_w[i]) || (uint16_t)(now - s_w[i].at) > (uint16_t)(now - w->at))
			w = &s_w[i];
	if (!used(w))
		s_n++;
	w->key = key;
	w->missed = w->tail = 0;
	return w;
}

void TONEWAIT_Clear(void)
{
	for (unsigned i = 0; i < TONEWAIT_N; i++)
		s_w[i].missed = s_w[i].tail = 0;
	s_n = 0;
}

void TONEWAIT_Missed(uint32_t key, uint16_t look, uint32_t now_ms)
{
	uint16_t now = (uint16_t)(now_ms / 16u);
	Wait_t *w = place(key, now);

	if (w->tail)
		w->tail--;
	if (w->missed < 7u)
		w->missed++;
	w->left = w->missed <= TONEWAIT_FREE ? 0 : (uint8_t)(1u << (w->missed - TONEWAIT_FREE - 1u)) & 31u;
	w->look = (uint8_t)(look > 255u ? 255u : look);
	w->at = now;
	w->quiet = 0;
}

void TONEWAIT_Heard(uint32_t key, uint32_t now_ms)
{
	uint16_t now = (uint16_t)(now_ms / 16u);
	Wait_t *w = place(key, now);

	w->tail = TONEWAIT_TAIL;
	w->missed = w->left = 0;
	w->at = now;
	w->quiet = 0;
}

bool TONEWAIT_Stop(uint32_t key, bool hit, uint16_t look, uint32_t now_ms)
{
	Wait_t *w = find(key);
	uint16_t now = (uint16_t)(now_ms / 16u), since = now ? now : 0xFFFFu;

	if (!w)
		return hit;
	if (!hit) {                       /* gone: after a second the next signal gets its stop, and a while forgets it all */
		if (w->tail)
			w->tail--;
		if (!w->quiet)
			w->quiet = since;
		else if (w->missed && (uint16_t)(now - w->quiet) >= TONEWAIT_QUIET_MS / 16u) {
			w->missed--;
			w->left = 0;
			w->quiet = since;
		}
		if (!used(w))
			s_n--;
		return false;
	}
	if (w->quiet && (uint16_t)(now - w->quiet) >= TONEWAIT_GONE_MS / 16u)
		w->left = 0;
	w->quiet = 0;
	if (!w->left || look >= (uint16_t)(w->look + TONEWAIT_LOUDER) || (uint16_t)(now - w->at) >= (w->tail ? TONEWAIT_TAIL_MS : TONEWAIT_MS) / 16u)
		return true;
	w->left--;
	return false;
}

_Static_assert(sizeof(Wait_t) == 12 && TONEWAIT_TAIL < 32u && FREQ_MAX < 1u << 27, "small");
_Static_assert(1u << (7u - TONEWAIT_FREE - 1u) == TONEWAIT_MOST && TONEWAIT_MOST < 32u, "7 stops counted, 5 bits of passes");
