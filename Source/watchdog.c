/* KL25Z COP setup and service. */
#include <MKL25Z4.h>
#include "watchdog.h"

#if !defined(DISABLE_WDOG) || (DISABLE_WDOG != 0)
#error Set DISABLE_WDOG=0 in the Keil target so SystemInit leaves COPC unwritten.
#endif

volatile uint32_t adc_heartbeat;
volatile uint32_t setpoint_heartbeat;
static uint8_t reset_was_watchdog;
static uint8_t runtime_owns_cop;

void WDT_Service(void) {
    SIM->SRVCOP = 0x55U;
    SIM->SRVCOP = 0xAAU;
}

void WDT_BootService(void) {
    /* The COP runs from reset, even before its write-once configuration.
       Stop boot code from feeding it once the watchdog thread takes over. */
    if (runtime_owns_cop == 0U) {
        WDT_Service();
    }
}

void WDT_Init(void) {
    if (runtime_owns_cop != 0U) {
        return; /* COPC cannot be configured twice between resets. */
    }

    /* Capture the reset cause before setting up the watchdog. */
    reset_was_watchdog = (RCM->SRS0 & RCM_SRS0_WDOG_MASK) != 0U;
    adc_heartbeat = 0U;
    setpoint_heartbeat = 0U;

    /* COPC accepts only its first write after reset. SystemInit must leave
       it untouched (DISABLE_WDOG=0). The reset default already runs from
       the 1 kHz LPO; lock in its nominal 1024 ms, non-windowed setting. */
    SIM->COPC = SIM_COPC_COPT(3U);
    WDT_Service();
    runtime_owns_cop = 1U;
}

void WDT_AdcHeartbeat(void)      { ++adc_heartbeat; }
void WDT_SetpointHeartbeat(void) { ++setpoint_heartbeat; }

uint8_t WDT_ResetWasWatchdog(void) {
    return reset_was_watchdog;
}
