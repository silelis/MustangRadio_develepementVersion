/*
 * menu_radioMenu_periphery_tipCalibrationLeftRight.cpp
 *
 *  Created on: 17 lis 2026
 *      Author: dbank
 */

#include <SileliS_code/menu_radioMenu_periphery_tipCalibrationLeftRight.h>
#include "myPrintfTask/myPrintfTask.h"
#include <SileliS_code/device_ledsController.h>
#include <SileliS_code/menu_radioMenu.h>	//radioMenu (context) - bindowanie klawiszy w ReturnInit
#include <SileliS_code/comunication_esp32i2cComunicationDriver.h>	//parserFunction::led3RefreshToRadioMenu() - led3 wg stanu po ReturnInit

extern myPrintfTask *pPrintf;
extern ledsController *pHmiLeds;	//obiekt sterowania diodami HMI (ESP32 przez I2C) - tworzony w tasksFunctions.cpp

//wersja testowa: tylko log, context (radioMenu*) nieużywany

//UWAGA: nie wiadomo jeszcze, czy zostaną klawisze TUNE_LEFT_TIP_BOARDER / TUNE_RIGHT_TIP_BOARDER
//(długie BUT1+BUT3 / BUT3+BUT5, menu_bindKeyboardToFunction_buttonDefinitions.h:42,47; ExecutableButtonsArray[24],[25]) -
//możliwe, że granice wskazówki będą ustawiane tylko z submenu Tip calibration Left / Right, a te klawisze zostaną usunięte

//tu wspólna część kalibracji jako funkcje static

//wejście do peryferium: kalibracja LEWEJ granicy wskazówki: inicjalizacja urządzenia + ReturnInit (klawisze, stepper, LED) - jak w audio
void radioMenuPeripheryTipCalibrationLeft_Init(void *context) {
	pPrintf->feedPrintf("Tip calibration Left Init");
	//UWAGA: możliwa rezygnacja z TUNE_LEFT_TIP_BOARDER / TUNE_RIGHT_TIP_BOARDER - opis na początku pliku

	//inicjuj urządzenie

	radioMenuPeripheryTipCalibrationLeft_ReturnInit(context);
}

//ustawienia peryferium bez inicjalizacji urządzenia (klawisze, stepper, LED - stan w ESP32): wołany z Init oraz po restarcie ESP32 (łącze UP - radioMenu::menuFunction_esp32LinkRestored)
void radioMenuPeripheryTipCalibrationLeft_ReturnInit(void *context) {
	radioMenu *menu = (radioMenu*) context;	//context: radioMenu* (myList::execCurrent*)
	assert(menu);
	pPrintf->feedPrintf("Tip calibration Left ReturnInit");
	//bindowanie klawiatury
	menu->appendButtonArrayWithFunctionPointer( { LED3REFRESH_VIRTUAL_KEYBOARD },	//led3 - funkcja TEGO urządzenia; klawisz wkłada parserFunction::led3RefreshToRadioMenu(), odpina czyszczenie przy zmianie urządzenia
			std::bind(radioMenuPeripheryTipCalibrationLeft_Led3Refresh, context));

	//ustawienie stepper motora (dojazd do LEWEJ strony)

	//wyczyszczenie LED i ustawienie LED
	pHmiLeds->setLedAllCleaned();
	pHmiLeds->setLed(ledsController::equaliserLed, COLOR_WHITE, COLOR_RED);	//WHITE_R
	if (pHmiLeds->sendDataToI2cTransmitQueueLeds() != pdTRUE) {	//kolejka TX do ESP32 pełna > 700 ms - diody bez zmiany, radio działa dalej
		pPrintf->feedPrintf("Tip calibration Left ReturnInit: LED send error (I2C TX queue full)");
	}
	parserFunction::led3RefreshToRadioMenu(radioDeviceEnumToName::getDeviceEnumAndName(radioDeviceEnumToName::RADIO_DEVICE_TIP_CAL_LEFT));	//led3 wg bieżącego stanu: klawisz wirtualny LED3REFRESH_VIRTUAL_KEYBOARD - task menu wykona funkcję led3 BIEŻĄCEGO urządzenia po zakończeniu ReturnInit
}

//wyjście z peryferium (następne peryferium, VOL, długie EQ, timeout)
void radioMenuPeripheryTipCalibrationLeft_DestroyInit(void *context) {
	(void) context;
	pPrintf->feedPrintf("Tip calibration Left DestroyInit");

	//destroj urządzenia
}

