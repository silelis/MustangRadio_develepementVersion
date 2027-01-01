#include "tasksFunctionsLeds.h"

LEDS_BACKLIGHT *pLedDisplay;

void humanMahineBacklightLeds(void *lnothing)
{
	colorSet baclightLedsLocal;
	baclightLedsLocal.primary = { 120, 120, 120 };
	const uint8_t COLOR_DIFFERENCE = 50;
		
	//xSemaphoreTake(handlerMutex_ledDisplay_Backlight, portMAX_DELAY);
	pLedDisplay->MutexTake(portMAX_DELAY);
	pLedDisplay->ledStripSet_backlightLeds(baclightLedsLocal.primary);
	pLedDisplay->ledStripRefresh();
	
	if (baclightLedsLocal.primary.red <= 127)
	{
		baclightLedsLocal.secondary.red = baclightLedsLocal.primary.red + COLOR_DIFFERENCE;
	}
	else
	{
		baclightLedsLocal.secondary.red = baclightLedsLocal.primary.red - COLOR_DIFFERENCE;
	}
	if (baclightLedsLocal.primary.green <= 127)
	{
		baclightLedsLocal.secondary.green = baclightLedsLocal.primary.green + COLOR_DIFFERENCE;
	}
	else
	{
		baclightLedsLocal.secondary.green = baclightLedsLocal.primary.green - COLOR_DIFFERENCE;
	}
	
	if (baclightLedsLocal.primary.blue <= 127)
	{
		baclightLedsLocal.secondary.blue = baclightLedsLocal.primary.blue + COLOR_DIFFERENCE;
	}
	else
	{
		baclightLedsLocal.secondary.blue = baclightLedsLocal.primary.blue - COLOR_DIFFERENCE;
	}
	//xSemaphoreGive(handlerMutex_ledDisplay_Backlight);
	pLedDisplay->MutexGive();
	
	
		
	for (;;)
	{
		vTaskSuspend(NULL);
		//xSemaphoreTake(handlerMutex_ledDisplay_Backlight, portMAX_DELAY);
		pLedDisplay->MutexTake(portMAX_DELAY);
		pLedDisplay->ledStripSet_backlightLeds(baclightLedsLocal.secondary);
		pLedDisplay->ledStripRefresh();
		//xSemaphoreGive(handlerMutex_ledDisplay_Backlight);
		pLedDisplay->MutexGive();
		vTaskDelay(pdMS_TO_TICKS(150));
		
		//xSemaphoreTake(handlerMutex_ledDisplay_Backlight, portMAX_DELAY);
		pLedDisplay->MutexTake(portMAX_DELAY);
		pLedDisplay->ledStripSet_backlightLeds(baclightLedsLocal.primary);
		pLedDisplay->ledStripRefresh();
		//xSemaphoreGive(handlerMutex_ledDisplay_Backlight);
		pLedDisplay->MutexGive();
	}
}

