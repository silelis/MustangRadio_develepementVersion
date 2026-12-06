/*
 * menu_radioMenu_periphery_backlight.cpp
 *
 *  Created on: 15 lis 2026
 *      Author: dbank
 */

#include <SileliS_code/menu_radioMenu_periphery_backlight.h>
#include "SileliS_code/myPrintfTask.h"
#include <SileliS_code/device_ledsController.h>

extern myPrintfTask *pPrintf;
extern ledsController *pHmiLeds;	//obiekt sterowania diodami HMI (ESP32 przez I2C) - tworzony w tasksFunctions.cpp:203

//wersja testowa: tylko log, context (radioMenu*) nieużywany

//wejście do peryferium (wejście do menu peryferiów lub przejście z poprzedniego peryferium): inicjalizacja urządzenia + ReturnInit (klawisze, stepper, LED) - jak w audio
void radioMenuPeripheryBacklight_Init(void *context) {
	pPrintf->feedPrintf("Backlight Init");
	//inicjuj urządzenie

	radioMenuPeripheryBacklight_ReturnInit(context);
}

//ustawienia peryferium bez inicjalizacji urządzenia (klawisze, stepper, LED - stan w ESP32): wołany z Init oraz po restarcie ESP32 (łącze UP - radioMenu::menuFunction_esp32LinkRestored)
void radioMenuPeripheryBacklight_ReturnInit(void *context) {
	(void) context;
	pPrintf->feedPrintf("Backlight ReturnInit");
	//bindowanie klawiatury

	//ustawienie stepper motora

	//wyczyszczenie LED i ustawienie LED
	pHmiLeds->setLedAllCleaned();
	pHmiLeds->setLedEqualiserWithColor(COLOR_RED_GREEN_BLUE);
	if (pHmiLeds->sendDataToI2cTransmitQueueLeds() != pdTRUE) {	//kolejka TX do ESP32 pełna > 700 ms - diody bez zmiany, radio działa dalej
		pPrintf->feedPrintf("Backlight ReturnInit: LED send error (I2C TX queue full)");
	}
}

//wyjście z peryferium (następne peryferium, VOL, długie EQ, timeout)
void radioMenuPeripheryBacklight_DestroyInit(void *context) {
	(void) context;
	pPrintf->feedPrintf("Backlight DestroyInit");

	//destroj urządzenia
}
