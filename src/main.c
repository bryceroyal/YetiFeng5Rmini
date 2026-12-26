/* Open-UV5R-Mini: bare-metal entry (the fully open build). */
#include "app/app.h"
#include "app/rf.h"
#include "app/taskman.h"
#include "driver/system.h"

int main(void)
{
	uint32_t last, now, t0, w0, busy = 0, waited = 0, from;

	TASKS_PaintStack();
	SYSTEM_TimeInit();
	APP_Init();
	last = SYSTEM_Ms();
	from = SYSTEM_Raw();
	for (;;) {
		t0 = SYSTEM_Raw();
		w0 = gSystemWaited;
		APP_Tick();
		{       /* the waits for the chips to settle are not work (driver/system.h, gSystemWaited) */
			uint32_t d = SYSTEM_Raw() - t0, w = gSystemWaited - w0;
			if (w > d)
				w = d;
			busy += d - w;
			waited += w;
		}
		if (SYSTEM_Raw() - from >= SYSTEM_TicksPerSec()) {   /* once a second: how busy that was */
			uint32_t per = (SYSTEM_Raw() - from) / 100u + 1u;
			gCpuLoad = (uint8_t)(busy / per > 100u ? 100u : busy / per);
			gCpuWait = (uint8_t)(waited / per > 100u ? 100u : waited / per);
			from = SYSTEM_Raw();
			busy = waited = 0;
		}
		/* An APP_RF real-time session keeps the 2 ms loop, whatever the sleep state says. */
		SYSTEM_WaitUntil(last + (RF_SessionActive() || gSystemRest != 1u ? APP_TICK_MIN_MS : SYSTEM_REST_MS));
		now = SYSTEM_Ms();               /* the next tick is told how long this one really was */
		gAppTickMs = (uint16_t)(now - last > 250u ? 250u : now - last);
		last = now;
	}
}
