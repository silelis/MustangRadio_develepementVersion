/*
 * menu_radioMenu_periphery_leftRight.cpp
 *
 *  Created on: 15 lis 2026
 *      Author: dbank
 */

#include <SileliS_code/menu_radioMenu_periphery_leftRight.h>
#include "myPrintfTask/myPrintfTask.h"
#include <SileliS_code/device_ledsController.h>
#include <SileliS_code/menu_radioMenu.h>	//radioMenu (context) - bindowanie klawiszy w ReturnInit
#include <SileliS_code/comunication_esp32i2cComunicationDriver.h>	//parserFunction::led3RefreshToRadioMenu() - led3 wg stanu po ReturnInit

extern myPrintfTask *pPrintf;
extern ledsController *pHmiLeds;	//obiekt sterowania diodami HMI (ESP32 przez I2C) - tworzony w tasksFunctions.cpp:203

//wersja testowa: tylko log, context (radioMenu*) nieużywany

//wejście do peryferium (wejście do menu peryferiów lub przejście z poprzedniego peryferium): inicjalizacja urządzenia + ReturnInit (klawisze, stepper, LED) - jak w audio
void radioMenuPeripheryLeftRight_Init(void *context) {
	pPrintf->feedPrintf("Left<->Right Init");
	//inicjuj urządzenie

	radioMenuPeripheryLeftRight_ReturnInit(context);
}

//ustawienia peryferium bez inicjalizacji urządzenia (klawisze, stepper, LED - stan w ESP32): wołany z Init oraz po restarcie ESP32 (łącze UP - radioMenu::menuFunction_esp32LinkRestored)
void radioMenuPeripheryLeftRight_ReturnInit(void *context) {
	radioMenu *menu = (radioMenu*) context;	//context: radioMenu* (myList::execCurrent*)
	assert(menu);
	pPrintf->feedPrintf("Left<->Right ReturnInit");
	//bindowanie klawiatury
	menu->appendButtonArrayWithFunctionPointer( { LED3REFRESH_VIRTUAL_KEYBOARD },	//led3 - funkcja TEGO urządzenia; klawisz wkłada parserFunction::led3RefreshToRadioMenu(), odpina czyszczenie przy zmianie urządzenia
			std::bind(radioMenuPeripheryLeftRight_Led3Refresh, context));

	//ustawienie stepper motora

	//wyczyszczenie LED i ustawienie LED
	pHmiLeds->setLedAllCleaned();
	pHmiLeds->setLed(ledsController::equaliserLed, COLOR_GREEN_BLUE, COLOR_WHITE);
	if (pHmiLeds->sendDataToI2cTransmitQueueLeds() != pdTRUE) {	//kolejka TX do ESP32 pełna > 700 ms - diody bez zmiany, radio działa dalej
		pPrintf->feedPrintf("Left<->Right ReturnInit: LED send error (I2C TX queue full)");
	}
	parserFunction::led3RefreshToRadioMenu(radioDeviceEnumToName::getDeviceEnumAndName(radioDeviceEnumToName::RADIO_DEVICE_LEFT_RIGHT));	//led3 wg bieżącego stanu: klawisz wirtualny LED3REFRESH_VIRTUAL_KEYBOARD - task menu wykona funkcję led3 BIEŻĄCEGO urządzenia po zakończeniu ReturnInit
}

//wyjście z peryferium (następne peryferium, VOL, długie EQ, timeout)
void radioMenuPeripheryLeftRight_DestroyInit(void *context) {
	(void) context;
	pPrintf->feedPrintf("Left<->Right DestroyInit");

	//destroj urządzenia
}

/********************************************************************
 * @brief  Dioda statusu (led3, errorLed) urządzenia LeftRight:
 * 			peryferium - led3 ustawia ReturnInit peryferium; zmiana stanu źródła audio w tle nie zmienia diody
 *
 * KOLOR LED3 USTAWIA TYLKO TA FUNKCJA, GDY TO URZĄDZENIE JEST AKTYWNE W MENU!
 * 1. Task / parser zapisuje stan SWOJEGO urządzenia (bez koloru).
 * 2. Woła led3RefreshToRadioMenu(swój enum) - enum inny niż aktywne
 *    menu: koniec, diody bez zmian.
 * 3. Task menu odbiera klawisz i wykonuje funkcję led3 podpiętą przez
 *    AKTYWNE urządzenie: stan -> kolor -> wysłanie diod.
 *
 * PO CO: funkcja klawisza wirtualnego LED3REFRESH_VIRTUAL_KEYBOARD
 * TEGO urządzenia. Każde urządzenie audio i peryferium ma własną
 * funkcję led3 - przelicza kolor diody ze stanu urządzenia i wysyła
 * diodę do ESP32 (przy każdym wywołaniu). Wiązana w
 * radioMenuPeripheryLeftRight_ReturnInit(), odpinana przy zmianie urządzenia
 * (radioMenu -> buildExecutableButtonsArrayEmpty()).
 *
 * KTO AKTYWUJE: parserFunction::led3RefreshToRadioMenu()
 * (comunication_esp32i2cComunicationDriver.cpp) wkłada klawisz
 * LED3REFRESH_VIRTUAL_KEYBOARD do kolejki menu; woła ją wykrywający
 * zmianę stanu, od którego zależy led3 - tu: wykrywający zmianę stanu bieżącego źródła audio (BT, nośnik, antena) - w peryferium funkcja diody nie zmienia.
 * Klawisz wkłada też (przez tę samą funkcję) ReturnInit TEGO
 * urządzenia - led3 od razu wg bieżącego stanu.
 * Task menu (manageRadioButtonsAndMenu -> executeButtonFunction)
 * wykonuje funkcję led3 BIEŻĄCEGO urządzenia.
 *
 * @param  [context] [void*] radioMenu* (z ReturnInit; nieużywany)
 *
 * @return NONE
 *
 * @note   Na razie nic nie wykonuje - w ciele wzór ustawienia led3.
 * @warning Kontekst: task menu (jedyny użytkownik ledsController) -
 * 			nie wołać z innego tasku.
 *******************************************************************/
void radioMenuPeripheryLeftRight_Led3Refresh(void *context) {
	(void) context;
	//wzór ustawienia led3 - na razie nic nie wykonuje:
	//pHmiLeds->setLed(ledsController::errorLed, COLOR_BLACK, COLOR_BLACK);	//kolory ze stanu urządzenia (primary, secondary; ten sam = świeci ciągle)
	//if (pHmiLeds->sendDataToI2cTransmitQueueLeds() != pdTRUE) {	//kolejka TX do ESP32 pełna > 700 ms - diody bez zmiany
	//	pPrintf->feedPrintf("LeftRight Led3Refresh: LED send error (I2C TX queue full)");
	//}
}
