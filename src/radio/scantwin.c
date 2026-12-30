#include "radio/scantwin.h"
#include "radio/autosq.h"

#define BUSY_N 8u                         /* frequencies with something there; one more, and all channels are looked at */
#define SLOTS  (sizeof gStoreSec / 2u)
typedef uint16_t __attribute__((may_alias)) Slot_t;

static uint8_t  s_group[CHANNEL_COUNT / 8u + 1u];    /* not alone on its frequency */
static uint8_t  s_twin[CHANNEL_COUNT / 8u + 1u];     /* and not the first */
static uint32_t s_busy[BUSY_N];
static uint8_t  s_left[BUSY_N];           /* passes; 0: free */
static uint8_t  s_all;                    /* passes with every channel */
static uint8_t  s_turn, s_changes;

static bool bit(const uint8_t *map, unsigned n) { return map[n >> 3] >> (n & 7u) & 1u; }

/* what makes two channels the same for a look */
static uint32_t key(uint32_t freq, bool narrow, uint8_t squelch)
{
	return freq | (uint32_t)narrow << 27 | (uint32_t)squelch << 28;
}

void SCANTWIN_Start(void)
{
	Slot_t *t = (Slot_t *)(void *)gStoreSec;

	if (gStoreSecFlush)
		(void)gStoreSecFlush();
	for (unsigned i = 0; i < SLOTS; i++)
		t[i] = 0;
	for (unsigned i = 0; i < sizeof s_twin; i++)
		s_group[i] = s_twin[i] = 0;
	for (unsigned i = 0; i < BUSY_N; i++)
		s_left[i] = 0;
	s_all = 2;                            /* the first pass, to a channel before the start: each one's own level */
	s_changes = gStoreChanges;
}

void SCANTWIN_Add(unsigned n, const Channel_t *ch)
{
	Slot_t *t = (Slot_t *)(void *)gStoreSec;
	Channel_t c;

	/* its own squelch level, as the VFO's can change; not squelch 0 (no looks), a set modulation or a mode app's */
	if (!ch->has_ext || !ch->squelch || ch->squelch > SQUELCH_AUTO || ch->mod != MOD_AUTO || ch->mode)
		return;
	for (uint32_t i = ch->rx * 0x9E3779B1u >> 21;; i++) {
		Slot_t *s = &t[i % SLOTS];
		if (!*s) {
			*s = (Slot_t)(n + 1u);
			return;
		}
		unsigned first = *s - 1u;
		if (CHANNEL_Load((uint16_t)first, &c) && c.rx == ch->rx && c.narrow == ch->narrow && c.squelch == ch->squelch) {
			s_group[first >> 3] |= (uint8_t)(1u << (first & 7u));
			s_group[n >> 3] |= (uint8_t)(1u << (n & 7u));
			s_twin[n >> 3] |= (uint8_t)(1u << (n & 7u));
			return;
		}
	}
}

bool SCANTWIN_Changed(void) { return s_changes != gStoreChanges; }

void SCANTWIN_Pass(void)
{
	s_turn++;
	if (s_all)
		s_all--;
	for (unsigned i = 0; i < BUSY_N; i++)
		if (s_left[i])
			s_left[i]--;
}

bool SCANTWIN_Quiet(unsigned n, const Vfo_t *v)
{
	if (s_all || !bit(s_twin, n) || !((n + s_turn) % SCANTWIN_PASSES))
		return false;
	uint32_t k = key(v->freq, v->narrow, v->squelch);
	for (unsigned i = 0; i < BUSY_N; i++)
		if (s_left[i] && s_busy[i] == k)
			return false;
	return true;
}

void SCANTWIN_Heard(unsigned n, const Vfo_t *v)
{
	uint32_t k = key(v->freq, v->narrow, v->squelch);
	unsigned at = BUSY_N;

	if (!bit(s_group, n))
		return;
	for (unsigned i = 0; i < BUSY_N; i++)
		if (!s_left[i])
			at = i;
		else if (s_busy[i] == k) {
			at = i;
			break;
		}
	if (at == BUSY_N) {
		s_all = SCANTWIN_PASSES + 1u;
		return;
	}
	s_busy[at] = k;
	s_left[at] = SCANTWIN_PASSES + 1u;    /* the pass under way, and 8 more */
}

_Static_assert(FREQ_MAX < 1u << 27 && SQUELCH_AUTO < 16u && SLOTS == 1u << 11 && CHANNEL_COUNT < SLOTS, "the key, and a place always free");
