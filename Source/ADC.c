#include <MKL25Z4.h>
#include <stdio.h>
#include <stdint.h>
#include <cmsis_os2.h>
#include "GPIO_defs.h"
#include "debug.h"

#include "config.h"
#include "control.h"
#include "LCD_driver.h"
#include "timers.h"
#include "delay.h"
#include "LEDs.h"
#include "UI.h"
#include "FX.h"
#include "ADC.h"
#include "watchdog.h"

osMessageQueueId_t  ADC_RequestQueue;
osMessageQueueId_t  ADC_ResponseQueue;
volatile uint32_t ADC_RejectedRequestCount;

uint16_t g_HBLED_sample=0;
uint8_t g_running=1;           // run ADC Server while true

void ADC_Update_MuxSel(uint32_t m) {
	if (m)
		ADC0->CFG2 |= ADC_CFG2_MUXSEL_MASK;
	else
		ADC0->CFG2 &= ~ADC_CFG2_MUXSEL_MASK;
}

#if USE_ADC_INTERRUPT
#if USE_ADC_SERVER        // moved to ADC.c to keep everything together.
//this is a checker function to see if the value is ok
static uint8_t ADC_RequestIsValid(const ADC_Request_t *req) {
	//if the queue is empty or the response queue isnt the same as the request queue its a fault
	if ((ADC_ResponseQueue == NULL) || (req->ResponseQueue != ADC_ResponseQueue)) {
		return 0U;
	}
	//otherwise we have a lot of binary checks
	return ((req->Channel == LCD_TS_YD_ADC_CHAN) &&
			(req->MuxSel == LCD_TS_YD_ADC_MUXSEL)) ||
		   ((req->Channel == LCD_TS_XR_ADC_CHAN) &&
			(req->MuxSel == LCD_TS_XR_ADC_MUXSEL));
}

/***************************************
 * ADC0_IRQHandler:
 ****************************************/
void ADC0_IRQHandler() {
	volatile static uint8_t modeHBLED=1;
	static ADC_Request_t req;
	static ADC_Response_t res;
	static volatile osStatus_t qstat = osOK;
	volatile static uint16_t t1,t2;
	int diff=0;
	DEBUG_START(DBG_ADC_ISR_POS);

	if (modeHBLED) {
		Control_HBLED();
		WDT_AdcHeartbeat();
		t1=TPM0->CNT;
		t2=TPM0->CNT;
		diff=PWM_PERIOD-(int)t2;
		if (t2 < t1) diff+=PWM_PERIOD;   // if cnt down, add a full PWM_PERIOD to counts left.
		if (diff > TPM_WINDOW) {
			qstat=osMessageQueueGet(ADC_RequestQueue,&req,NULL,0);
			if ((qstat == osOK) && ADC_RequestIsValid(&req)) {
				// Configure the low-priority conversion
				modeHBLED=0;
				ADC_Update_MuxSel(req.MuxSel);
				ADC0->SC2&=~ADC_SC2_ADTRG_MASK;     // select software trigger
				ADC0->SC1[0] = ADC_SC1_AIEN(1)|ADC_SC1_ADCH(req.Channel & ADC_SC1_ADCH_MASK);
//				DEBUG_START(DBG_LOPRI_ADC_POS);
			} else if (qstat == osOK) {
				/* Discard injected or corrupt requests without changing the ADC. */
				++ADC_RejectedRequestCount;
			}
		}
	} else {													// Else we must be here for a low-prio conversion.
		res.Sample=ADC0->R[0];        // first read the value in case we trigger right away.
		modeHBLED=1;
		ADC_Update_MuxSel(ADC_SENSE_MUXSEL);
#if USE_SYNC_NO_FREQ_DIV
		// Re-enable TPMO overflow to trigger conversion 
		ADC0->SC2|=ADC_SC2_ADTRG(1);  // select hardware trigger
		ADC0->SC1[0] = ADC_SC1_AIEN(1)|ADC_SC1_ADCH(ADC_SENSE_CHANNEL);
#else
		// Let TPM IRQ handler start ADC conversion with software
#endif
		res.Channel=req.Channel;
		res.MuxSel = req.MuxSel;
		res.RequestId = req.RequestId;
		qstat=osMessageQueuePut(req.ResponseQueue,&res,NULL,0);
//		DEBUG_STOP(DBG_LOPRI_ADC_POS);
	}
	DEBUG_STOP(DBG_ADC_ISR_POS);
}
#else // don't use ADC server
void ADC0_IRQHandler() {
	FPTB->PSOR = MASK(DBG_ADC_ISR_POS);
	Control_HBLED();
	FPTB->PCOR = MASK(DBG_ADC_ISR_POS);
}
#endif // don't use ADC server
#endif // USE_ADC_INTERRUPT

