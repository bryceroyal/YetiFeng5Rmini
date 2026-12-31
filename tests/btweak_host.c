/* PC test of answers over a weak Bluetooth link, end to end: the clock (src/driver/system.c over a made-up timer), the BLE
 * backend (tests/btweak_le.c includes it), the GATT server and the command link (src/app/monitor.c). The controller is pretended:
 * a call of it takes as long as the test says, and packets are done late or never. The main loop is a clear of the watchdog,
 * BTLE_Tick and MON_Pump, as in src/app/app.c. Built and run by tests/btweak_host.py. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BSP_AC695N_H                         /* our registers instead of the chip's */
#define REG32(a) (*reg(a))
static uint64_t ticks;                       /* real time, `rate` a millisecond */
static uint32_t rate = 375;
static uint64_t turn0;                       /* the pending bit: turns seen when it was cleared */
static uint32_t other[4];
static uint32_t t2con;
static void (*t2_irq)(void);
static bool irq_dead;                        /* the interrupt does not come: only the pending bit tells */

/* reads give the timer, and a write of CON bit 14 clears the pending bit: seen at the next access */
static uint32_t cnt, con;
static void settle(void)
{
	if (con & 1u << 14)
		turn0 = ticks >> 16;
	con = t2con = con & 0x3FFFu;
}
static void advance(uint64_t n)              /* the timer runs on, with its interrupt at every turn */
{
	while (n) {
		uint64_t k = 65536u - (ticks & 0xFFFFu);
		if (k > n)
			k = n;
		settle();
		ticks += k;
		n -= k;
		if (!(ticks & 0xFFFFu) && t2_irq && !irq_dead)
			t2_irq();
	}
}
static volatile uint32_t *reg(uint32_t a)
{
	settle();
	con = t2con | ((ticks >> 16) != turn0 ? 1u << 15 : 0);
	if (a == 0x1E0600u)
		return &con;
	if (a == 0x1E0604u) {
		advance(1);
		cnt = (uint32_t)(ticks & 0xFFFFu);
		return &cnt;
	}
	return &other[a >> 2 & 3u];
}
static uint64_t fed, longest;                /* the watchdog cleared last; the longest time between two clears */
static uint64_t stood;                       /* the longest round of the main loop */
#define WATCHDOG_MS 4000u                    /* measured on a radio (2026-12-31): 3.9 s pass, 4.2 s restart it */
static void P33_Or(uint16_t a, uint8_t v)
{
	(void)a; (void)v;
	if (ticks - fed > longest)
		longest = ticks - fed;
	fed = ticks;
}
#define SYSTEM_HOST_TEST 1
#include "../src/driver/system.c"
void SYSTEM_HostIdle(void) { advance(rate); }

#include "app/monitor.h"
#include "app/audiolink.h"
#include "bt/gatt.h"
void IRQ_InitKeep(void) { }
void IRQ_Request(uint8_t n, uint8_t pri, void (*h)(void)) { (void)pri; if (n == 6) t2_irq = h; }
void IRQ_Free(uint8_t n) { if (n == 6) t2_irq = 0; }
void IRQ_GlobalOn(void) { }
void IRQ_GlobalOff(void) { }
void IRQ_Init(void) { }
bool IRQ_GlobalIsOn(void) { return false; }

extern void hci_packet_handler(uint8_t type, uint8_t *p, uint16_t n);
extern void BTLE_Tick(void);
extern void LE_Setup(void (*rx)(const uint8_t *, uint16_t));

/* ------------------------------------------------------------------ the controller and the phone */
static uint32_t send_ms;                     /* what handing over a packet takes */
static uint32_t pass_ms, done_ms;            /* what one call takes; a packet is done so long after the one before (0: at once) */
static uint32_t wild;                       /* calls take anything up to this */
static bool dead;                            /* no packet is ever done */
static unsigned in_air;
static uint64_t done_at;
static char heard[60000];
static unsigned heard_n, sent_n;

int le_hci_send_acl_packet(const uint8_t *p, uint16_t n)
{
	if (n > 11 && p[6] == 4 && p[8] == 0x1B) {   /* a notification: what the phone reads */
		for (int i = 11; i < n && heard_n < sizeof heard - 1u; i++)
			heard[heard_n++] = (char)p[i];
		heard[heard_n] = 0;
	}
	if (!in_air++)
		done_at = ticks + (uint64_t)done_ms * rate;
	advance((uint64_t)send_ms * rate);
	sent_n++;
	return 0;
}
void hci_controller_run_loop(void)
{
	uint8_t back[7] = { 0x13, 5, 1, 0x40, 0, 1, 0 };

	advance((uint64_t)(wild ? (unsigned)rand() % wild : pass_ms) * rate + 4u);
	while (in_air && !dead && ticks >= done_at) {
		in_air--;
		done_at += (uint64_t)done_ms * rate;
		if (done_at < ticks && in_air)
			done_at = ticks + (uint64_t)done_ms * rate;
		hci_packet_handler(4, back, sizeof back);
		if (done_ms)
			break;
	}
}

