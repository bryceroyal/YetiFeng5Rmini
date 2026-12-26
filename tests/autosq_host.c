/* PC test of radio/autosq.c (tests/autosq_host.py): the floor learned from noise, a station never learned, a steady weak
 * carrier learned after AUTOSQ_HOLD_MS, the floors kept by frequency, the fast scan's looks. */
#include <stdio.h>
#include "radio/autosq.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define RAW(dbm) ((uint16_t)(((dbm) + 160) * 2))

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
static void tune(uint32_t f, uint8_t band) { AUTOSQ_Tune(f, false, band); chip = false; count = 0; }

int main(void)
{
	const uint32_t U1 = 46256250, U2 = 46240000, V1 = 14552000;
	uint8_t o, c;

	AUTOSQ_Init();
	AUTOSQ_Levels(&o, &c);
	CHECK(o == 88 + 12 && c == o - 6, "before anything is heard: %u %u", o, c);
	CHECK(!AUTOSQ_Sample(200, 80, 50, false, false), "not tuned: nothing learned");

	tune(U1, 1);                          /* a quiet UHF channel and a noisy VHF one: both 6 dB over their own floor */
	run(3000, -115, 61, false);
	CHECK(near(O(), RAW(-109), 2), "UHF: opens at %d", O());
	CHECK(!chip, "noise does not open it");
	tune(V1, 0);
	run(3000, -78, 75, false);
	CHECK(near(O(), RAW(-72), 2), "VHF: opens at %d", O());
	tune(U1, 1);
	CHECK(near(O(), RAW(-109), 2), "back on UHF: its own floor at once, %d", O());

	for (unsigned i = 0; i < AUTOSQ_WAIT; i++)
		CHECK(!AUTOSQ_Sample(1, 125, 50, false, false), "just tuned: the reading does not count");

	run(120000, -80, 25, false);          /* a station for two minutes */
	CHECK(chip && near(O(), RAW(-109), 2), "a station stays heard and is not learned: %d", O());
	run(2000, -115, 61, false);
	CHECK(!chip && near(O(), RAW(-109), 2), "after it the same floor: %d", O());

	for (int i = 0; i < 20; i++) {        /* a weak talker: 15 s, 10 s pauses */
		run(15000, -106, 40, false);
		CHECK(chip, "weak talker, over %d: heard to the end", i);
		run(10000, -115, 61, false);
		CHECK(!chip, "weak talker, pause %d: closed", i);
	}
	run(60000, -106, 40, true);
	CHECK(chip, "with our tone it is never learned");
	run(2000, -115, 61, false);

	tune(U2, 1);                          /* a steady carrier 9 dB over the noise around (as on one radio) */
	run(3000, -107, 45, false);
	CHECK(chip, "a weak carrier opens it at first");
	run(45000, -107, 45, false);
	CHECK(!chip, "and is a part of the floor after a while");
	CHECK(O() <= RAW(-107) + 14, "no more than 6 dB over the carrier: %d", O());
	run(1000, -97, 30, false);
	CHECK(chip, "a station 10 dB over the carrier opens it");
	run(1000, -107, 45, false);
	CHECK(!chip, "and it closes again");
	tune(U1, 1);
	run(500, -115, 61, false);
	tune(U2, 1);
	run(5000, -107, 45, false);
	CHECK(!chip, "the carrier's floor is kept");
	run(4000, -115, 61, false);
	CHECK(near(O(), RAW(-109), 2), "the carrier gone: the floor follows down, %d", O());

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
	CHECK(near(O(), RAW(-99), 2), "quieter: %d", O());
	run(8000, -86, 75, false);
	CHECK(near(O(), RAW(-80), 2) && !chip, "louder: %d", O());
	run(8000, -40, 75, false);
	CHECK(O() == 200, "never asks for more than -60 dBm: %d", O());

	for (uint32_t i = 0; i < 300; i++) {  /* more frequencies than places */
		tune(43000000 + i * 1250, 1);
		run(250, -115, 61, false);
	}
	CHECK(near(O(), RAW(-109), 3), "many frequencies: %d", O());
	tune(U1, 1);
	CHECK(near(O(), RAW(-109), 4), "a forgotten one starts from the band's noise: %d", O());

	/* looks */
	AUTOSQ_Init();
	CHECK(AUTOSQ_Look(U1, 70) < 0, "never looked at");
	AUTOSQ_LookWas(U1, 70, false);
	AUTOSQ_LookWas(V1, 140, false);
	for (int i = 0; i < 50; i++)
		CHECK(!AUTOSQ_Look(U1, (uint16_t)(70 + jitter(3))) && !AUTOSQ_Look(V1, (uint16_t)(140 + jitter(3))), "noise is no hit");
	CHECK(AUTOSQ_Look(U1, 82) == 1, "6 dB over its own noise is");
	AUTOSQ_LookReal();
	CHECK(AUTOSQ_Look(U1, 82) == 1, "and again while it is there");
	CHECK(AUTOSQ_Look(U1, 82) == 0, "one the squelch never opened on is not");
	CHECK(AUTOSQ_Look(U2, 400) < 0, "another one is not known");
	AUTOSQ_LookWas(U2, 400, false);
	CHECK(AUTOSQ_Look(U2, 255) == 0, "over 255 is held at 255");

	printf(fails ? "autosq_host: %d FAILED\n" : "autosq_host: all passed\n", fails);
	return fails != 0;
}
