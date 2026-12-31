/* PC test of the remote link's line reader (feed() in app/monitor.c), with the commands behind it stood in for
 * (tests/monitor_host.py builds and runs it, and checks the real reasons' lengths in the source).
 *
 * What it asserts:
 *  - a refused command that gives a reason answers "@err " and the reason, one line, on the cable and over Bluetooth;
 *  - the longest reason the link has ('!font' with nothing it knows, 90 characters) arrives whole;
 *  - a reason longer than the answer's buffer (MON_WHY_MAX characters) is cut there and nothing past it is sent.
 *    Before 2026-12-20 the copy had no limit and the buffer was 64 bytes: '!font' alone wrote 32 bytes past it;
 *  - a command that works answers "@ok", one that nobody knows the list of commands, and a line too long for the
 *    reader is cut and still answered.
 */
#include <stdio.h>
#include <string.h>
#include "app/monitor.h"
#include "app/audiolink.h"
#include "app/remset.h"
#include "app/updater.h"
#include "app/version.h"
#include "bt/bt.h"
#include "driver/bk4819.h"
#include "driver/uart.h"

static int fails;

static void ok(bool cond, const char *what)
{
	printf("%s %s\n", cond ? "ok  " : "FAIL", what);
	if (!cond)
		fails++;
}

/* ------------------------------------------------------------------------------------------- what went out */
static char s_cable[2048], s_air[2048];
static unsigned s_cable_n, s_air_n;

static void take(char *to, unsigned *n, const uint8_t *p, uint32_t len)
{
	for (uint32_t i = 0; i < len && *n < 2047u; i++)
		to[(*n)++] = (char)p[i];
	to[*n] = 0;
}

void UART_Send(const uint8_t *p, uint32_t n) { take(s_cable, &s_cable_n, p, n); }
uint32_t UART_SendStart(const uint8_t *p, uint32_t n) { take(s_cable, &s_cable_n, p, n); return n; }
static bool s_weak;                      /* a waiting send gives up */
int  BT_Send(const uint8_t *p, uint16_t n) { if (s_weak) return -1; take(s_air, &s_air_n, p, n); return 0; }
static int s_link = 9999;                /* what the link takes of one piece; -1: the phone is gone */
int  BT_SendStart(const uint8_t *p, uint16_t n)
{
	int k = s_link < (int)n ? s_link : (int)n;
	if (k > 0)
		take(s_air, &s_air_n, p, (uint32_t)k);
	return k;
}

/* ------------------------------------------------------------------------------------------- the commands */
#define USAGE "font r SLOT OFF, font w SLOT OFF base64, font x SLOT, font use N [sys], font get, font end"
static char s_long[301];                 /* a reason nobody should write: 300 characters */

const char *REMSET_Font(const char *a)
{
	return !strcmp(a, "get") ? 0 : !strcmp(a, "long") ? s_long : !strcmp(a, "short") ? "no" : USAGE;
}
const char *REMSET_Theme(const char *a) { (void)a; return 0; }
const char *REMSET_Boot(const char *a) { (void)a; return "boot r OFF"; }
const char *REMSET_Command(const char *a) { (void)a; return 0; }
bool REMSET_Busy(void) { return false; }
bool UPD_Busy(void) { return false; }
bool UPD_Command(const char *a) { (void)a; return false; }
const char *VERSION_Build(void) { return "test"; }

uint32_t gAppsUptimeMs;
bool     gPicOn;
void APP_MonState(char *out, unsigned max) { (void)max; out[0] = 0; }
void APP_MonRedraw(void) { }
bool APP_MonOpen(const char *name) { (void)name; return false; }
void APP_MonKey(KEY_Code_t k, uint16_t ms) { (void)k; (void)ms; }
static bool s_sound;
static unsigned s_frames, s_made;        /* sound frames ready, and handed out */
void AUDIO_Start(void) { s_sound = true; }
void AUDIO_Stop(void) { s_sound = false; }
bool AUDIO_On(void) { return s_sound; }
unsigned AUDIO_Raw(uint8_t *out)
{
	if (!s_frames)
		return 0;
	s_frames--;
	memset(out, 'a' + (int)(s_made++ % 26u), AUDIO_RAW);
	out[0] = '&';
	out[AUDIO_RAW - 1u] = '\n';
	return AUDIO_RAW;
}
bool AUDIO_Line(char *out) { (void)out; return false; }
void PIC_Start(void) { }
void PIC_Stop(void) { }
void PIC_All(void) { }
bool PIC_Dirty(void) { return false; }
bool PIC_NewColors(void) { return false; }
void PIC_PaletteLine(char *out) { out[0] = 0; }
bool PIC_TileLine(char *out, unsigned max, unsigned *tiles, bool small)
{
	(void)max; (void)tiles; (void)small;
	out[0] = 0;
	return false;
}
uint16_t BK4819_ReadRegister(uint8_t reg) { (void)reg; return 0; }

/* ------------------------------------------------------------------------------------------- the test */
static const char *cable(const char *line)
{
	s_cable_n = 0;
	s_cable[0] = 0;
	MON_Feed((const uint8_t *)line, (int)strlen(line));
	return s_cable;
}