#if USE_ADC_SERVER
/***************************************
 * request_conversion:
 *
 * Request a low-priority conversion.
 *
* mostly just abstracts the conversion
 * request process into the ADC server code.
 * 
 ****************************************/
osStatus_t request_conversion(uint8_t channel, uint8_t muxsel, uint16_t *sample) {
	static uint32_t next_request_id;
	ADC_Request_t req;
	ADC_Response_t res;
	osStatus_t status;
	uint32_t start_tick;
	uint32_t elapsed;

	if (sample == NULL) {
		return osErrorParameter;
	}

	DEBUG_START(DBG_LOPRI_ADC_POS);

	/* A timed-out conversion may have left a late response in the queue. */
	do {
		status = osMessageQueueGet(ADC_ResponseQueue, &res, NULL, 0U);
	} while (status == osOK);
	if (status != osErrorResource) {
		goto done;
	}

	req.Channel = channel;
	req.MuxSel = muxsel;
	req.ResponseQueue = ADC_ResponseQueue;
	req.RequestId = ++next_request_id;
	status = osMessageQueuePut(ADC_RequestQueue, &req, 0U,
								ADC_REQUEST_TIMEOUT_TICKS);
	if (status != osOK) {
		goto done;
	}

	start_tick = osKernelGetTickCount();
	for (;;) {
		elapsed = osKernelGetTickCount() - start_tick;
		if (elapsed >= ADC_REQUEST_TIMEOUT_TICKS) {
			status = osErrorTimeout;
			break;
		}

		status = osMessageQueueGet(ADC_ResponseQueue, &res, NULL,
								ADC_REQUEST_TIMEOUT_TICKS - elapsed);
		if (status != osOK) {
			break;
		}
		if ((res.RequestId == req.RequestId) &&
			(res.Channel == channel) && (res.MuxSel == muxsel)) {
			*sample = res.Sample;
			break;
		}
		/* Ignore a response that arrived after an earlier request timed out. */
	}

done:
	DEBUG_STOP(DBG_LOPRI_ADC_POS);
	return status;
}

void Init_ADC(void) {

	ADC_RequestQueue=osMessageQueueNew(4,sizeof(ADC_Request_t),NULL);
	ADC_ResponseQueue=osMessageQueueNew(4,sizeof(ADC_Response_t),NULL);

	// Configure ADC to read Ch 8 (FPTB 0)
	SIM->SCGC6 |= SIM_SCGC6_ADC0_MASK; 
	ADC0->CFG1 = 0x0D; // 0000 1101
	// 0 Normal power
	// 00 ADIV clock divide ratio 1
	// 0  ADLSMP short sample time
	// 11 MODE 16 bit 
	// 01 ADICLK Bus clock/2

	ADC0->CFG2 = 4; // 0000 0100 
	// 0 MUXSEL ADxxa channels selected
	// 0 ADACKEN Don't use asynch clock output
	// 1 ADHSC Use high-speed configuration
	// 00 ADLSTS (not used)

	ADC0->SC2 = ADC_SC2_REFSEL(0);

	// Configure NVIC for ADC interrupt
	NVIC_SetPriority(ADC0_IRQn, 2); 
	NVIC_ClearPendingIRQ(ADC0_IRQn); 
	NVIC_EnableIRQ(ADC0_IRQn);	

	SIM->SCGC6 |= SIM_SCGC6_TPM0_MASK; // Delete?
		
	ADC_Update_MuxSel(ADC_SENSE_MUXSEL);
	ADC0->SC1[0] = ADC_SC1_AIEN(1)|ADC_SC1_ADCH(ADC_SENSE_CHANNEL & ADC_SC1_ADCH_MASK);
	// AIEN: ADC Interrupt Enable
}
#else
void Init_ADC(void) {
	SIM->SCGC6 |= SIM_SCGC6_ADC0_MASK; 
	ADC0->CFG1 = 0x9C; // 16 bit
	ADC0->SC2 = 0;
}
#endif
