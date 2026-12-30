/* PC test of app/sqlog.c (tests/sqlog_host.py): the squelch log's records, as an app reads them. */
#include <stdio.h>
#include "app/sqlog.h"

static int fails;
static void ok(bool c, const char *t) { printf("%s %s\n", c ? "ok  " : "FAIL", t); fails += !c; }
static const SqLogFeature_t *F = &SQLOG_FEATURE;
static const SqLog_t *rec(unsigned back) { return &F->log[(*F->count - 1u - back) % F->n]; }
static unsigned secs10(const SqLog_t *e)
{
	unsigned c = e->b & 255u;
	return c < 100u ? c : c < 190u ? (c - 90u) * 10u : (c - 180u) * 100u;
}
static uint32_t end(unsigned why, unsigned gaps, unsigned level, unsigned noise, unsigned now)
{
	return why | gaps << 3 | level << 8 | noise << 16 | now << 23;
}

int main(void)
{
	const SqLog_t *e;
	uint32_t t = 100000u;

	ok(F->size == sizeof *F && F->rev == 2u && F->n == 128u && *F->count == 0, "empty at power-on");
	SQLOG_Add(SQLOG_Id(240, 15400000u), end(SQ_GONE, 2, 107, 66, 78), t, t + 3440u);
	e = rec(0);
	ok(*F->count == 1u && (e->a & 0xFFFFu) == 100u && (e->a >> 16 & 1023u) == 240u && (e->a >> 26 & 7u) == SQ_GONE && e->a >> 29 == 2u,
	   "a call: the second, the channel, why, the cuts");
	ok(secs10(e) == 34u && (e->b >> 8 & 255u) == 107u && (e->b >> 16 & 127u) == 66u && (e->b >> 23 & 255u) == 78u, "how long, the level, noise and level at the end");
	{
		static const struct { uint32_t ms; unsigned want; } L[] = { { 50, 0 }, { 9999, 99 }, { 10000, 100 }, { 99900, 990 }, { 100000, 1000 }, { 759000, 7500 }, { 9000000, 7500 } };
		bool good = true;
		for (unsigned i = 0; i < sizeof L / sizeof L[0]; i++) {
			SQLOG_Add(10u + i, end(SQ_GONE, 0, 90, 60, 70), t, t + L[i].ms);
			good = good && secs10(rec(0)) == L[i].want;
		}
		ok(good, "lengths from 0 to 750 s and over");
	}
	{
		static const uint32_t FR[] = { 1800000u, 14652000u, 15400000u, 16255000u, 46256250u, 65999999u, 130000000u };
		bool good = true;
		for (unsigned i = 0; i < sizeof FR / sizeof FR[0]; i++) {
			uint32_t f;
			SQLOG_Add(SQLOG_Id(-1, FR[i]), end(SQ_NOISE, 0, 90, 60, 70), t, t + 500u);
			e = rec(0);
			f = ((e->a >> 16 & 3u) << 16 | e->b >> 16) * 250u;
			good = good && (e->a >> 16 & 1023u) >= 1020u && (FR[i] > 65536000u || (f > FR[i] ? f - FR[i] : FR[i] - f) <= 125u) && (e->b >> 8 & 255u) == 90u;
		}
		ok(good, "a VFO's frequency, to 1.25 kHz");
	}
	/* TIME mode leaves a call every 5 s and finds it again: one record */
	unsigned n = *F->count;
	for (unsigned i = 0; i < 5u; i++)
		SQLOG_Add(240, end(SQ_LEFT, 0, 105, 0, 0), t + i * 5600u, t + i * 5600u + 5000u);
	e = rec(0);
	ok(*F->count == n + 1u && e->a >> 29 == 4u && secs10(e) == 270u, "left and found again four times: one record, 27 s");
	SQLOG_Add(240, end(SQ_LEFT, 0, 105, 0, 0), t + 60000u, t + 65000u);
	ok(*F->count == n + 2u, "again half a minute later: a new one");
	SQLOG_Add(240, end(SQ_GONE, 0, 105, 60, 70), t + 65600u, t + 66000u);
	ok(*F->count == n + 3u, "and it ended by itself: a new one");
	/* steady carriers the scan stops at in turn */
	n = *F->count;
	for (unsigned i = 0; i < 30u; i++)
		SQLOG_Add(i % 3u, end(i % 3u == 2u ? SQ_STOP_TONE : SQ_STOP, 0, 60, 40, 60), t + i, t + i);
	ok(*F->count == n + 3u && rec(0)->a >> 29 == 7u && rec(2)->a >> 29 == 7u, "stops in turn at three carriers: three records, counted to 7");
	SQLOG_Add(SQLOG_Id(-1, 46250000u), end(SQ_STOP, 0, 60, 49, 60), t, t);
	SQLOG_Add(SQLOG_Id(-1, 46260000u), end(SQ_STOP, 0, 60, 49, 60), t, t);
	SQLOG_Add(SQLOG_Id(-1, 46250000u), end(SQ_STOP, 0, 60, 49, 60), t, t);
	ok(*F->count == n + 5u && rec(1)->a >> 29 == 1u && rec(0)->a >> 29 == 0u, "a VFO scan's stops are told apart by frequency");
	n = *F->count;
	SQLOG_Add(5u, end(SQ_NOTHING, 0, 60, 60, 60), t, t);
	ok(*F->count == n, "a stop at noise only is left out");
	/* stops at noise: counted by the time, no records */
	n = *F->count;
	for (unsigned i = 0; i < 300u; i++)
		SQLOG_Add(i % 200u, end(SQ_STOP, 0, 68, 50 + i % 20u, 68), 5u * SQLOG_SPAN_MS + i * 100u, 5u * SQLOG_SPAN_MS + i * 100u);
	for (unsigned i = 0; i < 3u; i++)
		SQLOG_Add(SQLOG_Id(-1, 15400000u), end(SQ_STOP, 0, 68, 60, 68), 8u * SQLOG_SPAN_MS - 1u, 8u * SQLOG_SPAN_MS - 1u);
	ok(*F->count == n && *F->span == 7u && F->noise[5] == 255u && F->noise[6] == 0 && F->noise[7] == 3u, "stops at noise make no records: counted for each 2 minutes, to 255");
	SQLOG_Add(5u, end(SQ_STOP_TONE, 0, 68, 60, 68), t, t);
	ok(*F->count == n + 1u && F->noise[7] == 3u, "a signal with another tone is a record at any noise");
	SQLOG_Add(5u, end(SQ_STOP, 0, 68, 60, 68), 0, 69u * SQLOG_SPAN_MS);
	ok(*F->span == 69u && F->noise[5] == 1u && F->noise[7] == 3u && F->noise[6] == 0, "two hours on: the oldest count is used again");
	SQLOG_Add(5u, end(SQ_STOP, 0, 68, 60, 68), 0, 5000u * SQLOG_SPAN_MS);
	{
		unsigned sum = 0;
		for (unsigned i = 0; i < SQLOG_SPANS; i++)
			sum += F->noise[i];
		ok(sum == 1u, "after days without one the old counts are gone");
	}
	SQLOG_Add(5u, end(SQ_STOP, 0, 68, 60, 68), 0, 100u);
	ok(*F->span == 0 && F->noise[0] == 1u, "and when the uptime starts again from 0");
	/* it goes round, and over the counter's end */
	for (unsigned i = 0; i < 70000u; i++)
		SQLOG_Add(i % 999u, end(SQ_GONE, 0, 90, 60, 70), i * 10u, i * 10u + 100u);
	ok((rec(0)->a >> 16 & 1023u) == 69999u % 999u && (rec(127)->a >> 16 & 1023u) == 69872u % 999u && *F->count >= 128u, "the last 128 after 70000");
	printf(fails ? "%d failed\n" : "all passed\n", fails);
	return fails != 0;
}
