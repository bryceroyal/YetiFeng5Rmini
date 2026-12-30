/* Open-UV5R-Mini: the squelch log. See app/sqlog.h. No hardware in here (tests/sqlog_host.c). */
#include "app/sqlog.h"
#if SQ_LOG

static SqLog_t  s_log[SQLOG_N];
static uint16_t s_count;
static uint32_t s_from, s_end;                /* of the newest: when it began and ended, ms */
static uint8_t  s_noise[SQLOG_SPANS];
static uint32_t s_span;

const SqLogFeature_t SQLOG_FEATURE = { sizeof(SqLogFeature_t), SQLOG_FEATURE_REV, s_log, &s_count, SQLOG_N, s_noise, &s_span };

uint32_t SQLOG_Id(int ch, uint32_t freq)
{
	if (ch >= 0)
		return (uint32_t)ch;
	freq = (freq + 125u) / 250u;
	if (freq > 0x3FFFFu)
		freq = 0x3FFFFu;
	return 1020u | freq >> 16 | freq << 16;
}

static uint32_t length(uint32_t ms)
{
	uint32_t t = ms / 100u;

	t = t < 100u ? t : t < 1000u ? 90u + t / 10u : 180u + t / 100u;
	return t < 255u ? t : 255u;
}

void SQLOG_Add(uint32_t id, uint32_t end, uint32_t from, uint32_t now)
{
	uint32_t why = end & 7u, a = (id & 0x3FFu) << 16 | (end & 0x3Fu) << 26, b = end & 0x7FFFFF00u;

	if (why == SQ_NOTHING)
		return;
	if (why == SQ_STOP && (end >> 16 & 127u) >= SQLOG_NOISE) {
		uint32_t span = now / SQLOG_SPAN_MS;
		for (unsigned i = 0; i < SQLOG_SPANS && s_span != span; i++)
			s_noise[++s_span % SQLOG_SPANS] = 0;
		s_span = span;
		if (s_noise[span % SQLOG_SPANS] < 255u)
			s_noise[span % SQLOG_SPANS]++;
		return;
	}
	if ((id & 0x3FFu) >= 1020u)
		b = (end & 0xFF00u) | (id & 0xFFFF0000u);
	if (why == SQ_LEFT || why >= SQ_STOP) {   /* what comes in rows is one record with a count */
		unsigned back = why == SQ_LEFT ? 1u : 8u;
		for (unsigned i = 1; i <= back && i <= s_count; i++) {
			SqLog_t *e = &s_log[(s_count - i) % SQLOG_N];
			if (((e->a ^ a) & 0x1FFF0000u) || ((id & 0x3FFu) >= 1020u && (e->b ^ b) >> 16))
				continue;
			if (why == SQ_LEFT) {
				if (from - s_end >= 5000u)
					break;
				e->b = b | length(now - s_from);
				s_end = now;
			}
			if (e->a >> 29 < 7u)
				e->a += 1u << 29;
			return;
		}
	}
	s_log[s_count % SQLOG_N] = (SqLog_t){ a | (from / 1000u & 0xFFFFu), b | length(now - from) };
	s_from = from;
	s_end = now;
	if (++s_count == 0)
		s_count = 0x8000u;                    /* full, and the same place */
}
#endif