int main(void)
{
	char want[400];

	memset(s_long, 'x', 300);

	ok(!strcmp(cable("!font get\r"), "@ok\r\n"), "a command that works: @ok");
	ok(!strcmp(cable("!font short\r"), "@err no\r\n"), "a refused one: @err and the reason");
	ok(!strcmp(cable("!boot\n"), "@err boot r OFF\r\n"), "the same for !boot");
	snprintf(want, sizeof want, "@err %s\r\n", USAGE);
	ok(!strcmp(cable("!font\r"), want), "'!font' alone: the 90 characters of its commands, whole");
	ok(!strcmp(cable("!font nonsense\r"), want), "and '!font nonsense'");
	ok(strlen(USAGE) <= MON_WHY_MAX_TEST, "the longest reason fits the answer");

	cable("!font long\r");
	snprintf(want, sizeof want, "@err %.*s\r\n", MON_WHY_MAX_TEST, s_long);
	ok(!strcmp(s_cable, want), "a reason of 300 characters: cut at the answer's length");
	ok(s_cable_n == 5u + MON_WHY_MAX_TEST + 2u, "and nothing after it");
	ok(!strcmp(cable("!font get\r"), "@ok\r\n"), "the link goes on after it");

	/* over Bluetooth: the same answer, there and not on the cable */
	s_cable_n = s_air_n = 0;
	s_cable[0] = s_air[0] = 0;
	MON_BtReceive((const uint8_t *)"!font long\r", 11);
	ok(!strcmp(s_air, want) && !s_cable_n, "Bluetooth: the cut reason goes back over Bluetooth");

	ok(!strncmp(cable("!what\r"), "@err ? (", 8), "a command nobody knows: the list");
	{
		char big[400];
		memset(big, 'y', sizeof big);
		memcpy(big, "!font ", 6);
		big[398] = '\r';
		big[399] = 0;
		snprintf(want, sizeof want, "@err %s\r\n", USAGE);
		ok(!strcmp(cable(big), want), "a line of 398 characters: cut by the reader and answered");
	}
	ok(!strcmp(cable("no command\r"), ""), "a line without '!': no answer");

	/* the sound as bytes over Bluetooth (!audio 2): every frame whole and in order, whatever the link takes at a time */
	for (int piece = 1; piece <= 20; piece++) {
		bool good = true;
		s_air_n = 0;
		s_made = 0;
		s_link = 9999;
		MON_BtReceive((const uint8_t *)"!audio 2\r", 9);
		good = s_sound && !strcmp(s_air, "@audio 1\r\n@ok\r\n");
		s_air_n = 0;
		s_frames = 12;
		s_link = piece;
		for (int i = 0; i < 200; i++)
			MON_Pump();
		s_link = 9999;
		MON_BtReceive((const uint8_t *)"!audio 0\r", 9);
		good = good && s_air_n == 12u * AUDIO_RAW + 15u && !strcmp(s_air + 12u * AUDIO_RAW, "@audio 0\r\n@ok\r\n");
		for (unsigned i = 0; good && i < 12u * AUDIO_RAW; i++)
			good = s_air[i] == (i % AUDIO_RAW == 0 ? '&' : i % AUDIO_RAW == AUDIO_RAW - 1u ? '\n' : (char)('a' + i / AUDIO_RAW));
		if (!good || piece == 20) {
			ok(good, "the sound over Bluetooth in pieces of 1 to 20 bytes: nothing lost, doubled or cut");
			break;
		}
	}
	MON_BtReceive((const uint8_t *)"!audio 2\r", 9);
	s_frames = 20;
	s_link = 7;
	MON_Pump();
	s_link = -1;
	MON_Pump();
	ok(!s_sound, "the phone is gone: the sound stops");
	s_link = 9999;
	s_air_n = 0;
	MON_BtReceive((const uint8_t *)"!font get\r", 10);
	ok(!strcmp(s_air, "@ok\r\n"), "and the link answers the next one");

	/* an answer is cut while the sound goes out as lines or bytes */
	for (int gone = 0; gone < 2; gone++) {
		gAppsUptimeMs += 2;
		MON_BtReceive((const uint8_t *)"!audio 2\r", 9);
		gAppsUptimeMs += 2;
		s_weak = true;
		MON_BtReceive((const uint8_t *)"!font get\r", 10);
		s_weak = false;
		s_air_n = 0;
		s_frames = 3;
		s_made = 0;
		s_link = gone ? -1 : 9999;
		for (int i = 0; i < 5; i++)
			MON_Pump();
		if (gone)
			ok(!s_sound, "an answer cut, then the phone is gone: the sound stops");
		else
			ok(s_sound && s_air_n == 2u + 3u * AUDIO_RAW && !strncmp(s_air, "\r\n&", 3), "an answer cut: a line end, then the sound goes on in whole frames");
		s_link = 9999;
		gAppsUptimeMs += 2;
		MON_BtReceive((const uint8_t *)"!audio 0\r", 9);
	}
	s_air_n = 0;
	gAppsUptimeMs += 2;
	MON_BtReceive((const uint8_t *)"!font get\r", 10);
	ok(!strcmp(s_air, "@ok\r\n") || !strcmp(s_air, "\r\n@ok\r\n"), "and the next command is answered");

	printf(fails ? "FAIL: %d\n" : "all ok\n", fails);
	return fails != 0;
}

uint32_t SYSTEM_WallMs(void) { return 0; }
