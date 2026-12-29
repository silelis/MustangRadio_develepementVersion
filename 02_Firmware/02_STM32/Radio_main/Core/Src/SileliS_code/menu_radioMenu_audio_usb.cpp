/*
 * menu_radioMenu_audio_usb.cpp
 *
 *  Created on: 15 lis 2026
 *      Author: dbank
 */

#include <SileliS_code/menu_radioMenu_audio_usb.h>
#include "myPrintfTask/myPrintfTask.h"
#include <SileliS_code/device_ledsController.h>
#include <SileliS_code/menu_radioMenu.h>	//radioMenu (context) - bindowanie klawiszy w ReturnInit
#include <SileliS_code/comunication_esp32i2cComunicationDriver.h>	//parserFunction::led3RefreshToRadioMenu() - led3 wg stanu po ReturnInit

extern myPrintfTask *pPrintf;
extern ledsController *pHmiLeds;	//obiekt sterowania diodami HMI (ESP32 przez I2C) - tworzony w tasksFunctions.cpp:203
extern radioMegaStruct radioStruct;	//tasksFunctions.cpp - podgląd danych nośnika (pStorage[]) dla led3

//wersja testowa: tylko log, context (radioMenu*) nieużywany

//wejście do urządzenia (power on / przejście z poprzedniego audio): utworzenie urządzenia + ReturnInit (klawisze, LED, stepper)
void radioMenuAudioUsb_Init(void *context) {
	pPrintf->feedPrintf("USB Init");
	radioStruct.audioDevices.mp3Player.isPlayError = false;		//stan po SD; przejmie to konstruktor odtwarzacza, gdy dojdzie granie z USB
	radioStruct.audioDevices.mp3Player.audioPlayRandom = false;
	//inicjuj urządzenie (w tym antena i active antena oraz i2s)

	//odczyt aktualnego numeru węzła RadioMenu

	//przełączenie wejścia korektora audio i wy  łaczneie audio mute

	//Wzmacniacz audio włączony

	//załaczenie grania

	radioMenuAudioUsb_ReturnInit(context);
}

//powrót do urządzenia, które nie było niszczone (po timeout / długim EQ z peryferiów)
void radioMenuAudioUsb_ReturnInit(void *context) {
	radioMenu *menu = (radioMenu*) context;	//context: radioMenu* (myList::execCurrent*)
	assert(menu);
	pPrintf->feedPrintf("USB ReturnInit");
	//bindowanie klawiatury
	menu->appendButtonArrayWithFunctionPointer( { LED3REFRESH_VIRTUAL_KEYBOARD },	//led3 - funkcja TEGO urządzenia; klawisz wkłada parserFunction::led3RefreshToRadioMenu(), odpina czyszczenie przy zmianie urządzenia
			std::bind(radioMenuAudioUsb_Led3Refresh, context));

	//ustawienie stepper motora

	//wyczyszczenie LED i ustawienie LED
	pHmiLeds->setLedAllCleaned();
	pHmiLeds->setLed(ledsController::sourceLed, COLOR_RED_GREEN);
	//ustawienie diody Media In
	if (pHmiLeds->sendDataToI2cTransmitQueueLeds() != pdTRUE) {	//kolejka TX do ESP32 pełna > 700 ms - diody bez zmiany, radio działa dalej
		pPrintf->feedPrintf("USB ReturnInit: LED send error (I2C TX queue full)");
	}
	parserFunction::led3RefreshToRadioMenu(radioDeviceEnumToName::getDeviceEnumAndName(radioDeviceEnumToName::RADIO_DEVICE_USB));	//led3 wg bieżącego stanu: klawisz wirtualny LED3REFRESH_VIRTUAL_KEYBOARD - task menu wykona funkcję led3 BIEŻĄCEGO urządzenia po zakończeniu ReturnInit
}

//wyjście z urządzenia (przejście do następnego audio)
void radioMenuAudioUsb_DestroyInit(void *context) {
	(void) context;
	pPrintf->feedPrintf("USB DestroyInit");
	//Włączenie audio mute na korektorze audio i wzmacniacz audio wyłaczyć

	//zatrzymaj odtwarzanie

	//i2s w stan wysokiej impedancji

	//destroj urządzenia
}