static void phone(const uint8_t *att, int n)
{
	uint8_t p[300] = { 0x40, 0x20, (uint8_t)(n + 4), 0, (uint8_t)n, 0, 4, 0 };
	memcpy(p + 8, att, (size_t)n);
	hci_packet_handler(2, p, (uint16_t)(8 + n));
}
static void command(const char *s)
{
	uint8_t a[23] = { 0x52, GATT_H_RX, 0 };
	size_t n = strlen(s);
	memcpy(a + 3, s, n);
	phone(a, (int)(3 + n));
}
static void link_up(void)
{
	uint8_t e[21] = { 0x3E, 19, 0x01, 0, 0x40, 0, 1, 0, 1, 2, 3, 4, 5, 6, 24, 0, 0, 0, 0x90, 1, 0 };
	uint8_t on[5] = { 0x52, GATT_H_TX_CCCD, 0, 1, 0 };
	in_air = 0;
	hci_packet_handler(4, e, sizeof e);
	phone(on, 5);
}
static void link_down(void)
{
	uint8_t e[6] = { 0x05, 4, 0, 0x40, 0, 0x08 };
	hci_packet_handler(4, e, sizeof e);
	in_air = 0;
}

static void rounds(unsigned n)
{
	while (n--) {
		uint64_t from = ticks;
		SYSTEM_WatchdogClear();
		BTLE_Tick();
		MON_Pump();
		if (ticks - from > stood)
			stood = ticks - from;
		advance(2u * rate);
		(void)SYSTEM_Ms();
		gAppsUptimeMs += 2u;
	}
}
static void link_new(void)                  /* a good link, nothing on its way */
{
	pass_ms = done_ms = send_ms = 0;
	dead = false;
	link_down();
	rounds(600);
	link_up();
	rounds(1200);
	heard_n = 0;
	heard[0] = 0;
	fed = ticks;
	longest = stood = 0;
}

/* ------------------------------------------------------------------ the command: lines of an app, as "!app 48" */
static unsigned s_lines;
static bool app_lines(const char *a)
{
	char b[80];
	s_lines = (unsigned)atoi(a);
	for (unsigned i = 0; i < s_lines; i++) {
		snprintf(b, sizeof b, "@l %02u 0123456789 0123456789 0123456789 0123456789 end", i);
		MON_Line(b);
	}
	return true;
}
static bool whole(unsigned lines, const char *t)     /* t: exactly that answer */
{
	char b[80];
	for (unsigned i = 0; i < lines; i++) {
		int n = snprintf(b, sizeof b, "@l %02u 0123456789 0123456789 0123456789 0123456789 end\r\n", i);
		if (strncmp(t, b, (size_t)n))
			return false;
		t += n;
	}
	return !strcmp(t, "@ok\r\n");
}

static int bad;
static void check(bool ok, const char *what) { printf("%-5s %s\n", ok ? "ok" : "FAIL", what); bad += !ok; }
static unsigned real_ms(uint64_t t) { return (unsigned)(t / rate); }
static unsigned gap;                         /* the longest time without a clear of the watchdog since the last check of it */
static unsigned round_ms(void)               /* the longest round of the main loop since link_new */
{
	if (real_ms(longest) > gap)
		gap = real_ms(longest);
	return real_ms(stood);
}
/* nothing stands still for 8 s, and the watchdog never comes near its limit */
static void limits(unsigned w, const char *what)
{
	check(w < 8000u && gap < WATCHDOG_MS - 500u, what);
	printf("      without a clear of the watchdog: %u ms\n", gap);
	gap = 0;
}

/* the longest round, over all lengths of a call in [from, to] */
static unsigned worst(unsigned from, unsigned to, unsigned step, unsigned commands, const char *cmd, unsigned done, unsigned *at)
{
	unsigned w = 0;
	for (unsigned p = from; p <= to; p += step) {
		link_new();
		pass_ms = p;
		done_ms = done == 1u ? p : done;
		dead = done == 9999u;
		for (unsigned i = 0; i < commands; i++)
			command(cmd);
		rounds(3);
		if (round_ms() > w) {
			w = round_ms();
			*at = p;
		}
	}
	return w;
}

