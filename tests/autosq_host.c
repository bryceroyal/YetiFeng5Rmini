/* PC test of radio/autosq.c (tests/autosq_host.py): the floor learned from noise, a station never learned, a steady weak
 * carrier learned after AUTOSQ_HOLD_MS, the floors kept by frequency, the fast scan's looks. */
#include <stdio.h>
#include <stdlib.h>
#include "radio/autosq.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define RAW(dbm) ((uint16_t)(((dbm) + 160) * 2))
#define OPEN(dbm) (RAW(dbm) + (int)AUTOSQ_MARGIN)       /* the open level over noise of that level */

static unsigned seed = 1;
static int jitter(int n) { seed = seed * 1103515245u + 12345u; return (int)(seed >> 16) % (2 * n + 1) - n; }
static uint8_t O(void) { uint8_t o, c; AUTOSQ_Levels(&o, &c); return o; }
static bool near(int v, int want, int by) { return v >= want - by && v <= want + by; }

/* the chip's squelch: over the level and the noise reading quiet for two ticks; four to close */
static bool chip;
static int count;
static void run(int ms, int dbm, int noise, bool tone)
{
	for (; ms > 0; ms -= 10) {
		uint8_t o, c;
		int r = RAW(dbm) + jitter(3), n = noise + jitter(3);
		AUTOSQ_Levels(&o, &c);
		bool want = chip ? r >= c && n <= 55 : r >= o && n < 50;
		count = want != chip ? count + 1 : 0;
		if (count >= (chip ? 4 : 2)) { chip = want; count = 0; }
		(void)AUTOSQ_Sample((uint16_t)r, (uint8_t)n, 50, chip, tone);
	}
}
static void tune(uint32_t f, uint8_t band) { AUTOSQ_Tune(f, false, band, false); chip = false; count = 0; }

