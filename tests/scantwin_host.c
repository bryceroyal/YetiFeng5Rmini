/* The scan of app.c on channel lists where channels share a frequency. The receiver is a list of signals. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "radio/autosq.h"
#include "radio/radio.h"
#include "radio/scan.h"
#include "radio/scanskip.h"
#include "radio/scantwin.h"
#include "radio/tonewait.h"

#define SWEEP_N 4
static int bad;
#define CHECK(ok, ...) do { if (!(ok)) { bad++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

/* ---- the channels and what app.c has around the scan */
static Channel_t chan[CHANNEL_COUNT];
static bool filled[CHANNEL_COUNT], in_zone[CHANNEL_COUNT];
static unsigned loads, zone, flushes;
uint8_t gStoreSec[4096] __attribute__((aligned(4)));
uint8_t gStoreChanges;
int (*gStoreSecFlush)(void);
static int flush_ok(void) { flushes++; return 0; }
bool CHANNEL_Load(uint16_t n, Channel_t *c) { loads++; if (n >= CHANNEL_COUNT || !filled[n]) return false; *c = chan[n]; return true; }
bool ZONES_Has(unsigned z, unsigned n) { (void)z; return in_zone[n]; }
Vfo_t gVfo;
static ScanSkip_t s_skip;
static uint8_t s_scan_map[CHANNEL_COUNT / 8u + 1u], s_scan_zone[CHANNEL_COUNT / 8u + 1u];
static bool s_scan_fallback, s_sweep, s_mr = true;
static uint8_t s_active;
static uint16_t s_scan_wait;
static int s_ch, stop_at;
static uint32_t second;
static uint32_t clock_ms;
static unsigned zone_of(unsigned side) { (void)side; return zone; }
static bool channel_set(int n)
{
	Channel_t c;
	if (!CHANNEL_Load((uint16_t)n, &c)) return false;
	s_ch = n;
	gVfo.freq = c.rx; gVfo.narrow = c.narrow; gVfo.rx_tone = c.rx_tone; gVfo.mod = (Modulation_t)c.mod;
	if (c.has_ext) gVfo.squelch = c.squelch;
	return true;
}
static bool skipped(uint32_t f) { (void)f; return false; }
static bool scan_range(uint32_t *a, uint32_t *b) { (void)a; (void)b; return false; }
static void vfo_retune(uint32_t f) { gVfo.freq = f; }
uint32_t RADIO_StepTo(uint32_t f, int dir) { return f + (uint32_t)dir * 1250u; }
void RADIO_Beep(uint16_t hz, uint16_t ms) { (void)hz; (void)ms; }
bool RADIO_IsAm(void) { return gVfo.mod == MOD_AM; }
void RADIO_ProbeBegin(void) {}
void RADIO_Apply(void) {}
void AUTOSQ_LookReal(void) {}
uint32_t SYSTEM_Ms(void) { return clock_ms; }
static bool bc_mode(const Vfo_t *v) { return v->freq < 10800000u; }
static void sweep_end(void) { s_sweep = false; }
static uint16_t s_mode_run;              /* an app as the mode of the channel the scan stopped on */
static uint32_t s_mode_try;
static unsigned mode_stops;
static void mode_stop(void) { s_mode_run = 0; mode_stops++; }

/* ---- the receiver: signals by frequency, and a count of the looks by channel */
static uint32_t on[16];
static unsigned on_n, looks[CHANNEL_COUNT], looks_all;
static uint16_t level = 150;
uint16_t RADIO_ProbeLook(void) { return level; }
bool RADIO_ProbeHit(void)
{
	looks[s_ch]++;
	looks_all++;
	clock_ms += 7;
	for (unsigned i = 0; i < on_n; i++)
		if (on[i] == gVfo.freq)
			return true;
	return false;
}
#include "app_scan.inc"

