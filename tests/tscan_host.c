/* PC test of TONE SCAN (tests/tscan_host.py): app.c's tscan_* and the driver's BK4819_CssScanRead, as they are in the sources, on
 * readings of REG_69, REG_6A and REG_68 taken from three radios while a known tone was on the air (2027-01-01). */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "driver/bk4819.h"
#include "radio/tones.h"

#define APP_TICK_MS 2u
typedef struct { uint16_t r69, r6a, r68; } Read_t;
static Read_t now;
static struct { uint16_t rx_tone, tx_tone; } gVfo;
static struct { uint8_t raw[0x40]; } gStock;
static bool s_tscan;
static uint16_t s_tscan_last, s_tscan_ms;
static uint8_t s_tscan_same, s_entry_len;
static int bad, beeps;

uint16_t BK4819_ReadRegister(uint8_t r) { return r == 0x69 ? now.r69 : r == 0x6A ? now.r6a : r == 0x68 ? now.r68 : 0; }
void BK4819_WriteRegister(uint8_t r, uint16_t v) { (void)r; (void)v; }
static void SCAN_Stop(void) {}
static void RADIO_Apply(void) {}
static void RADIO_Beep(uint16_t hz, uint16_t ms) { (void)hz; (void)ms; beeps++; }
#include "tscan.inc"

/* The tone found in these readings, one for each look; 0: none. */
static uint16_t scan(const Read_t *r, unsigned n)
{
	tscan_start();
	for (unsigned i = 0; i < n && s_tscan; i++) {
		now = r[i];
		for (unsigned t = 0; t < 250u && s_tscan; t += APP_TICK_MS)
			tscan_tick();
	}
	if (s_tscan) {
		tscan_stop();
		return 0;
	}
	return gVfo.rx_tone;
}
#define IS(want, what, ...) do { static const Read_t r[] = { __VA_ARGS__ }; uint16_t g = scan(r, sizeof r / sizeof *r); char b[8], w[8]; \
	TONE_Format(b, g); TONE_Format(w, want); printf("%s %s: %s%s%s\n", g == (want) ? "ok  " : "FAIL", what, b, g == (want) ? "" : ", not ", g == (want) ? "" : w); bad += g != (want); } while (0)

int main(void)
{
	uint16_t d047 = 0;

	for (uint16_t t = 1; t <= TONE_DCS_COUNT; t++)
		if (TONE_DcsCode(t) == 047)
			d047 = t;
	IS(1000, "CTCSS 100.0, BK4819, one radio", { 0x4AAA, 0x0AAA, 0x0810 }, { 0x4AAA, 0x0AAA, 0x0811 });
	IS(1000, "CTCSS 100.0, BK4819, another", { 0x4555, 0x0555, 0x080E }, { 0x4555, 0x0555, 0x0811 });
	IS(1000, "the false word comes and goes", { 0x4AAA, 0x0AAA, 0x0811 }, { 0xCAAA, 0x0AAA, 0x0811 });
	IS(1000, "CTCSS 100.0, BK4829", { 0x871F, 0x0B04, 0x0810 }, { 0x871F, 0x0B04, 0x0812 });
	IS(0, "the false word alone", { 0x4AAA, 0x0AAA, 0x8810 }, { 0x4AAA, 0x0AAA, 0x8811 }, { 0x4555, 0x0555, 0x8474 });
	IS(0, "the end tone of 55 Hz is none", { 0x4AAA, 0x0AAA, 0x0470 }, { 0x4555, 0x0555, 0x0470 }, { 0xCAAA, 0x0AAA, 0x0471 });
	IS(0, "nothing", { 0x8800, 0x0000, 0x8AD7 }, { 0x8800, 0x0000, 0x8AD7 }, { 0x871F, 0x0B04, 0x8AD6 });
	IS(0, "one look is not enough", { 0x4AAA, 0x0AAA, 0x0811 }, { 0x4AAA, 0x0AAA, 0x8811 }, { 0x4AAA, 0x0AAA, 0x0811 });
	IS(0, "two tones in turns", { 0x4AAA, 0x0AAA, 0x0811 }, { 0x4AAA, 0x0AAA, 0x0723 }, { 0x4AAA, 0x0AAA, 0x0811 }, { 0x4AAA, 0x0AAA, 0x0723 });
	/* a real code goes before whatever REG_68 says; its word as the chip gives it, and turned by some bits */
	for (unsigned turn = 0; turn < 23u; turn += 11u) {
		uint32_t w = TONE_Golay(047);
		for (unsigned i = 0; i < turn; i++)
			w = (w << 1 & 0x7FFFFFu) | (w >> 22 & 1u);
		Read_t r[2] = { { (uint16_t)(w >> 12), (uint16_t)(w & 0xFFFu), 0x0811 }, { (uint16_t)(w >> 12), (uint16_t)(w & 0xFFFu), 0x0810 } };
		uint16_t g = scan(r, 2);
		printf("%s DCS 047, turned by %u, with a tone in REG_68\n", g == d047 ? "ok  " : "FAIL", turn);
		bad += g != d047;
	}
	/* each CTCSS tone with the false word, as the chip would count it */
	unsigned missed = 0;
	for (unsigned i = 0; i < TONE_CTCSS_COUNT; i++) {
		uint16_t r68 = (uint16_t)((TONE_Ctcss[i] * 206489u + 50000u) / 100000u);
		Read_t r[2] = { { 0x4AAA, 0x0AAA, r68 }, { 0x4555, 0x0555, r68 } };
		missed += scan(r, 2) != TONE_Ctcss[i];
	}
	printf("%s all CTCSS tones beside the false word, missed: %u\n", missed ? "FAIL" : "ok  ", missed);
	bad += missed != 0;
	/* where it is kept (stock setting 0x2B): 0 both, 1 receive, 2 transmit */
	for (uint8_t k = 0; k < 3u; k++) {
		static const Read_t r[] = { { 0x4AAA, 0x0AAA, 0x0811 }, { 0x4AAA, 0x0AAA, 0x0811 } };
		gStock.raw[0x2B] = k;
		gVfo.tx_tone = 0;
		scan(r, 2);
		bool ok = (gVfo.rx_tone == 1000) == (k != 2u) && (gVfo.tx_tone == 1000) == (k != 1u);
		printf("%s TSCAN SAVE %u: receive %u, transmit %u\n", ok ? "ok  " : "FAIL", k, gVfo.rx_tone, gVfo.tx_tone);
		bad += !ok;
	}
	printf(bad ? "%d FAILED\n" : "all ok\n", bad);
	return bad != 0;
}
