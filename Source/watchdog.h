#ifndef WATCHDOG_H
#define WATCHDOG_H

#include <stdint.h>

void WDT_Service(void);
void WDT_BootService(void);
void WDT_Init(void);
void WDT_AdcHeartbeat(void);
void WDT_SetpointHeartbeat(void);
uint8_t WDT_ResetWasWatchdog(void);

#endif /* WATCHDOG_H */
