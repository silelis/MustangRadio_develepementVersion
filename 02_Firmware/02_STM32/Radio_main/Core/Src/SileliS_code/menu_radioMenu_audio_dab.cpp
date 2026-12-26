/*
 * menu_radioMenu_audio_dab.cpp
 *
 *  Created on: 15 lis 2026
 *      Author: dbank
 */

#include <SileliS_code/menu_radioMenu_audio_dab.h>
#include "myPrintfTask/myPrintfTask.h"
#include <SileliS_code/device_ledsController.h>
#include <SileliS_code/menu_radioMenu.h>	//radioMenu (context) - bindowanie klawiszy w ReturnInit
#include <SileliS_code/comunication_esp32i2cComunicationDriver.h>	//parserFunction::led3RefreshToRadioMenu() - led3 wg stanu po ReturnInit

extern myPrintfTask *pPrintf;
extern ledsController *pHmiLeds;	//obiekt sterowania diodami HMI (ESP32 przez I2C) - tworzony w tasksFunctions.cpp:203

//wersja testowa: tylko log, context (radioMenu*) nieużywany

//wejście do urządzenia (power on / przejście z poprzedniego audio): utworzenie urządzenia + ReturnInit (klawisze, LED, stepper)
void radioMenuAudioDab_Init(void *context) {
	pPrintf->feedPrintf("DAB+ Init");
	//inicjuj urządzenie (w tym antena i active antena oraz i2s)

	//odczyt aktualnego numeru węzła RadioMenu

	//przełączenie wejścia korektora audio i wy  łaczneie audio mute

	//Wzmacniacz audio włączony

	//załaczenie grania

	radioMenuAudioDab_ReturnInit(context);
}

//powrót do urządzenia, które nie było niszczone (po timeout / długim EQ z peryferiów)
void radioMenuAudioDab_ReturnInit(void *context) {
	radioMenu *menu = (radioMenu*) context;	//context: radioMenu* (myList::execCurrent*)
	assert(menu);
	pPrintf->feedPrintf("DAB+ ReturnInit");
	//bindowanie klawiatury
	menu->appendButtonArrayWithFunctionPointer( { LED3REFRESH_VIRTUAL_KEYBOARD },	//led3 - funkcja TEGO urządzenia; klawisz wkłada parserFunction::led3RefreshToRadioMenu(), odpina czyszczenie przy zmianie urządzenia
			std::bind(radioMenuAudioDab_Led3Refresh, context));

	//ustawienie stepper motora

	//wyczyszczenie LED i ustawienie LED
	pHmiLeds->setLedAllCleaned();
	pHmiLeds->setLed(ledsController::sourceLed, COLOR_GREEN);
	//ustawienie diody Active antena
	if (pHmiLeds->sendDataToI2cTransmitQueueLeds() != pdTRUE) {	//kolejka TX do ESP32 pełna > 700 ms - diody bez zmiany, radio działa dalej
		pPrintf->feedPrintf("DAB+ ReturnInit: LED send error (I2C TX queue full)");
	}
	parserFunction::led3RefreshToRadioMenu(radioDeviceEnumToName::getDeviceEnumAndName(radioDeviceEnumToName::RADIO_DEVICE_DAB_PLUS));	//led3 wg bieżącego stanu: klawisz wirtualny LED3REFRESH_VIRTUAL_KEYBOARD - task menu wykona funkcję led3 BIEŻĄCEGO urządzenia po zakończeniu ReturnInit
}

//wyjście z urządzenia (przejście do następnego audio)
void radioMenuAudioDab_DestroyInit(void *context) {
	(void) context;
	pPrintf->feedPrintf("DAB+ DestroyInit");
	//Włączenie audio mute na korektorze audio i wzmacniacz audio wyłaczyć

	//zatrzymaj odtwarzanie

	//i2s w stan wysokiej impedancji

	//destroj urządzenia
}

/********************************************************************
 * @brief  Dioda statusu (led3, errorLed) urządzenia DAB+:
 * 			"Active antena" - stan zasilania aktywnej anteny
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
 * radioMenuAudioDab_ReturnInit(), odpinana przy zmianie urządzenia
 * (radioMenu -> buildExecutableButtonsArrayEmpty()).
 *
 * KTO AKTYWUJE: parserFunction::led3RefreshToRadioMenu()
 * (comunication_esp32i2cComunicationDriver.cpp) wkłada klawisz
 * LED3REFRESH_VIRTUAL_KEYBOARD do kolejki menu; woła ją wykrywający
 * zmianę stanu, od którego zależy led3 - tu: nadzór zasilania anteny (do zrobienia).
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
void radioMenuAudioDab_Led3Refresh(void *context) {
	(void) context;
	//wzór ustawienia led3 - na razie nic nie wykonuje:
	//pHmiLeds->setLed(ledsController::errorLed, COLOR_BLACK, COLOR_BLACK);	//kolory ze stanu urządzenia (primary, secondary; ten sam = świeci ciągle)
	//if (pHmiLeds->sendDataToI2cTransmitQueueLeds() != pdTRUE) {	//kolejka TX do ESP32 pełna > 700 ms - diody bez zmiany
	//	pPrintf->feedPrintf("DAB+ Led3Refresh: LED send error (I2C TX queue full)");
	//}
}