int main(void)
{
	unsigned at = 0, w;

	SYSTEM_TimeInit();
	gMonApp = app_lines;
	LE_Setup(MON_BtReceive);

	link_new();
	command("!app 2\r");
	rounds(3);
	check(whole(2, heard), "a good link: the answer is whole");
	link_new();
	done_ms = 8;                                 /* 6 packets on their way, 50 ms for them: the slow rate we ask for */
	command("!app 48\r");
	rounds(3);
	printf("      48 lines at 2.5 kB/s: %u ms\n", round_ms());
	check(whole(48, heard), "the longest answer we know (48 records) at the usual rate: whole");
	link_new();
	pass_ms = 25;
	command("!app 2\r");
	rounds(3);
	check(whole(2, heard), "calls of 25 ms: a short answer is whole");

	link_new();
	pass_ms = done_ms = 35;
	command("!app 20\r");
	rounds(3);
	check(whole(20, heard), "calls of 35 ms, a packet with each: 20 lines are whole");
	link_new();
	pass_ms = 31;
	done_ms = 100;
	command("!app 3\r");
	rounds(3);
	check(whole(3, heard), "calls of 31 ms, a packet every 100 ms: 3 lines are whole");
	link_new();
	done_ms = 25;
	command("!app 48\r");
	rounds(3);
	printf("      48 lines, a packet every 25 ms: %u ms\n", round_ms());
	check(whole(48, heard), "the longest answer on a slow link that is not bad: whole");
	SYSTEM_SetTicksPerSec(2500000);              /* the fast clock with the FM radio on: a turn is 26 ms */
	rate = 2500;
	link_new();
	pass_ms = done_ms = 18;
	command("!app 48\r");
	rounds(3);
	check(whole(48, heard), "the same with the FM radio's fast clock and calls of 18 ms");
	w = worst(1, 1500, 7, 8, "!app 9\r", 1, &at);
	limits(w, "and with calls up to 1.5 s then");
	SYSTEM_SetTicksPerSec(375000);
	rate = 375;
	link_new();

	/* a call of the controller takes long: one packet done with each */
	w = worst(1, 1500, 1, 1, "!app 1\r", 1, &at);
	printf("      one short answer: at most %u ms (calls of %u ms)\n", w, at);
	limits(w, "one short answer never comes near the watchdog's 4 s");
	w = worst(1, 1500, 1, 1, "!app 48\r", 1, &at);
	printf("      a long answer: at most %u ms (calls of %u ms)\n", w, at);
	limits(w, "nor does a long one");
	w = worst(1, 1500, 1, 8, "!app 3\r", 1, &at);
	printf("      eight commands at once: at most %u ms (calls of %u ms)\n", w, at);
	limits(w, "nor do eight commands at once");
	w = worst(0, 1500, 1, 8, "!app 3\r", 9999, &at);
	printf("      no packet is ever done: at most %u ms (calls of %u ms)\n", w, at);
	limits(w, "nor a link that takes nothing at all");
	w = 0;
	srand(1);
	for (unsigned i = 0; i < 1500; i++) {
		link_new();
		wild = 1u + (unsigned)rand() % 1500u;
		done_ms = rand() % 3 ? 0 : 1u + (unsigned)rand() % 800u;
		for (int k = rand() % 8; k >= 0; k--)
			command("!app 9\r");
		rounds(2);
		if (round_ms() > w) {
			w = round_ms();
			at = wild;
		}
		wild = 0;
	}
	printf("      calls that differ, at random: at most %u ms (calls up to %u ms)\n", w, at);
	limits(w, "nor calls of any length up to 1.5 s, mixed");
	w = 0;
	for (unsigned s = 1; s <= 1000; s += 3) {
		link_new();
		send_ms = s;
		for (int i = 0; i < 8; i++)
			command("!app 9\r");
		rounds(2);
		if (round_ms() > w)
			w = round_ms();
	}
	printf("      handing over a packet takes long: at most %u ms\n", w);
	limits(w, "nor when the library takes its time with the packet itself, up to 1 s");
	link_new();
	pass_ms = 5000;
	command("!app 2\r");
	rounds(1);
	(void)round_ms();
	check(gap >= WATCHDOG_MS, "a step that hangs is not hidden from the watchdog");
	gap = 0;
	irq_dead = true;
	w = worst(0, 170, 1, 8, "!app 3\r", 9999, &at);
	limits(w, "without the timer's interrupt: right while calls take under a turn of the timer");
	irq_dead = false;

	/* cut, then the link is good again */
	{
		bool good = true, was_cut = false;
		for (unsigned p = 50; p <= 900 && good; p += 25) {
			link_new();
			pass_ms = done_ms = p;
			command("!app 20\r");
			rounds(2);
			pass_ms = done_ms = 0;
			rounds(1200);
			was_cut |= !whole(20, heard);
			heard_n = 0;
			heard[0] = 0;
			command("!app 2\r");
			rounds(3);
			good = whole(2, heard[0] == '\r' ? heard + 2 : heard);
			if (!good)
				printf("      after calls of %u ms: \"%s\"\n", p, heard);
			heard_n = 0;
			heard[0] = 0;
			command("!app 1\r");
			rounds(3);
			good = good && whole(1, heard);
		}
		check(good && was_cut, "after a cut answer: the next one is whole and on a line of its own, the one after it as always");
	}
	link_new();
	dead = true;
	command("!app 20\r");
	rounds(2);
	link_down();
	dead = false;
	rounds(600);
	link_up();
	rounds(1200);
	heard_n = 0;
	heard[0] = 0;
	command("!app 2\r");
	rounds(3);
	check(whole(2, heard[0] == '\r' ? heard + 2 : heard), "the link lost in an answer: the new link answers");
	MON_Feed((const uint8_t *)"!app 1\r", 7);
	puts(bad ? "btweak_host: FAILED" : "btweak_host: all passed");
	return bad != 0;
}
