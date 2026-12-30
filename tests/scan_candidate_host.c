/* Production app scheduler + scan.c. Inputs are receiver events, not simulated RF performance. */
#include <assert.h>
#include <stdio.h>
#include "radio/radio.h"
#include "radio/scan.h"
#include "radio/tonewait.h"
#include "radio/scantwin.h"

#define APP_TICK_MS 10u
#define SWEEP_N 4
Vfo_t gVfo;
static bool s_sweep, carrier, overlay, broadcast, probe_hit, have_next;
static uint16_t s_scan_wait;
static uint16_t s_mode_run;              /* the mode of the channel it stopped on (issue 278): ended before the next */
static uint32_t s_mode_try;
static void mode_stop(void) { s_mode_run = 0; }
static unsigned hops, probes, applies, carrier_reads;
static RadioState_t state;
static bool s_mr;
static int s_ch;
static uint16_t look;
static uint32_t clock_ms;
static unsigned kept;

bool RADIO_Carrier(void) { carrier_reads++; return carrier; }
bool RADIO_OverlayOn(void) { return overlay; }
RadioState_t RADIO_State(void) { return state; }
bool RADIO_IsAm(void) { return gVfo.mod == MOD_AM || (gVfo.mod == MOD_AUTO && gVfo.freq == 12500000u); }
void RADIO_ProbeBegin(void) {}
static bool sim;
#if FAST_SCAN
static bool sim_hit(void);
#else
static bool sim_hit(void) { return false; }
#endif
bool RADIO_ProbeHit(void) { probes++; return sim ? sim_hit() : probe_hit; }
uint16_t RADIO_ProbeLook(void) { return look; }
void AUTOSQ_LookReal(void) { kept++; }
uint32_t SYSTEM_Ms(void) { return clock_ms; }
void SCANTWIN_Heard(unsigned n, const Vfo_t *v) { (void)n; (void)v; }     /* tests/scantwin_host.c */
void RADIO_Apply(void) { applies++; }
static bool bc_mode(const Vfo_t *v) { (void)v; return broadcast; }
static void sweep_end(void) { s_sweep = false; }
static bool scan_next(void)
{
	if (!have_next) { SCAN_Stop(); return false; }
	hops++;
	if (sim) {
		s_ch = (s_ch + 1) % 17;
		gVfo.rx_tone = s_ch < 8;             /* some of them */
	}
	return true;
}
#include "app_scan.inc"

static void start(unsigned mod, bool tone, ScanResume_t mode)
{
	gVfo = (Vfo_t){ .freq = 14652000u, .mod = mod, .squelch = 3, .rx_tone = tone ? 1 : 0 };
	s_sweep = carrier = overlay = broadcast = false;
	probe_hit = have_next = true;
	state = RADIO_RX;
	hops = probes = applies = carrier_reads = s_scan_wait = 0;
	TONEWAIT_Clear();
	SCAN_Start(1, mode, APP_TICK_MS);
}

#if FAST_SCAN
/* A scan of 17 channels, a look 12 ms. Channel 3 has a carrier: without its tone, and from call_at with it. Channel 12
 * (no tone set) has a call from other_at. A call opens the squelch 0.2 s after the stop, or
 * after it began. */