static void put(unsigned n, uint32_t f, uint16_t tone)
{
	memset(&chan[n], 0, sizeof chan[n]);
	chan[n] = (Channel_t){ .rx = f, .tx = f, .rx_tone = tone, .scan = true, .has_ext = true, .squelch = SQUELCH_AUTO };
	filled[n] = in_zone[n] = true;
}
static void clear(void)
{
	memset(filled, 0, sizeof filled); memset(in_zone, 0, sizeof in_zone); memset(&s_skip, 0, sizeof s_skip);
	on_n = 0; zone = 0; s_sweep = false; s_ch = 0; s_scan_fallback = false; gVfo.squelch = SQUELCH_AUTO; gStoreSecFlush = 0;
	TONEWAIT_Clear();
}
static void begin(int dir) { scan_map(); SCAN_Start(dir, SCAN_RESUME_TIME, 10); }
static void count(void) { memset(looks, 0, sizeof looks); looks_all = 0; }
/* one step of the scan; the channel it stopped at, or -1 */
static int step(void)
{
	if (clock_ms / 1000u != second) {        /* app.c does this once a second */
		second = clock_ms / 1000u;
		if (SCANTWIN_Changed()) scan_map();
	}
	scan_hop();
	stop_at = s_sweep ? -1 : s_ch;
	return stop_at;
}
/* so many passes, seen from the outside: the scan comes past slot 0, where there is a channel alone on its frequency */
static unsigned stops[CHANNEL_COUNT];
static void passes(unsigned n)
{
	unsigned end = looks[0] + stops[0] + n;      /* a stop there is one without a look, after a channel with squelch 0 */
	for (unsigned guard = 0; looks[0] + stops[0] < end && guard < 3000000u; guard++)
		if (step() >= 0) { stops[s_ch]++; if (!SCAN_Active()) break; }
	CHECK(looks[0] + stops[0] >= end, "the scan came to an end");
}

static void plain(int dir)
{
	/* 0 alone; 10, 20, 30 on one frequency with three tones; 40 and 41 on one, wide and narrow; 50 alone */
	clear();
	put(0, 14600000, 0); put(10, 14200000, 1); put(20, 14200000, 2); put(30, 14200000, 3);
	put(40, 14800000, 0); put(41, 14800000, 0); chan[41].narrow = true; put(50, 14900000, 0);
	begin(dir);
	count(); passes(2);
	CHECK(looks[20] >= 1 && looks[30] >= 1, "%d: the first pass has them all: %u %u", dir, looks[20], looks[30]);
	count(); passes(80);
	CHECK(looks[10] == 80 && looks[40] == 80 && looks[41] == 80 && looks[50] >= 79, "%d: a look a pass: %u %u %u %u", dir, looks[10], looks[40], looks[41], looks[50]);
	CHECK(looks[20] == 10 && looks[30] == 10, "%d: the twins one pass in 8: %u %u", dir, looks[20], looks[30]);

	/* a signal: all three get their stop, in the pass that finds it or the next one */
	memset(stops, 0, sizeof stops);
	on[0] = 14200000; on_n = 1;
	passes(3);
	CHECK(stops[10] >= 2 && stops[20] >= 2 && stops[30] >= 2, "%d: with a signal: %u %u %u", dir, stops[10], stops[20], stops[30]);
	CHECK(!stops[0] && !stops[40] && !stops[50], "%d: and no others", dir);
	/* it goes: the twins are looked at for 8 more passes, then left out again */
	on_n = 0;
	count(); passes(8);
	CHECK(looks[20] >= 7 && looks[30] >= 7, "%d: just after a signal: %u %u", dir, looks[20], looks[30]);
	passes(3); count(); passes(16);
	CHECK(looks[20] == 2 && looks[30] == 2, "%d: and quiet again: %u %u", dir, looks[20], looks[30]);
	/* on the other frequency: not a reason to look at these */
	on[0] = 14900000; on_n = 1;
	count(); passes(16);
	CHECK(looks[20] == 2 && looks[30] == 2, "%d: a signal elsewhere: %u %u", dir, looks[20], looks[30]);
}