void humanMahineDisplayLeds(void *nothiong)
{
	hmiLeds ledsLocal;
	const uint16_t blinkTime = LED_DISPLAY_BLINK_TIME;
	
	ledsLocal.errorLed.primary = { 128, 0, 0 };
	ledsLocal.errorLed.secondary = { 0, 0, 0 };	
	
	ledsLocal.sourceLed.primary = { 0, 0, 0 };	
	ledsLocal.sourceLed.secondary = { 0, 0, 0 };	
	
	ledsLocal.equaliserLed.primary = { 0, 0, 0 };	
	ledsLocal.equaliserLed.secondary = { 0, 0, 0 };
	
	
	uint8_t ledsPrimarySecondary = 0;
	i2cFrame_transmitQueue tempBuffer;
	TickType_t queueWaitTicks = pdMS_TO_TICKS(LED_DISPLAY_BLINK_TIME);	//diody ciągłe: czekanie na ramkę LED_DISPLAY_REFRESH_TIME; mruganie: krok mrugania

	for (;;)
	{
		//xSemaphoreTake(handlerMutex_ledDisplay_Backlight, portMAX_DELAY);
		if (pLedDisplay->QueueReceiveFormI2cParsingTask(&tempBuffer, queueWaitTicks) == pdTRUE)
		{
			//i2cFrame_hmiLeds* tempHmiLedsFrame;
			//tempHmiLedsFrame = (i2cFrame_hmiLeds*) tempBuffer.pData; 
			//memcpy(&ledsLocal, &tempHmiLedsFrame->ledsData, sizeof(hmiLeds));
			memcpy(&ledsLocal, tempBuffer.pData + sizeof(i2cFrame_commonHeader), sizeof(hmiLeds));
			pLedDisplay->QueueDeleteDataFormI2cParsingTask(tempBuffer);
			ledsPrimarySecondary = 0;	//B6: nowa ramka zaczyna mruganie od koloru primary - inaczej nowy kolor bywa widoczny dopiero po kroku 800 ms
		}
		
		
		
		pLedDisplay->MutexTake(portMAX_DELAY);
			
		if (pLedDisplay->areEqual(&ledsLocal.equaliserLed)&&
			pLedDisplay->areEqual(&ledsLocal.errorLed)&&
			pLedDisplay->areEqual(&ledsLocal.sourceLed))		//if all leds primary == secondary
		{
			pLedDisplay->ledStripSet_sourceLed(ledsLocal.sourceLed.primary);								
			pLedDisplay->ledStripSet_equaliserLed(ledsLocal.equaliserLed.primary);
			pLedDisplay->ledStripSet_errorLed(ledsLocal.errorLed.primary);

			pLedDisplay->ledStripRefresh();

			
			//xSemaphoreGive(handlerMutex_ledDisplay_Backlight);
			pLedDisplay->MutexGive();
			queueWaitTicks = pdMS_TO_TICKS(LED_DISPLAY_REFRESH_TIME);	//diody ciągłe - czekanie na następną ramkę w kolejce, a bez niej ponowienie tych samych kolorów; dawniej vTaskSuspend: ramka włożona między sprawdzeniem kolejki a zawieszeniem nie budziła taska (zgubione wybudzenie - led3 z ReturnInit STM32 czasem nie świecił)
		}
		else
		{
			//if at least one led primary != secondary
			//B6 (nowy kolor spóźniony przy mruganiu): cały krok mrugania (800 ms, jak dotąd) to czekanie na kolejkę - ramka budzi task od
			//razu. Dawniej osobna pętla opóźniająca, a sygnał jej przerwania ginął, gdy przyszedł tuż przed jej startem.
			queueWaitTicks = pdMS_TO_TICKS(LED_DISPLAY_BLINK_TIME * (LED_DISPLAY_BLINK_TIME_MULTIPLIER + 1));
			switch (ledsPrimarySecondary)
			{
			case 0:
				pLedDisplay->ledStripSet_equaliserLed(ledsLocal.equaliserLed.primary);
				pLedDisplay->ledStripSet_errorLed(ledsLocal.errorLed.primary);
				pLedDisplay->ledStripSet_sourceLed(ledsLocal.sourceLed.primary);
				ledsPrimarySecondary = 1; //next time leds flip to secondary color
				break;
			case 1:
				pLedDisplay->ledStripSet_equaliserLed(ledsLocal.equaliserLed.secondary);
				pLedDisplay->ledStripSet_errorLed(ledsLocal.errorLed.secondary);
				pLedDisplay->ledStripSet_sourceLed(ledsLocal.sourceLed.secondary);
				ledsPrimarySecondary = 0; //next time leds flip to primary color
				break;
				
			}
			
			pLedDisplay->ledStripRefresh();
			pLedDisplay->MutexGive();
			
			
			
			//vTaskDelay(pdMS_TO_TICKS(LED_DISPLAY_BLINK_TIME));													//wait 1s till change color
		}
	}
}