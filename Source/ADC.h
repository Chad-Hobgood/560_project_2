#ifndef ADC_H
#define ADC_H
#include <stdint.h>
#include <cmsis_os2.h>
#include "config.h"

/* Cannot start a low-priority conversion within the time required
 * for conversion + dequeue req + enqueue response + ISR latency.
 * measured TPM count for this at 0x1DB TPM counts, and add some headroom.
 * This should ensure that the conversion completes and results retrieved
 * BEFORE the HBLED conversion starts.
 */
#define TPM_WINDOW  100 //

/* The RTOS tick is 1 kHz. Limit both queue admission and response waits. */
#define ADC_REQUEST_TIMEOUT_TICKS (20U)

typedef struct {
	uint8_t Channel, MuxSel;
	osMessageQueueId_t ResponseQueue;
	uint32_t RequestId;
} ADC_Request_t;

typedef struct {
	uint8_t Channel, MuxSel;
	uint16_t Sample;
	uint32_t RequestId;
} ADC_Response_t;

extern osMessageQueueId_t ADC_RequestQueue;
extern osMessageQueueId_t ADC_ResponseQueue;
extern volatile uint32_t ADC_RejectedRequestCount;

void Init_ADC(void);
osStatus_t request_conversion(uint8_t channel, uint8_t muxsel, uint16_t *sample);
void ADC_Update_MuxSel(uint32_t);

#endif