/********************************************************************
 * @brief  Dioda statusu (led3, errorLed) urządzenia USB:
 * 			"Media In" - brak nośnika / skan / są pliki audio / brak plików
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
 * radioMenuAudioUsb_ReturnInit(), odpinana przy zmianie urządzenia
 * (radioMenu -> buildExecutableButtonsArrayEmpty()).
 *
 * KTO AKTYWUJE: parserFunction::led3RefreshToRadioMenu()
 * (comunication_esp32i2cComunicationDriver.cpp) wkłada klawisz
 * LED3REFRESH_VIRTUAL_KEYBOARD do kolejki menu; woła ją wykrywający
 * zmianę stanu, od którego zależy led3 - tu: mediaScanTask.
 * Klawisz wkłada też (przez tę samą funkcję) ReturnInit TEGO
 * urządzenia - led3 od razu wg bieżącego stanu.
 * Task menu (manageRadioButtonsAndMenu -> executeButtonFunction)
 * wykonuje funkcję led3 BIEŻĄCEGO urządzenia.
 *
 * @param  [context] [void*] radioMenu* (z ReturnInit; nieużywany)
 *
 * @return NONE
 *
 * WAŻNOŚĆ KOLORÓW (pierwszy pasujący wygrywa; TAKA SAMA w SD i USB):
 * 1. brak nośnika - COLOR_MEDIA_NOT_INSERTED
 * 2. błąd nośnika (FatFs) albo grania (isPlayError) - COLOR_MEDIA_ERROR
 * 3. przeskanowany, brak plików audio - COLOR_MEDIA_NO_AUDIO_FILE
 * 4. skan niezakończony - COLOR_MEDIA_SCANNING
 * 5. gotowy, losowo - COLOR_MEDIA_CONNECTED_RANDOM
 * 6. gotowy, po kolei - COLOR_MEDIA_CONNECTED
 * Błędy są zawsze przed kolorami odtwarzania.
 *
 * @note   Guard pStorage == nullptr - zabezpieczenie: obiekty nośników
 * 			tworzone są w initTaskFunctions() PRZED radioMenu, więc przy
 * 			poprawnej kolejności guard nie zadziała.
 * @warning Kontekst: task menu (jedyny użytkownik ledsController) -
 * 			nie wołać z innego tasku.
 *******************************************************************/
void radioMenuAudioUsb_Led3Refresh(void *context) {
	(void) context;
	//guard NA POCZĄTKU, przed jakimkolwiek odczytem danych nośnika: przy starcie radia na USB ReturnInit (konstruktor radioMenu) zgłasza led3 -
	//gdyby obiekt usbMedia jeszcze nie istniał (zmiana kolejności w initTaskFunctions()), pStorage[MEDIA_USB] == nullptr -> odczyt = HardFault
	const fatfsMedia::storageMedia *pMedia = radioStruct.audioDevices.mp3Player.pStorage[fatfsMedia::MEDIA_USB];
	if (pMedia == nullptr) {
		return;
	}
	const fatfsMedia::mediaState_t state = pMedia->state;	//jeden odczyt - stan zmienia mediaScanTask; późniejsza zmiana = nowe zgłoszenie led3
	if ((state == fatfsMedia::MEDIA_STATE_NO_MEDIA) || (state == fatfsMedia::MEDIA_STATE_REMOVED)) {
		pHmiLeds->setLed(ledsController::errorLed, COLOR_MEDIA_NOT_INSERTED);	//brak nośnika - czerwony ciągły
	} else if ((state == fatfsMedia::MEDIA_STATE_ERROR) || radioStruct.audioDevices.mp3Player.isPlayError) {
		pHmiLeds->setLed(ledsController::errorLed, COLOR_MEDIA_ERROR);			//błąd FatFs / błąd DMA I2S / żaden plik nie nadaje się do grania
	} else if ((state == fatfsMedia::MEDIA_STATE_SCANNED) && !pMedia->isAudioReady()) {
		pHmiLeds->setLed(ledsController::errorLed, COLOR_MEDIA_NO_AUDIO_FILE);	//brak plików audio - miga czerwony / zielony
	} else if (state != fatfsMedia::MEDIA_STATE_SCANNED) {
		pHmiLeds->setLed(ledsController::errorLed, COLOR_MEDIA_SCANNING);		//INSERTED / MOUNTED / SCANNING - miga zielony / pomarańczowy
	} else if (radioStruct.audioDevices.mp3Player.audioPlayRandom) {
		pHmiLeds->setLed(ledsController::errorLed, COLOR_MEDIA_CONNECTED_RANDOM);	//gotowy, losowo - miga dwoma odcieniami zieleni
	} else {
		pHmiLeds->setLed(ledsController::errorLed, COLOR_MEDIA_CONNECTED);		//gotowy, po kolei - zielony ciągły
	}
	if (pHmiLeds->sendDataToI2cTransmitQueueLeds() != pdTRUE) {	//kolejka TX do ESP32 pełna > 700 ms - diody bez zmiany
		pPrintf->feedPrintf("USB Led3Refresh: LED send error (I2C TX queue full)");
	}
}