static void corners(void)
{
	/* the first of them is skipped by the user: another one takes its place */
	clear();
	put(0, 14600000, 0); put(10, 14200000, 1); put(20, 14200000, 2); put(998, 14200000, 3);
	begin(1); passes(20);
	s_skip.map[10 >> 3] |= 1u << (10 & 7); scan_map(); passes(2);
	count(); passes(16);
	CHECK(!looks[10] && looks[20] >= 16 && looks[20] <= 17 && looks[998] == 2, "the first skipped: %u %u %u", looks[10], looks[20], looks[998]);
	s_skip.map[10 >> 3] = 0;                 /* its time is over, with no new list */
	count(); passes(16);
	CHECK(looks[10] >= 15 && looks[20] >= 15, "and back: %u %u", looks[10], looks[20]);

	/* a channel written while the scan runs, by whatever: seen in the next pass */
	clear();
	put(0, 14600000, 0); put(10, 14200000, 1); put(20, 14200000, 2);
	begin(1); passes(20);
	put(20, 14750000, 2); gStoreChanges++;
	passes(150); count(); passes(16);
	CHECK(looks[20] == 16, "moved to a frequency of its own: %u", looks[20]);
	filled[10] = false; put(20, 14200000, 2); gStoreChanges++;
	passes(150); count(); passes(16);
	CHECK(looks[20] == 16, "the first one deleted: %u", looks[20]);

	/* a zone where nothing is on the scan list: all of its channels, with their twins */
	clear(); zone = 1;
	put(0, 14600000, 0); put(10, 14200000, 1); put(20, 14200000, 2); put(30, 14200000, 3);
	for (unsigned i = 0; i <= 30; i++) chan[i].scan = false;
	in_zone[10] = false;
	begin(-1); passes(2); count(); passes(16);
	CHECK(s_scan_fallback && !looks[10] && looks[20] >= 16 && looks[20] <= 17 && looks[30] == 2, "a zone without a scan list: %u %u %u", looks[10], looks[20], looks[30]);

	/* squelch 0 on one of them, a set modulation, no record of our own: never left out */
	clear();
	put(0, 14600000, 0); put(10, 14200000, 1); put(20, 14200000, 2); chan[20].mod = MOD_FM;
	put(21, 14200000, 2); chan[21].has_ext = false; put(22, 14200000, 2); chan[22].mode = 1; put(23, 14200000, 2); chan[23].squelch = 5;
	begin(1); passes(2); count(); passes(16);
	CHECK(looks[10] == 16 && looks[20] == 16 && looks[21] == 16 && looks[22] == 16 && looks[23] == 16, "not the same for the receiver: %u %u %u %u", looks[20], looks[21], looks[22], looks[23]);

	/* the first one comes after a channel with squelch 0, so it is tuned without a look: its twin is not deaf */
	clear();
	put(0, 14600000, 0); put(9, 14650000, 0); chan[9].squelch = 0; put(10, 14200000, 1); put(20, 14200000, 2);
	begin(1); passes(20); on[0] = 14200000; on_n = 1; memset(stops, 0, sizeof stops); passes(3);
	CHECK(stops[20] >= 2, "a twin of one that is tuned without a look: %u", stops[20]);

	/* more frequencies busy than there are places: everything is looked at, and it ends */
	clear();
	put(0, 14600000, 0);
	for (unsigned i = 0; i < 12; i++) { put(100 + i, 15000000 + i * 1250, 1); put(200 + i, 15000000 + i * 1250, 2); on[i] = 15000000 + i * 1250; }
	put(300, 15500000, 1); put(301, 15500000, 2);
	begin(1); passes(20); on_n = 12; memset(stops, 0, sizeof stops); passes(3); count(); passes(8);
	CHECK(looks[301] == 8, "12 busy at once: %u", looks[301]);
	for (unsigned i = 0; i < 12; i++) CHECK(stops[200 + i], "twin %u has had its stop", 200 + i);
	on_n = 0; passes(12); count(); passes(16);
	CHECK(looks[301] == 2 && looks[205] == 2, "and quiet again: %u %u", looks[301], looks[205]);

	/* all 999 on one frequency; and 999 different ones that fall into the same place of the table */
	clear();
	for (unsigned i = 0; i < CHANNEL_COUNT; i++) put(i, 14200000, (uint16_t)(1 + i % 50));
	loads = 0; begin(1);
	CHECK(loads < 4 * CHANNEL_COUNT, "one frequency for all: %u reads", loads);
	passes(2); count(); passes(16);
	CHECK(looks[0] == 16 && looks[998] == 2 && looks_all < 16 * 130, "one frequency for all: %u %u, %u looks", looks[0], looks[998], looks_all);
	clear();
	for (unsigned i = 0; i < CHANNEL_COUNT; i++) put(i, 13600000 + (i % 100) * 256000 + i / 100, 0);
	begin(1); passes(2); count(); passes(2);
	CHECK(looks_all >= 2 * CHANNEL_COUNT - 2 && looks_all <= 2 * CHANNEL_COUNT + 2, "all different: %u looks", looks_all);
	/* 999 frequencies at any usual distance: the table finds a place soon, or the radio stands still at a start */
	static const uint32_t apart[] = { 1, 125, 250, 500, 625, 833, 1000, 1250, 2500, 10000, 12800, 100000, 125000, 128000 };
	for (unsigned k = 0; k < sizeof apart / sizeof apart[0]; k++) {
		for (unsigned i = 0; i < CHANNEL_COUNT; i++) put(i, 1800000 + i * apart[k], 0);
		loads = 0; scan_map();
		CHECK(loads < 4 * CHANNEL_COUNT, "%u0 Hz apart: %u reads", apart[k], loads);
	}

	/* the ends of the range, and programming's buffer is asked for first */
	clear();
	put(0, 14600000, 0); put(1, FREQ_MAX, 1); put(998, FREQ_MAX, 2); chan[1].narrow = chan[998].narrow = true;
	gStoreSecFlush = flush_ok; flushes = 0; begin(1); passes(2); count(); passes(16);
	CHECK(flushes == 1 && looks[1] >= 16 && looks[998] == 2, "1300 MHz: %u %u, flush %u", looks[1], looks[998], flushes);

	/* nothing to scan: it ends; one channel: it goes on */
	clear(); begin(1); step();
	CHECK(!SCAN_Active(), "no channel");
	clear(); put(0, 14600000, 0); begin(1); count(); passes(5);
	CHECK(looks[0] >= 5, "one channel");

	/* a mode ran on the channel the scan stopped on: the next hop ends it, once, and the scan goes on */
	clear();
	put(0, 14600000, 0); put(10, 14200000, 1);
	begin(1); s_mode_run = 7; s_mode_try = 99; mode_stops = 0;
	passes(2);
	CHECK(mode_stops == 1 && !s_mode_run && !s_mode_try && looks[10], "the mode ended %u times", mode_stops);
}