//wejście do peryferium: kalibracja PRAWEJ granicy wskazówki: inicjalizacja urządzenia + ReturnInit (klawisze, stepper, LED) - jak w audio
void radioMenuPeripheryTipCalibrationRight_Init(void *context) {
	pPrintf->feedPrintf("Tip calibration Right Init");
	//UWAGA: możliwa rezygnacja z TUNE_LEFT_TIP_BOARDER / TUNE_RIGHT_TIP_BOARDER - opis na początku pliku

	//inicjuj urządzenie

	radioMenuPeripheryTipCalibrationRight_ReturnInit(context);
}

//ustawienia peryferium bez inicjalizacji urządzenia (klawisze, stepper, LED - stan w ESP32): wołany z Init oraz po restarcie ESP32 (łącze UP - radioMenu::menuFunction_esp32LinkRestored)
void radioMenuPeripheryTipCalibrationRight_ReturnInit(void *context) {
	radioMenu *menu = (radioMenu*) context;	//context: radioMenu* (myList::execCurrent*)
	assert(menu);
	pPrintf->feedPrintf("Tip calibration Right ReturnInit");
	//bindowanie klawiatury
	menu->appendButtonArrayWithFunctionPointer( { LED3REFRESH_VIRTUAL_KEYBOARD },	//led3 - funkcja TEGO urządzenia; klawisz wkłada parserFunction::led3RefreshToRadioMenu(), odpina czyszczenie przy zmianie urządzenia
			std::bind(radioMenuPeripheryTipCalibrationRight_Led3Refresh, context));

	//ustawienie stepper motora (dojazd do PRAWEJ strony)

	//wyczyszczenie LED i ustawienie LED
	pHmiLeds->setLedAllCleaned();
	pHmiLeds->setLed(ledsController::equaliserLed, COLOR_WHITE, COLOR_BLUE);	//WHITE_B
	if (pHmiLeds->sendDataToI2cTransmitQueueLeds() != pdTRUE) {	//kolejka TX do ESP32 pełna > 700 ms - diody bez zmiany, radio działa dalej
		pPrintf->feedPrintf("Tip calibration Right ReturnInit: LED send error (I2C TX queue full)");
	}
	parserFunction::led3RefreshToRadioMenu(radioDeviceEnumToName::getDeviceEnumAndName(radioDeviceEnumToName::RADIO_DEVICE_TIP_CAL_RIGHT));	//led3 wg bieżącego stanu: klawisz wirtualny LED3REFRESH_VIRTUAL_KEYBOARD - task menu wykona funkcję led3 BIEŻĄCEGO urządzenia po zakończeniu ReturnInit
}

//wyjście z peryferium (następne peryferium, VOL, długie EQ, timeout)
void radioMenuPeripheryTipCalibrationRight_DestroyInit(void *context) {
	(void) context;
	pPrintf->feedPrintf("Tip calibration Right DestroyInit");

	//destroj urządzenia
}

/********************************************************************
 * @brief  Dioda statusu (led3, errorLed) urządzenia Tip calibration Left:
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
 * radioMenuPeripheryTipCalibrationLeft_ReturnInit(), odpinana przy zmianie urządzenia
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
void radioMenuPeripheryTipCalibrationLeft_Led3Refresh(void *context) {
	(void) context;
	//wzór ustawienia led3 - na razie nic nie wykonuje:
	//pHmiLeds->setLed(ledsController::errorLed, COLOR_BLACK, COLOR_BLACK);	//kolory ze stanu urządzenia (primary, secondary; ten sam = świeci ciągle)
	//if (pHmiLeds->sendDataToI2cTransmitQueueLeds() != pdTRUE) {	//kolejka TX do ESP32 pełna > 700 ms - diody bez zmiany
	//	pPrintf->feedPrintf("Tip calibration Left Led3Refresh: LED send error (I2C TX queue full)");
	//}
}

/********************************************************************
 * @brief  Dioda statusu (led3, errorLed) urządzenia Tip calibration Right:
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
 * radioMenuPeripheryTipCalibrationRight_ReturnInit(), odpinana przy zmianie urządzenia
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
void radioMenuPeripheryTipCalibrationRight_Led3Refresh(void *context) {
	(void) context;
	//wzór ustawienia led3 - na razie nic nie wykonuje:
	//pHmiLeds->setLed(ledsController::errorLed, COLOR_BLACK, COLOR_BLACK);	//kolory ze stanu urządzenia (primary, secondary; ten sam = świeci ciągle)
	//if (pHmiLeds->sendDataToI2cTransmitQueueLeds() != pdTRUE) {	//kolejka TX do ESP32 pełna > 700 ms - diody bez zmiany
	//	pPrintf->feedPrintf("Tip calibration Right Led3Refresh: LED send error (I2C TX queue full)");
	//}
}
