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
	CHECK(!TONEWAIT_Stop(5, true, 140, t += 250), "missed by one look: the same signal");
	CHECK(!TONEWAIT_Stop(5, false, 90, t += 250) && !TONEWAIT_Stop(5, true, 140, t += 980), "0.98 s: still");
	CHECK(!TONEWAIT_Stop(5, false, 90, t += 250) && !TONEWAIT_Stop(5, false, 90, t += 500), "gone");
	CHECK(TONEWAIT_Stop(5, true, 140, t += 532), "a second: a new one, a stop at once");
	TONEWAIT_Missed(5, 140, t);
	CHECK(!TONEWAIT_Stop(5, true, 140, t += 250), "the old kind again: passed over at once too");
	/* heard with the tone: all forgotten, and a signal without it after that is looked at every second for a while */
	TONEWAIT_Heard(5, t);
	for (unsigned i = 0; i < TONEWAIT_TAIL + 6u; i++) {
		unsigned n = passes(5, 140, &t, 250), want = WANT[i > 9u ? 9u : i];
		if (i < TONEWAIT_TAIL && want > 3u)
			want = 3;                        /* 1 s */
		CHECK(n == want, "after a call, stop %u: %u passes of 250 ms, not %u", i, n, want);
	}
	/* the answer comes while that signal is still on, in its first 28 s: a stop within a second and a pass */
	for (unsigned wait = 0; wait < 90; wait++) {
		TONEWAIT_Clear();
		TONEWAIT_Heard(5, t);
		uint32_t call = t;
		for (unsigned i = 0; i < wait && t - call < 28000u; i++)
			if (TONEWAIT_Stop(5, true, 140, t += 250))
				TONEWAIT_Missed(5, 140, t += 700);
		uint32_t t0 = t;
		while (!TONEWAIT_Stop(5, true, 140, t += 250))
			;
		CHECK(t - t0 <= 1250u, "an answer after %u passes: stops %u ms later", wait, (unsigned)(t - t0));
	}
	/* the signal goes: a stop at once for the next, and nothing is kept for long */
	TONEWAIT_Clear();
	TONEWAIT_Heard(5, t);
	(void)passes(5, 140, &t, 250);
	CHECK(!TONEWAIT_Stop(5, false, 90, t += 250) && TONEWAIT_Stop(5, true, 140, t += 1032), "gone and back: a stop at once");
	for (unsigned i = 0; i < TONEWAIT_TAIL + 3u; i++)
		CHECK(!TONEWAIT_Stop(5, false, 90, t += 250), "quiet after a call");
	for (unsigned i = 0; i < 6; i++) {       /* one stop was counted, and 5 s without a signal took it off */
		unsigned n = passes(5, 140, &t, 250);
		CHECK(n == WANT[i], "the call is over: %u, %u", i, n);
	}
	/* one stop less for every 5 s without a signal, whatever a pass takes: seven of them forget it all */
	static const unsigned STEP[] = { 40, 200, 250, 2600, 6000 };
	for (unsigned s = 0; s < 5; s++)
		for (unsigned q = 0; q <= 8; q++) {
			unsigned step = STEP[s], each = (5000u + 31u) / step + 1u;   /* passes for one of them, with the clock's 16 ms */
			TONEWAIT_Clear();
			for (unsigned i = 0; i < 9; i++)
				(void)passes(5, 140, &t, 250);
			for (unsigned i = 0; i <= q * each; i++)
				CHECK(!TONEWAIT_Stop(5, false, 90, t += step), "quiet");
			CHECK(TONEWAIT_Stop(5, true, 140, t += 1032), "then a signal: a stop at once (%u ms a pass)", step);
			TONEWAIT_Missed(5, 140, t);
			unsigned n = passes(5, 140, &t, 250), want = WANT[(q > 6 ? 0 : 7 - q) + 1];
			CHECK(n == want, "%u times 5 s, %u ms a pass: %u left out, not %u", q, step, n, want);
		}
	/* somebody else's conversation: 3 s on, 1.5 s off, a pass every 200 ms: the pauses do not wipe the count out */
	TONEWAIT_Clear();
	{
		unsigned stops = 0;
		uint32_t t0 = t;
		while ((t += 200) - t0 < 300000u)
			if (TONEWAIT_Stop(5, (t - t0) % 4500u < 3000u, 140, t)) {
				stops++;
				TONEWAIT_Missed(5, 140, t += 650);
			}
		CHECK(stops < 100, "5 minutes of it: %u stops", stops);
		printf("5 minutes of somebody else's talk: %u stops\n", stops);
	}
	/* a weak signal that every second look misses: 15 minutes of it */
	TONEWAIT_Clear();
	{
		unsigned stops = 0, i = 0;
		uint32_t t0 = t;
		while ((t += 200) - t0 < 900000u)
			if (TONEWAIT_Stop(5, i++ & 1u, 140, t)) {
				stops++;
				TONEWAIT_Missed(5, 140, t += 650);
			}
		CHECK(stops < 200, "flicker: %u stops", stops);
		printf("15 minutes of a weak signal that flickers: %u stops\n", stops);
	}
	/* a quiet that began when the clock of 16 ms reads 0 counts from there */
	TONEWAIT_Clear();
	t = (t | 0xFFFFFu) + 1u;
	for (unsigned i = 0; i < 5; i++)
		TONEWAIT_Missed(5, 140, t);
	CHECK(!TONEWAIT_Stop(5, false, 90, t) && !TONEWAIT_Stop(5, false, 90, t += 5040), "quiet");
	TONEWAIT_Missed(5, 140, t);
	{
		unsigned n = passes(5, 140, &t, 250);
		CHECK(n == WANT[5], "one taken off: %u left out", n);
	}
	/* two looks within one step of that clock, at each of its readings: no time has passed */
	for (unsigned i = 0; i < 64; i++) {
		TONEWAIT_Clear();
		t = (t | 15u) + 1u;
		for (unsigned m = 0; m < 5; m++)
			TONEWAIT_Missed(5, 140, t);
		CHECK(!TONEWAIT_Stop(5, false, 90, t) && !TONEWAIT_Stop(5, false, 90, t + 7), "quiet");
		CHECK(!TONEWAIT_Stop(5, true, 140, t + 11), "the same signal, 11 ms later, clock %u", (unsigned)(t / 16u & 0xFFFFu));
		TONEWAIT_Missed(5, 140, t);
		unsigned n = passes(5, 140, &t, 250);
		CHECK(n == WANT[6], "nothing taken off: %u left out", n);
	}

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
		TONEWAIT_Heard(k, t);
	t += 1100;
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