/* any list, any signals: a channel alone or first is looked at in each pass, any other at least one pass in 8 and, when
 * its frequency has a signal for 2 passes, then too */
static void random_lists(void)
{
	unsigned saved = 0, all = 0;

	for (unsigned seed = 1; seed <= 150; seed++) {
		srand(seed);
		clear();
		put(0, 14600000, 0);
		unsigned n = 5 + (unsigned)rand() % 200, freqs = 1 + (unsigned)rand() % (n / 2 + 1);
		for (unsigned i = 0; i < n; i++) {
			unsigned at = 1 + (unsigned)rand() % 998;
			put(at, 14200000 + (unsigned)rand() % freqs * 625, (uint16_t)(rand() % 5));
			chan[at].narrow = rand() % 3 == 0;
			chan[at].scan = rand() % 8 != 0;
			if (rand() % 6 == 0) chan[at].squelch = (uint8_t)(rand() % 11);
		}
		if (rand() % 3 == 0) { zone = 1; for (unsigned i = 1; i < CHANNEL_COUNT; i++) in_zone[i] = rand() % 2; }
		begin(rand() % 2 ? 1 : -1);
		if (seed % 2) passes(1 + (unsigned)rand() % 30);
		count(); memset(stops, 0, sizeof stops); passes(9);
		unsigned eligible = 0;
		for (unsigned i = 0; i < CHANNEL_COUNT; i++) {
			if (!filled[i] || !chan[i].scan || (zone && !in_zone[i])) { CHECK(!looks[i], "seed %u: %u is not in the list", seed, i); continue; }
			eligible++;
			CHECK(looks[i] || stops[i], "seed %u: %u not visited in 9 passes", seed, i);
		}
		saved += eligible * 9u - looks_all; all += eligible * 9u;
		on[0] = 14200000 + (unsigned)rand() % freqs * 625; on_n = 1;
		memset(stops, 0, sizeof stops); TONEWAIT_Clear(); passes(3);
		for (unsigned i = 0; i < CHANNEL_COUNT; i++)
			if (filled[i] && chan[i].scan && (!zone || in_zone[i]) && chan[i].rx == on[0])
				CHECK(stops[i] >= 1, "seed %u: %u (squelch %u) has a signal and no stop", seed, i, chan[i].squelch);
	}
	printf("  150 lists: %u of %u looks saved\n", saved, all);
}

int main(void)
{
	plain(1);
	plain(-1);
	corners();
	random_lists();
	printf(bad ? "scantwin_host: %d FAILED\n" : "scantwin_host: all passed\n", bad);
	return bad != 0;
}
