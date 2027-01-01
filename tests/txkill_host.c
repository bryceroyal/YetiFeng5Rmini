/* PC test of BK4819_TxKill (tests/txkill_host.py): an exception after each single step of a bus transfer, writing or
 * reading, and the transmitter must still go off, with no other register spoilt. */
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
#include "board.h"
#include "driver/bk4819.h"
#include "driver/crash.h"
#include "driver/gpio.h"

static uint16_t regs[256];
static bool pin[256], sdata_out, chip_bit;
static uint32_t in;
static unsigned n, steps, stop_at;
static jmp_buf out;
static int bad;

static void step(void)
{
	if (stop_at && ++steps == stop_at)
		longjmp(out, 1);
}
/* the chip: bits at the clock's rise while it is selected; the first says read; a write counts when all 24 are in */
static void set(uint8_t p, bool v)
{
	bool was = pin[p];

	pin[p] = v;
	if (p == PIN_BK4819_SCN && was != v)
		n = 0, in = 0;
	if (p == PIN_BK4819_SCK && v && !was && !pin[PIN_BK4819_SCN]) {
		if (n >= 8u && in >> (n - 8u) & 0x80u)
			chip_bit = regs[in >> (n - 8u) & 0x7Fu] >> (23u - n) & 1u;
		in = in << 1 | (sdata_out && pin[PIN_BK4819_SDATA]);
		if (++n == 24u && !(in & 0x800000u))
			regs[in >> 16] = (uint16_t)in;
	}
	step();
}
void GPIO_SetBit(uint8_t p)               { set(p, true); }
void GPIO_ClearBit(uint8_t p)             { set(p, false); }
void GPIO_Write(uint8_t p, bool on)       { set(p, on); }
bool GPIO_CheckBit(uint8_t p)             { step(); return p == PIN_BK4819_SDATA ? chip_bit : pin[p]; }
void GPIO_SetInput(uint8_t p)             { if (p == PIN_BK4819_SDATA) sdata_out = false; step(); }
void GPIO_SetOutput(uint8_t p)            { if (p == PIN_BK4819_SDATA) sdata_out = true; step(); }
void GPIO_SetPullUp(uint8_t p, bool on)   { (void)p; (void)on; }
void GPIO_ConfigOutput(uint8_t p, bool v) { if (p == PIN_BK4819_SDATA) sdata_out = true; pin[p] = v; }
void GPIO_ConfigInput(uint8_t p, bool v)  { (void)p; (void)v; }
void SYSTEM_DelayUs(uint32_t us)          { (void)us; step(); }

int main(void)
{
	static uint16_t was[256];
	static volatile unsigned at, tried;
	static volatile int kind;

	for (kind = 0; kind < 3; kind++)
		for (at = 1; ; at++) {
			memset(pin, 0, sizeof pin);
			pin[PIN_BK4819_SCN] = sdata_out = true;
			for (unsigned i = 0; i < 128u; i++)
				was[i] = regs[i] = (uint16_t)(0x5A00u + i);
			regs[0x30] = 0xC1FE;
			regs[0x36] = 0x2880;
			steps = 0;
			stop_at = at;
			if (!setjmp(out)) {
				if (kind == 0)
					BK4819_WriteRegister(0x38, 0xFFFF);
				else if (kind == 1)
					BK4819_WriteRegister(0x30, 0xC1FE);
				else if (BK4819_ReadRegister(0x67) != was[0x67])
					bad++, printf("FAIL the model does not read right\n");
				stop_at = 0;
				break;                           /* it ended before that step: all of them were tried */
			}
			stop_at = 0;
			BK4819_TxKill();
			tried++;
			if (regs[0x36] != 0x007F || regs[0x30])
				bad++, printf("FAIL kind %d, step %u: REG_36 %04X REG_30 %04X\n", kind, at, regs[0x36], regs[0x30]);
			for (unsigned i = 0; i < 128u; i++)
				if (i != 0x30u && i != 0x36u && regs[i] != was[i] && !(kind == 0 && i == 0x38u && regs[i] == 0xFFFFu))
					bad++, printf("FAIL kind %d, step %u: REG_%02X is %04X\n", kind, at, i, regs[i]);
		}
	/* what the next start shows: the first exception, not one that came in its handler */
	CRASH_Init();
	if (CRASH_Text())
		bad++, printf("FAIL after a power cut: %s\n", CRASH_Text());
	regs[0x30] = 0xC1FE;
	CRASH_Note(1, 0x01E0ABCD, 0);
	CRASH_Note(2, 0x01E01111, 0);
	if (regs[0x30])
		bad++, printf("FAIL CRASH_Note leaves it sending\n");
	CRASH_Init();
	if (!CRASH_Text() || !strstr(CRASH_Text(), "1 01E0ABCD"))
		bad++, printf("FAIL the next start shows %s\n", CRASH_Text() ? CRASH_Text() : "nothing");
	printf(bad ? "FAILED\n" : "txkill_host: all %u steps passed\n", tried);
	return bad != 0;
}
