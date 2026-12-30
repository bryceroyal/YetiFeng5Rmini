/* Memory scan: channels on one frequency (with other tones, or in other zones). A look hears the frequency, not the
 * channel, so the first of them is looked at in every pass, and the others, its twins, while something was heard there in
 * the last passes. Without that they still get a look now and then: AUTO keeps the usual level for each channel.
 * No hardware in here (tests/scantwin_host.c). */
#ifndef RADIO_SCANTWIN_H
#define RADIO_SCANTWIN_H

#include <stdbool.h>
#include <stdint.h>
#include "radio/radio.h"
#include "store/channels.h"

#define SCANTWIN_PASSES 8u              /* so many passes with all of them after a signal, and one in so many without */

void SCANTWIN_Start(void);                              /* a new list; uses gStoreSec up to the last SCANTWIN_Add */
void SCANTWIN_Add(unsigned n, const Channel_t *ch);     /* each channel of the list once */
void SCANTWIN_Pass(void);                               /* a pass begins */
bool SCANTWIN_Changed(void);                            /* channels were written since the list was made: make a new one */
bool SCANTWIN_Quiet(unsigned n, const Vfo_t *v);        /* no look needed: nothing heard on this one, tuned to v */
void SCANTWIN_Heard(unsigned n, const Vfo_t *v);        /* a look found something, or there was no look */

#endif