int main(void)
{
	const uint32_t U1 = 46256250, U2 = 46240000, V1 = 14552000;
	uint8_t o, c;

	AUTOSQ_Init();
	AUTOSQ_Levels(&o, &c);
	CHECK(o == 88 + AUTOSQ_MARGIN && c == o - AUTOSQ_HYST, "before anything is heard: %u %u", o, c);
	CHECK(!AUTOSQ_Sample(200, 80, 50, false, false), "not tuned: nothing learned");

	tune(U1, 1);                          /* a quiet UHF channel and a noisy VHF one: both 6 dB over their own floor */
	run(3000, -115, 61, false);
	CHECK(near(O(), OPEN(-115), 2), "UHF: opens at %d", O());
	CHECK(!chip, "noise does not open it");
	tune(V1, 0);
	run(3000, -78, 75, false);
	CHECK(near(O(), OPEN(-78), 2), "VHF: opens at %d", O());
	tune(U1, 1);
	CHECK(near(O(), OPEN(-115), 2), "back on UHF: its own floor at once, %d", O());

	for (unsigned i = 0; i < AUTOSQ_WAIT; i++)
		CHECK(!AUTOSQ_Sample(1, 125, 50, false, false), "just tuned: the reading does not count");

	run(120000, -80, 25, false);          /* a station for two minutes */
	CHECK(chip && near(O(), OPEN(-115), 2), "a station stays heard and is not learned: %d", O());
	run(2000, -115, 61, false);
	CHECK(!chip && near(O(), OPEN(-115), 2), "after it the same floor: %d", O());

	for (int i = 0; i < 20; i++) {        /* a weak talker: 15 s, 10 s pauses */
		run(15000, -106, 40, false);
		CHECK(chip, "weak talker, over %d: heard to the end", i);
		run(10000, -115, 61, false);
		CHECK(!chip, "weak talker, pause %d: closed", i);
	}
	for (int i = 0; i < 100; i++) {       /* the same in the wide filter, whose silence reads 43 to 49, under the open limit */
		run(3000, -106, 30, false);
		CHECK(chip, "weak talker, silence reads low, call %d: heard", i);
		run(4000, -115, 46, false);
		CHECK(!chip && near(O(), OPEN(-115), 3), "and not learned: opens at %d after %d", O(), i);
	}
	run(60000, -106, 40, true);
	CHECK(chip, "with our tone it is never learned");
	run(2000, -115, 61, false);

	tune(U2, 1);                          /* a steady carrier 9 dB over the noise around (as on one radio) */
	run(3000, -107, 45, false);
	CHECK(chip, "a weak carrier opens it at first");
	run(45000, -107, 45, false);
	CHECK(!chip, "and is a part of the floor after a while");
	CHECK(O() <= RAW(-107) + (int)AUTOSQ_MARGIN_HELD + 2, "no more than 10 dB over the carrier: %d", O());
	run(20000, -103, 41, false);
	CHECK(!chip, "nor does it open when it comes up 4 dB");
	run(1000, -94, 30, false);
	CHECK(chip, "a station 13 dB over the carrier opens it");
	run(1000, -107, 45, false);
	CHECK(!chip, "and it closes again");
	tune(U1, 1);
	run(500, -115, 61, false);
	tune(U2, 1);
	run(5000, -107, 45, false);
	CHECK(!chip, "the carrier's floor is kept");
	run(4000, -115, 61, false);
	CHECK(near(O(), OPEN(-115), 2), "the carrier gone: the floor follows down, %d", O());

	for (int i = 0; i < 12; i++) {        /* heard by a scan, 4 s a visit */
		tune(46271250, 1);
		run(4000, -107, 45, false);
		tune(U1, 1);
		run(300, -115, 61, false);
	}
	tune(46271250, 1);
	run(2000, -107, 45, false);
	CHECK(!chip, "a carrier a scan stops on is learned over the visits");

	tune(V1, 0);                          /* the noise itself comes and goes (a cable plugged in) */
	run(5000, -105, 60, false);
	CHECK(near(O(), OPEN(-105), 2), "quieter: %d", O());
	run(8000, -86, 75, false);
	CHECK(near(O(), OPEN(-86), 2) && !chip, "louder: %d", O());
	run(8000, -40, 75, false);
	CHECK(O() == 200, "never asks for more than -60 dBm: %d", O());

	for (uint32_t i = 0; i < 2500; i++) {  /* more frequencies than places */
		tune(43000000 + i * 1250, 1);
		run(250, -115, 61, false);
	}
	CHECK(near(O(), OPEN(-115), 3), "many frequencies: %d", O());
	tune(U1, 1);
	CHECK(near(O(), OPEN(-115), 4), "a forgotten one starts from the band's noise: %d", O());

	/* every channel the radio can keep, each with its own floor and look: none forgotten, none mixed up */
	for (unsigned list = 0; list < 20; list++) {
		static uint32_t f[999];
		unsigned lost = 0, looks = 0;

		AUTOSQ_Init();
		for (unsigned i = 0; i < 999; i++) {
			bool again;
			do {                             /* 2.5 kHz steps at random, 5 kHz ones in a row, or 12.5 kHz ones */
				f[i] = list < 10 ? 13600000u + (uint32_t)rand() % 15000u * 250u + (rand() & 1 ? 26400000u : 0)
				     : (list & 1 ? 14400000u : 45000000u + list * 1000u) + i * (list & 1 ? 500u : 1250u);
				again = false;
				for (unsigned k = 0; k < i; k++)
					again |= f[k] == f[i];
			} while (again);
		}
		for (unsigned i = 0; i < 999; i++) {
			AUTOSQ_Channel((uint16_t)i, f[i]);
			tune(f[i], 1);
			run(250, -120 + (int)(i * 7u % 50u), 61, false);
			AUTOSQ_LookWas(f[i], false, (uint16_t)(RAW(-120 + (int)(i * 7u % 50u)) - 17 + (int)(i % 3u)), false);   /* noise in a look: 8 dB under */
		}
		tune(U1, 1);
		for (unsigned i = 0; i < 999; i++) {
			AUTOSQ_Channel((uint16_t)i, f[i]);
			tune(f[i], 1);
			lost += !near(O(), RAW(-120 + (int)(i * 7u % 50u)) + (int)AUTOSQ_MARGIN, 3);
			looks += AUTOSQ_Look(f[i], false, (uint16_t)(RAW(-120 + (int)(i * 7u % 50u)) - 17 + (int)(i % 3u))) != 0;
		}
		CHECK(!lost && !looks, "999 channels, list %u: %u floors and %u looks lost", list, lost, looks);
	}
	/* the channel's number says whose it is */
	AUTOSQ_Init();
	AUTOSQ_Channel(16, U2);                /* a weak carrier learned on channel 17 is known on 25, the same frequency */
	tune(U2, 1);
	run(45000, -107, 45, false);
	CHECK(!chip, "channel 17: learned");
	tune(U1, 1);
	run(500, -115, 61, false);
	AUTOSQ_Channel(24, U2);
	tune(U2, 1);
	run(5000, -107, 45, false);
	CHECK(!chip, "channel 25: known at once");
	AUTOSQ_Channel(30, U2);                /* with a receive tone: the weak carrier may be its own talker */
	AUTOSQ_Tune(U2, false, 1, true);
	chip = false;
	count = 0;
	run(2000, -107, 45, true);
	CHECK(chip, "channel 31 with a tone: not closed by what another channel learned");
	tune(U1, 1);
	run(500, -115, 61, false);
	AUTOSQ_Forget(24);
	AUTOSQ_Channel(24, V1);                /* written anew with another frequency */
	tune(V1, 0);
	CHECK(O() == 88 + AUTOSQ_MARGIN, "channel 25 anew: nothing of the old one, %d", O());
	run(3000, -78, 75, false);
	AUTOSQ_Channel(998, U1);
	tune(U1, 1);
	run(500, -115, 61, false);
	AUTOSQ_Channel(999, U1);               /* no such channel: nothing happens */
	AUTOSQ_Forget(999);
	for (int i = 0; i < 40; i++) {         /* two sides taking turns, one of them a VFO */
		tune(V1, 0);
		CHECK(near(O(), OPEN(-78), 3), "side A, turn %d: %d", i, O());
		run(100, -78, 75, false);
		tune(43512500, 1);
		run(100, -115, 61, false);
		CHECK(near(O(), OPEN(-115), 3), "side B, turn %d: %d", i, O());
	}
	AUTOSQ_Init();                         /* and what it learns stays there */
	AUTOSQ_Channel(30, U2);
	AUTOSQ_Tune(U2, false, 1, true);
	chip = false;
	count = 0;
	run(45000, -107, 45, false);
	CHECK(!chip, "a weak one without our tone is learned");
	tune(U1, 1);
	run(500, -115, 61, false);
	AUTOSQ_Channel(31, U2);
	tune(U2, 1);
	run(2000, -107, 45, false);
	CHECK(chip, "but not for the other channels");
	AUTOSQ_Init();
	AUTOSQ_Channel(24, V1);
	AUTOSQ_Channel(998, U1);
	/* the levels follow slow changes, though less than a step of them is kept at a time */
	AUTOSQ_LookWas(V1, false, 100, false);
	for (int i = 0; i < 400; i++)
		CHECK(AUTOSQ_Look(V1, false, (uint16_t)(100 + i / 5 + jitter(1))) == 0, "a look that drifts up, %d", i);
	for (int i = 0; i < 400; i++)
		(void)AUTOSQ_Look(V1, false, (uint16_t)(180 - i / 5 + jitter(1)));
	CHECK(AUTOSQ_Look(V1, false, 114) == 1, "and down again");
	AUTOSQ_LookReal();
	for (int i = 0; i < 300; i++) {
		tune(V1, 0);
		run(90, -84, 75, false);
		tune(U1, 1);
		run(50, -115, 61, false);
	}
	tune(V1, 0);
	CHECK(near(O(), OPEN(-84), 3), "the floor follows over short visits: %d", O());

	AUTOSQ_Init();                         /* narrow and wide are two */
	tune(U1, 1);
	run(250, -115, 61, false);
	AUTOSQ_Tune(U1, true, 1, false);
	run(250, -100, 61, false);
	tune(U1, 1);
	CHECK(near(O(), OPEN(-115), 3), "wide after narrow: %d", O());

	/* looks */
	AUTOSQ_Init();
	AUTOSQ_Channel(0, U1);
	AUTOSQ_Channel(1, U2);
	AUTOSQ_Channel(2, V1);
	CHECK(AUTOSQ_Look(U1, false, 70) < 0, "never looked at");
	AUTOSQ_LookWas(U1, false, 70, false);
	AUTOSQ_LookWas(V1, false, 140, false);
	for (int i = 0; i < 50; i++)
		CHECK(!AUTOSQ_Look(U1, false, (uint16_t)(70 + jitter(3))) && !AUTOSQ_Look(V1, false, (uint16_t)(140 + jitter(3))), "noise is no hit");
	CHECK(AUTOSQ_Look(U1, false, 82) == 1, "6 dB over its own noise is");
	AUTOSQ_LookReal();
	CHECK(AUTOSQ_Look(U1, false, 82) == 1, "and again while it is there");
	CHECK(AUTOSQ_Look(U1, false, 82) == 0, "one the squelch never opened on is not");
	CHECK(AUTOSQ_Look(U2, false, 400) < 0, "another one is not known");
	AUTOSQ_LookWas(U2, false, 400, false);
	CHECK(AUTOSQ_Look(U2, false, 225) == 0, "over -51 dBm is held there");

	/* the second look */
	CHECK(AUTOSQ_Look(V1, false, 160) == 1 && !AUTOSQ_LookAgain(V1, false, 141), "a jump that is gone at the second look is no signal");
	CHECK(AUTOSQ_Look(V1, false, 143) == 0 && AUTOSQ_Look(V1, false, 152) == 1, "and has not raised the level");
	CHECK(AUTOSQ_LookAgain(V1, false, 153), "still there: a signal");
	AUTOSQ_LookReal();
	CHECK(AUTOSQ_Look(V1, false, 152) == 1, "whose level is not learned");

	/* a scan of 17 channels; on the first a call comes that the squelch does not open on at the first stop */
	for (unsigned kind = 0; kind < 6; kind++) {
		/* 0-1 a call that opens at the next stop, on a channel known or never stopped on; 2 one that never opens; 3 as 2,
		 * 5 channels with it; 4 a weak steady carrier the squelch opens on until it is learned; 5 noise alone, jumping */
		unsigned late = 0, most = 0, stops = 0, after = 0;

		for (unsigned r = 0; r < 100; r++) {
			unsigned n = 0, first = 0, got = 0;
			srand(r);
			AUTOSQ_Init();
			for (unsigned ch = 0; ch < 17; ch++) {
				AUTOSQ_Channel((uint16_t)ch, V1 + ch * 1000u);
				tune(V1 + ch * 1000u, 0);
				if (ch || kind != 1)
					run(300, -97, 61, false);
				AUTOSQ_LookWas(V1 + ch * 1000u, false, RAW(-105), false);
			}
			for (unsigned lap = 0; lap < 10000 && !got; lap++)      /* 20 minutes: a look takes about 7 ms */
				for (unsigned ch = 0; ch < 17; ch++) {
					uint32_t f = V1 + ch * 1000u;
					bool on = kind < 5 && lap >= 50 && ch < (kind == 3 ? 5u : 1u);
					int dbm = !on ? -97 : kind == 4 ? -90 : -75;
					int l = RAW(dbm) - (on ? 5 : 16);
#define JUMP (kind == 5 && rand() % 50 == 0 ? rand() % 14 : 0)

					AUTOSQ_Channel((uint16_t)ch, f);
					if (AUTOSQ_Look(f, false, (uint16_t)(l + JUMP + jitter(2))) <= 0
					    || !AUTOSQ_LookAgain(f, false, (uint16_t)(l + JUMP + jitter(2))))
						continue;
					n++;
					after += lap >= 5000;
					tune(f, 0);
					run(120, dbm, on && (kind == 2 || kind == 3 || (kind < 2 && !first)) ? 53 : on ? 30 : 61, false);
					if (chip) {
						AUTOSQ_LookReal();
						if (kind < 2)
							got = lap - first;
						else
							run(5000, dbm, 30, false);
					}
					if (on && !first)
						first = lap;
					if (got)
						break;
				}
			stops += n;
			late += kind < 2 && !got;
			most = got > most ? got : most;
		}
		if (kind < 2) {
			CHECK(!late, "scan, a call that failed once (%u): missed %u of 100", kind, late);
			CHECK(most < 150, "scan, a call that failed once (%u): %u laps later at the worst", kind, most);
		} else if (kind == 5)
			CHECK(stops < 100u * 170000u / 1000u, "scan, noise: %u stops in 17 million looks", stops);
		else
			CHECK(after <= 100u * 85000u / 500u, "scan, kind %u: %u stops on what does not open it", kind, after);
		printf("  scan kind %u: stops %u, in the second 10 minutes %u, laps to a call %u\n", kind, stops, after, most);
	}
	/* a call as noisy as noise for a moment is not the floor of a channel little known */
	AUTOSQ_Init();
	AUTOSQ_Channel(0, V1);
	tune(V1, 0);
	run(100, -97, 61, false);
	AUTOSQ_LookWas(V1, false, RAW(-105), false);
	CHECK(AUTOSQ_Look(V1, false, RAW(-77)) == 1, "a call");
	tune(U1, 1);
	tune(V1, 0);
	run(140, -75, 60, false);
	CHECK(O() <= OPEN(-91), "a noisy start of a call: opens at %d", O());
	run(100, -75, 30, false);
	CHECK(chip, "and the call is heard");

	/* a VFO scan, 144-148 MHz in 5 kHz steps: 801 of them, noise that slopes by 10 dB, and three of them different: a
	 * weak carrier that never opens the squelch, one that did for 30 s, and a call */
	for (unsigned seed = 0; seed < 10; seed++) {
		unsigned slow = 0, stops = 0, held = 0, calls = 0, kept = 0;

		srand(seed);
		AUTOSQ_Init();
		for (unsigned i = 0; i < 12; i++) {
			tune(V1 + i * 1000u, 0);
			run(300, -97, 61, false);  /* the noise: 8 dB over what a look reads of it */
		}
		tune(14600500, 0);
		run(45000, -90, 45, false);
		CHECK(!chip, "a carrier learned in the VFO");
		for (unsigned pass = 0; pass < 40; pass++)
			for (uint32_t f = 14400000; f <= 14800000; f += 500) {
				int n = 100 + (int)((f - 14400000u) / 20000u), over = f == 14523500u ? 30 : f == 14600500u ? 24 : f == 14712000u && pass % 10 == 5 ? 20 : 0;
				int look = AUTOSQ_Look(f, false, (uint16_t)(n + over + jitter(2)));

				if (look < 0) {
					slow++;
					AUTOSQ_LookWas(f, false, (uint16_t)n, false);
				} else if (look && AUTOSQ_LookAgain(f, false, (uint16_t)(n + over + jitter(2)))) {
					stops += !over;
					held += over && f != 14712000u;
					if (f == 14712000u) {
						calls++;
						AUTOSQ_LookReal();
					}
					if (f == 14600500u) {
						tune(f, 0);
						kept += O() >= RAW(-90) + 8;
						tune(U1, 1);
					}
				}
			}
		CHECK(slow <= 40, "VFO scan: %u slow looks in 32040", slow);
		CHECK(!stops, "VFO scan: %u stops on noise", stops);
		CHECK(held <= 8, "VFO scan: %u stops on the two carriers in 40 passes", held);
		CHECK(calls == 4, "VFO scan: %u of 4 calls", calls);
		CHECK(kept, "VFO scan: the carrier learned is still known");
	}

	printf(fails ? "autosq_host: %d FAILED\n" : "autosq_host: all passed\n", fails);
	return fails != 0;
}
