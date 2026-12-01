#include <MKL25Z4.h>
#include "watchdog.h"

void Delay (uint32_t dly) {
  volatile uint32_t t;

	WDT_BootService();
	for (t=dly*10000; t>0; t--) {
		/* Feed the reset-default COP during long startup waits only. */
		if ((t & 0xFFFFU) == 0U)
			WDT_BootService();
	}
}

void ShortDelay (uint32_t dly) {
  volatile uint32_t t;

	for (t=dly; t>0; t--)
		;
}

// *******************************ARM University Program Copyright © ARM Ltd 2013*************************************   
