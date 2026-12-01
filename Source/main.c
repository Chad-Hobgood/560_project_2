/*----------------------------------------------------------------------------
 *----------------------------------------------------------------------------*/
#include <MKL25Z4.h>
#include <stdio.h>
#include "math.h"
#include <cmsis_os2.h>

#include "GPIO_defs.h"
#include "threads.h"

#include "LCD.h"
#include "LCD_driver.h"
#include "font.h"

#include "LEDs.h"
#include "timers.h"
#include "sound.h"
#include "delay.h"
#include "profile.h"
#include "control.h"
#include "fault.h"

#include "I2C.h"
#include "MMA8451.h"
#include "watchdog.h"

volatile CTL_MODE_E control_mode=DEF_CONTROL_MODE;

#define FAIL_FLASH_LEN (70)

// Flash red LED with error code)
void Fail_Flash(int n) {
	int i;
	
	while (1) {
			i = n;
			do {
				WDT_BootService();
				Control_RGB_LEDs(1, 0, 0);
				Delay(FAIL_FLASH_LEN);
				Control_RGB_LEDs(0, 0, 0);
				Delay(FAIL_FLASH_LEN*2);
			} while (--i > 0);
			WDT_BootService();
			Delay(FAIL_FLASH_LEN*10);
	}
}






/*----------------------------------------------------------------------------
  MAIN function
 *----------------------------------------------------------------------------*/
int main (void) {
	Init_Debug_Signals();
	
	
	Init_RGB_LEDs();
	/* The reset-default COP is already running; service it during boot. */
	WDT_BootService();
	/* LCD_Init creates ADC message queues through LCD_TS_Init. */
	if (osKernelInitialize() != osOK)
		Fail_Flash(3);
	
	Control_RGB_LEDs(0,0,1);	
	
	
	LCD_Init();
	WDT_BootService();
	
	if (!LCD_Text_Init(1)) {
		/* Font bitmaps not found in memory.
		1. Ensure downloading this project doesn't erase all of flash memory. 
			Go to Target Options->Debug->(debugger) Settings->Flash Download ... Select "Erase Sectors"
			Save project and close.
		2. Open Overlay project, build it and program it into MCU. Close Overlay project.
	  3. Reopen this project, build and download.
		*/
		Fail_Flash(1);
	}
	WDT_BootService();
	
	LCD_Erase();
	WDT_BootService();
	
	LCD_Text_PrintStr_RC(0,0, "Test Code");
	
	LCD_Text_PrintStr_RC(2,0, "Accel...");
	

	i2c_init();											// init I2C peripheral
	WDT_BootService();
	
	if (!init_mma()) {							// init accelerometer
		Fail_Flash(2);			// accel initialization failed
	}
	WDT_BootService();
	LCD_Text_PrintStr_RC(2,9, "Done");
	
	Delay(250);
	WDT_BootService();
	
	LCD_Erase();
	WDT_BootService();
	

	Init_Buck_HBLED();
	
	Fault_Init();
	
	Create_OS_Objects();
	/* Lock in the COP setting after startup; the watchdog thread takes over. */
	WDT_Init();
	
	osKernelStart();	
	
}