static uint32_t car_from, car_to, call_at, other_at, heard3, heard12, stops3, passes, call_look, from;
static bool before;                          /* without the waits, to compare */
static bool sim_hit(void)
{
	clock_ms += 12;
	passes += s_ch == 0;
	look = 100;
	if (s_ch == 3 && clock_ms >= car_from && clock_ms < car_to)
		look = clock_ms >= call_at ? (uint16_t)call_look : 140;
	if (s_ch == 12 && clock_ms >= other_at)
		look = 150;
	return look > 100;
}
static void run_sim(uint32_t ms)
{
	uint32_t stop = 0;

	start(MOD_FM, true, SCAN_RESUME_TIME);
	sim = s_mr = true;
	s_ch = 0;
	heard3 = heard12 = stops3 = passes = 0;
	from = clock_ms;
	while (clock_ms - from < ms) {
		bool was = s_sweep;
		if (!s_sweep) {
			bool ours = s_ch == 3 ? clock_ms >= 200u + call_at && call_at != ~0u : s_ch == 12;
			carrier = look > 100 && clock_ms - stop >= 30;
			state = carrier && ours && clock_ms - stop >= 200 ? RADIO_RX_OPEN : RADIO_RX;
			if (state == RADIO_RX_OPEN) {
				if (s_ch == 3 && !heard3) heard3 = clock_ms;
				if (s_ch == 12 && !heard12) heard12 = clock_ms;
			}
			clock_ms += APP_TICK_MS;
		}
		if (before)
			TONEWAIT_Clear();
		scan_tick();
		if (!s_sweep && was) {
			stop = clock_ms;
			look = look > 100 ? look : 0;
			stops3 += s_ch == 3;
			state = RADIO_RX;
			carrier = false;
		}
	}
	sim = s_mr = false;
}
static void tone_waits(void)
{
	uint32_t worst = 0, sum = 0, worst2 = 0;

	/* two minutes of somebody else's carrier */
	clock_ms = 1000; car_from = 0; car_to = call_at = other_at = ~0u;
	run_sim(120000);
	printf("  2 minutes of a carrier without the tone: %u stops, %u passes\n", stops3, passes);
	assert(before || (stops3 <= 36 && passes > 400));
	/* a call with the tone on top of it, as strong as it, at any moment; and one 6 dB stronger */
	for (unsigned k = 0; k < 2; k++) {
		call_look = k ? 152 : 140;
		worst = sum = 0;
		for (unsigned i = 0; i < 200; i++) {
			clock_ms = 1000; call_at = 20000 + i * 97;
			run_sim(50000);
			assert(heard3);
			sum += heard3 - call_at;
			if (heard3 - call_at > worst) worst = heard3 - call_at;
		}
		printf("  a call there%s: heard after %u ms, at worst %u\n", k ? ", 6 dB stronger" : "", sum / 200, worst);
		assert(worst < (k ? 1400u : 6000u));
	}
	/* a repeater that stays up between two calls, 1 to 8 s without its tone */
	call_look = 140;
	for (uint32_t gap = 1000; gap <= 8000; gap += 1000) {
		worst = 0;
		for (unsigned i = 0; i < 100; i++) {
			clock_ms = 1000; car_from = 5000 + i * 31; call_at = car_from + gap;
			run_sim(20000);
			assert(heard3);
			if (heard3 - call_at > worst) worst = heard3 - call_at;
		}
		printf("  %u s without the tone, then a call: at worst %u ms\n", gap / 1000, worst);
		assert(worst < 2500u);
	}
	/* a call elsewhere meanwhile */
	car_from = 0; call_at = ~0u; sum = 0;
	for (unsigned i = 0; i < 200; i++) {
		clock_ms = 1000; other_at = 20000 + i * 97;
		run_sim(45000);
		assert(heard12);
		sum += heard12 - other_at;
		if (heard12 - other_at > worst2) worst2 = heard12 - other_at;
	}
	printf("  a call on another channel meanwhile: heard after %u ms, at worst %u\n", sum / 200, worst2);
	other_at = ~0u;
	assert(before || kept);
}
#endif

static void wait_until_hop(unsigned ms)
{
	unsigned before = hops;
	for (unsigned t = 10; t < ms; t += 10) {
		scan_tick();
		assert(hops == before);
	}
	scan_tick();
	assert(hops == before + 1);
}

