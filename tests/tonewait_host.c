/* PC test of radio/tonewait.c (tests/tonewait_host.py). */
#include <stdio.h>
#include "radio/tonewait.h"

static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)

/* passes over a signal that never has the tone: how many go by before the next stop */
static unsigned passes(uint32_t key, uint16_t look, uint32_t *t, unsigned step)
{
	unsigned n = 0;

	while (*t += step, !TONEWAIT_Stop(key, true, look, *t))
		if (++n > 1000u)
			break;
	TONEWAIT_Missed(key, look, *t);
	return n;
}

int main(void)
{
	static const unsigned WANT[] = { 0, 0, 0, 1, 2, 4, 8, 16, 16, 16 };
	uint32_t t = 0xFFFFFF00u;                 /* the clock wraps on the way */

	TONEWAIT_Clear();
	CHECK(TONEWAIT_Stop(5, true, 140, t) && !TONEWAIT_Stop(5, false, 90, t), "nothing known: as the look says");
	for (unsigned i = 0; i < 10; i++) {
		unsigned n = passes(5, 140, &t, 250);
		CHECK(n == WANT[i], "stop %u after %u passes, not %u", i, n, WANT[i]);
	}
	CHECK(!TONEWAIT_Stop(5, true, 151, t + 1), "the same signal, a little stronger");
	CHECK(TONEWAIT_Stop(5, true, 152, t + 1), "6 dB stronger: a stop at once");
	CHECK(!TONEWAIT_Stop(5, true, 100, t + 1), "a weaker one is not");
	CHECK(TONEWAIT_Stop(6, true, 140, t) && TONEWAIT_Stop(14652000, true, 140, t), "other channels and frequencies are not touched");

	/* it went, and a signal comes: a stop at once */
	CHECK(!TONEWAIT_Stop(5, false, 90, t += 250), "gone");
	CHECK(TONEWAIT_Stop(5, true, 140, t += 250), "a new one: a stop at once");
	TONEWAIT_Missed(5, 140, t);
	CHECK(!TONEWAIT_Stop(5, true, 140, t += 250), "the old kind again: passed over at once too");
	/* heard with the tone: all forgotten */
	TONEWAIT_Heard(5);
	for (unsigned i = 0; i < 6; i++) {
		unsigned n = passes(5, 140, &t, 250);
		CHECK(n == WANT[i], "from the start after a call: %u, %u", i, n);
	}
	/* seven passes without a signal forget it */
	TONEWAIT_Clear();
	for (unsigned i = 0; i < 9; i++)
		(void)passes(5, 140, &t, 250);
	for (unsigned i = 0; i < 7; i++)
		CHECK(!TONEWAIT_Stop(5, false, 90, t += 250), "quiet");
	CHECK(passes(5, 140, &t, 250) == 0 && passes(5, 140, &t, 250) == 0 && passes(5, 140, &t, 250) == 0 && passes(5, 140, &t, 250) == 1, "forgotten");

	/* a long list: a pass takes 3 s, and nothing is left out for longer than 5 s and a pass */
	TONEWAIT_Clear();
	for (unsigned i = 0; i < 12; i++) {
		unsigned n = passes(7, 140, &t, 3000);
		CHECK(n <= 1, "3 s a pass: %u left out", n);
	}

	/* more signals than places: the one longest ago makes room, and no count goes wrong */
	TONEWAIT_Clear();
	for (unsigned r = 0; r < 200; r++)
		for (uint32_t k = 0; k < 12; k++) {
			t += 20;
			if (TONEWAIT_Stop(k, true, 140, t))
				TONEWAIT_Missed(k, 140, t);
		}
	for (uint32_t k = 0; k < 12; k++)
		TONEWAIT_Heard(k);
	for (uint32_t k = 0; k < 12; k++)
		CHECK(TONEWAIT_Stop(k, true, 140, t) && !TONEWAIT_Stop(k, false, 140, t), "all heard: %u", (unsigned)k);
	for (uint32_t k = 0; k < TONEWAIT_N; k++)
		for (unsigned i = 0; i < 4; i++)
			TONEWAIT_Missed(k, 140, t);
	for (uint32_t k = 0; k < TONEWAIT_N; k++)
		CHECK(!TONEWAIT_Stop(k, true, 140, t), "%u at a time", TONEWAIT_N);
	TONEWAIT_Clear();
	CHECK(TONEWAIT_Stop(0, true, 140, t), "a new scan");
	puts(bad ? "FAILED" : "tonewait_host: all passed");
	return bad != 0;
}
