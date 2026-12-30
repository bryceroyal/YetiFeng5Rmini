/* Open-UV5R-Mini: the scan's wait for a tone that does not come. See radio/tonewait.h. */
#include "radio/tonewait.h"

typedef struct {
	uint32_t key;
	uint16_t at;                      /* the last stop, in 16 ms */
	uint8_t  look;
	uint8_t  missed : 3, left : 5;    /* stops in a row (0: a free place), passes still to go by */
} Wait_t;
static Wait_t s_w[TONEWAIT_N];
static uint8_t s_n;                       /* places in use: 0 most of the time, and then nothing is looked for */

static Wait_t *find(uint32_t key)
{
	if (s_n)
		for (unsigned i = 0; i < TONEWAIT_N; i++)
			if (s_w[i].missed && s_w[i].key == key)
				return &s_w[i];
	return 0;
}

static void drop(Wait_t *w)
{
	w->missed = 0;
	s_n--;
}

void TONEWAIT_Clear(void)
{
	for (unsigned i = 0; i < TONEWAIT_N; i++)
		s_w[i].missed = 0;
	s_n = 0;
}

void TONEWAIT_Missed(uint32_t key, uint16_t look, uint32_t now_ms)
{
	uint16_t now = (uint16_t)(now_ms / 16u);
	Wait_t *w = find(key);

	if (!w) {
		w = &s_w[0];
		for (unsigned i = 0; i < TONEWAIT_N && w->missed; i++)
			if (!s_w[i].missed || (uint16_t)(now - s_w[i].at) > (uint16_t)(now - w->at))
				w = &s_w[i];
		if (!w->missed)
			s_n++;
		w->key = key;
		w->missed = 0;
	}
	if (w->missed < 7u)
		w->missed++;
	w->left = w->missed <= TONEWAIT_FREE ? 0 : (uint8_t)(1u << (w->missed - TONEWAIT_FREE - 1u)) & 31u;
	w->look = (uint8_t)(look > 255u ? 255u : look);
	w->at = now;
}

void TONEWAIT_Heard(uint32_t key)
{
	Wait_t *w = find(key);

	if (w)
		drop(w);
}

bool TONEWAIT_Stop(uint32_t key, bool hit, uint16_t look, uint32_t now_ms)
{
	Wait_t *w = find(key);

	if (!w)
		return hit;
	if (!hit) {                       /* gone: the next signal gets its stop, and a while without one forgets it all */
		w->left = 0;
		if (--w->missed == 0)
			s_n--;
		return false;
	}
	if (!w->left || look >= (uint16_t)(w->look + TONEWAIT_LOUDER) || (uint16_t)(now_ms / 16u - w->at) >= TONEWAIT_MS / 16u)
		return true;
	w->left--;
	return false;
}

_Static_assert(sizeof(Wait_t) == 8, "small");
_Static_assert(1u << (7u - TONEWAIT_FREE - 1u) == TONEWAIT_MOST && TONEWAIT_MOST < 32u, "7 stops counted, 5 bits of passes");