int main(void)
{
	/* Normal dwell, including a build without the fast sweep, stays 60 ms. */
	start(MOD_FM, false, SCAN_RESUME_CARRIER);
	gVfo.squelch = 0;
	scan_hop();
	assert(applies == 1 && probes == 0);
	wait_until_hop(60);
#if FAST_SCAN
	/* A tone setting by itself must not make a noise-only check longer. */
	for (unsigned tone = 0; tone < 2; tone++) {
		start(MOD_FM, tone, SCAN_RESUME_CARRIER);
		scan_hop();
		wait_until_hop(120);
		assert(s_scan_wait == 0);
	}
	start(MOD_AUTO, false, SCAN_RESUME_CARRIER);
	scan_hop();
	wait_until_hop(120);
	/* AM, automatic airband, USB and broadcast FM retain their former window. */
	for (unsigned mode = 0; mode < 4; mode++) {
		start(mode == 0 ? MOD_AM : mode == 1 ? MOD_USB : mode == 2 ? MOD_AUTO : MOD_FM,
		      false, SCAN_RESUME_CARRIER);
		if (mode == 2) gVfo.freq = 12500000u;
		broadcast = mode == 3;
		scan_hop();
		wait_until_hop(300);
	}
	/* A carrier on the last short-window tick keeps 300 ms even if it immediately fades. */
	start(MOD_FM, false, SCAN_RESUME_CARRIER);
	scan_hop();
	for (unsigned i = 0; i < 11; i++) scan_tick();
	carrier = true; scan_tick();
	carrier = false;
	assert(hops == 1);
	wait_until_hop(180);
	/* A sustained carrier with no matching tone still gets the entire 400 + 300 ms budget. */
	start(MOD_FM, true, SCAN_RESUME_CARRIER);
	scan_hop(); carrier = true;
	wait_until_hop(700);
	/* Late audio / tone acquisition must win over the timer. */
	for (unsigned tone = 0; tone < 2; tone++) {
		start(MOD_FM, tone, SCAN_RESUME_CARRIER);
		scan_hop(); carrier = true;
		for (unsigned i = 0; i < (tone ? 69u : 29u); i++) scan_tick();
		assert(hops == 1 && !SCAN_Holding());
		state = RADIO_RX_OPEN; scan_tick();
		assert(SCAN_Holding() && hops == 1);
		for (unsigned i = 0; i < 600; i++) scan_tick();
		assert(SCAN_Holding() && hops == 1);
		state = RADIO_RX; carrier = false;
		wait_until_hop(2000);
		assert(!SCAN_Holding());
	}
	/* TIME and SEARCH resume semantics survive the new candidate path. */
	start(MOD_FM, false, SCAN_RESUME_TIME); scan_hop();
	state = RADIO_RX_OPEN; carrier = true; scan_tick();
	wait_until_hop(5000);
	start(MOD_FM, false, SCAN_RESUME_SEARCH); scan_hop();
	state = RADIO_RX_OPEN; carrier = true; scan_tick();
	assert(!SCAN_Active() && hops == 1);
	/* No receiver polling added to quiet probe batches, overlays or stopped scans. */
	start(MOD_FM, false, SCAN_RESUME_CARRIER); probe_hit = false; scan_hop();
	assert(s_sweep && probes == SWEEP_N);
	scan_tick(); assert(probes == 2 * SWEEP_N && carrier_reads == 0);
	overlay = true; scan_tick(); assert(probes == 2 * SWEEP_N && carrier_reads == 0);
	overlay = false; SCAN_Stop(); scan_tick(); assert(carrier_reads == 0);
	/* Skip/restart cannot carry a prior candidate's longer dwell into the next one. */
	start(MOD_FM, false, SCAN_RESUME_CARRIER); scan_hop();
	carrier = true; scan_tick(); carrier = false;
	SCAN_Skip(); wait_until_hop(60); wait_until_hop(120);
	SCAN_Stop(); SCAN_Start(-1, SCAN_RESUME_CARRIER, APP_TICK_MS);
	assert(SCAN_Dir() == -1); wait_until_hop(60); wait_until_hop(120);
	/* Empty/exhausted scan lists remain stopped. */
	have_next = false; scan_hop(); assert(!SCAN_Active() && !s_sweep);
#else
	start(MOD_FM, true, SCAN_RESUME_CARRIER); scan_hop();
	wait_until_hop(60);
	assert(applies == 2 && probes == 0);
#endif
#if FAST_SCAN
	for (int i = 1; i >= 0; i--) {
		before = i;
		puts(before ? " a stop on every pass, as before:" : " with the waits:");
		tone_waits();
	}
#endif
	printf("scan candidates (FAST_SCAN=%d): timing, mode guards, tone waits, resume and sweep checks passed\n", FAST_SCAN);
	return 0;
}
