/* PC test of SYSTEM_WaitUs and SYSTEM_WaitUntil (src/driver/system.c, included here over made-up timers): the CPU rests
 * through the fast scan's wait when it may; a wait is never short, and longer only by a few counts; Timer 3 is left as it
 * was. Built and run by tests/system_wait_host.py. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define BSP_AC695N_H                           /* our registers instead of the chip's */
#define REG32(a) (*reg(a))
static volatile uint32_t t2[3], t3[3];
static uint32_t now, ran;                      /* Timer 2's counts so far; those spent running */
static uint32_t step = 1;                      /* what one look at the timer takes */

static volatile uint32_t *reg(uint32_t a)
{
	if (a == 0x1E0604u) {
		now += step;
		ran += step;
		t2[1] = now & 0xFFFFu;
	}
	return a >= 0x1E0700u ? &t3[(a - 0x1E0700u) / 4u] : &t2[(a - 0x1E0600u) / 4u];
}

static void P33_Or(uint16_t a, uint8_t v) { (void)a; (void)v; }

#define SYSTEM_HOST_TEST 1
#include "../src/driver/system.c"

static int bad, naps, asked, given_back;
static bool global, irq_on;
static uint32_t early;                         /* another interrupt ends every rest after so many counts, 0 = none */
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

void IRQ_InitKeep(void) { }
void IRQ_Request(uint8_t n, uint8_t pri, void (*h)(void)) { (void)pri; (void)h; CHECK(n == 7, "interrupt %d", n); asked++; }
void IRQ_Free(uint8_t n) { (void)n; given_back++; }
void IRQ_GlobalOn(void) { global = true; }
void IRQ_GlobalOff(void) { global = false; }
bool IRQ_GlobalIsOn(void) { return global; }

void SYSTEM_HostIdle(void)
{
	uint32_t n = t3[2];

	naps++;
	CHECK(global, "resting with the interrupts off: nothing would end it");
	CHECK((t3[0] & 1u) && n && n <= 3750u, "Timer 3 runs, 10 ms at most (%u)", (unsigned)n);
	now += early && early < n ? early : n;
}

static void one(uint32_t us, uint8_t rest_set, bool naps_wanted, uint32_t most)
{
	uint32_t need = (us * 375u + 999u) / 1000u, from, w = gSystemWaited;

	gSystemRest = rest_set;
	naps = asked = given_back = 0;
	t3[0] = 0x1234u & ~1u;
	t3[2] = 77u;
	from = now;
	ran = 0;
	SYSTEM_WaitUs(us);
	from = now - from;
	CHECK(from >= need && from <= need + 2u + 3u * step, "%u us, rest %u: %u counts for %u", (unsigned)us, rest_set, (unsigned)from, (unsigned)need);
	CHECK((naps > 0) == naps_wanted, "%u us, rest %u: %d rests", (unsigned)us, rest_set, naps);
	CHECK(asked == given_back && asked == naps_wanted, "the interrupt asked for %d times, given back %d", asked, given_back);
	CHECK(t3[2] == 77u, "Timer 3's period as before");
	CHECK(t3[0] == (naps ? 0x5234u : 0x1234u), "Timer 3's setting as before, only its request cleared (%x)", (unsigned)t3[0]);
	CHECK(global == irq_on, "the interrupts as before");
	CHECK(ran <= most, "%u us, rest %u: ran %u counts of %u", (unsigned)us, rest_set, (unsigned)ran, (unsigned)need);
	CHECK(gSystemWaited - w >= need, "counted as waiting");
}

static void hook(void) { }

int main(void)
{
	SYSTEM_TimeInit();
	for (step = 1; step <= 5; step += 2) {
		one(5200, 0, false, 2100);             /* not allowed: the loop, as before */
		one(5200, 2, true, 60 + 6 * step);     /* the scan's look: 1950 counts, at most about 60 of them running */
		one(3200, 2, true, 60 + 6 * step);     /* the spectrum's */
		one(5200, 1, true, 60 + 6 * step);
		one(500, 2, false, 300);               /* too short to be worth it */
		one(40000, 2, true, 100 + 12 * step);  /* longer than one rest */
	}
	step = 1;
	for (early = 1; early < 2000; early += 97)     /* other interrupts end it early: it rests again, never short */
		one(5200, 2, true, 2100);
	early = 0;
	now = 65000;                                   /* over the 16 bit wrap */
	one(5200, 2, true, 70);
	global = irq_on = true;                        /* interrupts left on, as after Bluetooth: it rests, they stay on */
	one(5200, 2, true, 70);
	global = irq_on = false;
	gSystemIdle = hook;                            /* work to do between ticks: no rest */
	one(5200, 2, false, 2100);
	gSystemIdle = 0;
	s_rest_bad = true;                             /* a restart in the middle of a rest: never again */
	one(5200, 2, false, 2100);
	s_rest_bad = false;
	gSystemRest = 2;                               /* the main loop's wait, as before */
	for (int i = 0; i < 50; i++) {
		uint32_t t = SYSTEM_Ms() + 2u;

		naps = 0;
		SYSTEM_WaitUntil(t);
		CHECK((int32_t)(SYSTEM_Ms() - t) >= 0 && SYSTEM_Ms() - t <= 1u && naps, "a tick's wait: %u, %d rests", (unsigned)(SYSTEM_Ms() - t), naps);
	}
	printf(bad ? "system_wait_host: %d FAILED\n" : "system_wait_host: all passed\n", bad);
	return bad != 0;
}
