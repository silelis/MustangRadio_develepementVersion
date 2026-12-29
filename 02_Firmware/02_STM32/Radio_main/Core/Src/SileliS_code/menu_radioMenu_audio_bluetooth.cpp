/*
 * menu_radioMenu_audio_bluetooth.cpp
 *
 *  Created on: 15 lis 2026
 *      Author: dbank
 */

#include <SileliS_code/menu_radioMenu_audio_bluetooth.h>
#include "myPrintfTask/myPrintfTask.h"
#include <SileliS_code/device_ledsController.h>
#include <SileliS_code/menu_radioMenu.h>	//radioMenu (context) - bindowanie klawiszy w ReturnInit
#include <SileliS_code/comunication_esp32i2cComunicationDriver.h>	//parserFunction::led3RefreshToRadioMenu() - led3 wg stanu po ReturnInit
#include <SileliS_code/device_audio_esp32bluetooth.h>	//esp32BtControl - sterowanie BT w ESP32
#include <SileliS_code/comunication_i2cEngine.h>	//pi2cMaster->getTransmitQueue() - kolejka TX do ESP32
#include "hwConfigFile.h"	//BT_AUDIO_OFF_HIGHZ_WAIT_MS / BT_AUDIO_OFF_HIGHZ_POLL_MS
#include <new>	//std::nothrow

extern myPrintfTask *pPrintf;
extern ledsController *pHmiLeds;	//obiekt sterowania diodami HMI (ESP32 przez I2C) - tworzony w tasksFunctions.cpp:203
extern i2cMaster *pi2cMaster;		//tasksFunctions.cpp - kolejka TX do ESP32
extern radioMegaStruct radioStruct;	//tasksFunctions.cpp - stan BT: radioStruct.audioDevices.bluetooth
esp32BtControl *pEsp32BtControl = nullptr;	//obiekt BT: istnieje od radioMenuAudioBluetooth_Init do _DestroyInit (BT bieżącym źródłem); parser go NIE używa (część statyczna klasy)

//wejście do urządzenia (power on / przejście z poprzedniego audio): utworzenie urządzenia + ReturnInit (klawisze, LED, stepper)
void radioMenuAudioBluetooth_Init(void *context) {
	pPrintf->feedPrintf("Bluetooth Init");
	//inicjuj urządzenie: obiekt sterowania BT w ESP32 (komendy po I2C); większe zasoby do pracy - tutaj
	pEsp32BtControl = new (std::nothrow) esp32BtControl(&radioStruct.audioDevices.bluetooth, pi2cMaster->getTransmitQueue());
	if (pEsp32BtControl == nullptr) {	//brak pamięci na obiekt
		pPrintf->feedPrintf("Bluetooth Init: esp32BtControl - out of memory");
		assert(pEsp32BtControl);	//debug: stop tutaj; z NDEBUG radio działa dalej bez BT, led3 czerwona
	}

	//odczyt aktualnego numeru węzła RadioMenu

	//przełączenie wejścia korektora audio i wy  łaczneie audio mute

	//Wzmacniacz audio włączony

	//załaczenie grania

	radioMenuAudioBluetooth_ReturnInit(context);
}

//powrót do urządzenia, które nie było niszczone (po timeout / długim EQ z peryferiów)
void radioMenuAudioBluetooth_ReturnInit(void *context) {
	radioMenu *menu = (radioMenu*) context;	//context: radioMenu* (myList::execCurrent*)
	assert(menu);
	pPrintf->feedPrintf("Bluetooth ReturnInit");
	//BT gra tylko na polecenie STM32: On zawsze (ESP32 ma guard podwójnego On - po link UP / powrocie z EQ / restarcie), potem migawka stanu
	if (pEsp32BtControl != nullptr) {	//nullptr: nieudany Init - BT nie gra, menu działa dalej
		pEsp32BtControl->setDeviceOnOff(BT_AUDIO_DEVICE_ON);
		pEsp32BtControl->getAllStates();
	}
	//bindowanie klawiatury
	menu->appendButtonArrayWithFunctionPointer( { LED3REFRESH_VIRTUAL_KEYBOARD },	//led3 - funkcja TEGO urządzenia; klawisz wkłada parserFunction::led3RefreshToRadioMenu(), odpina czyszczenie przy zmianie urządzenia
			std::bind(radioMenuAudioBluetooth_Led3Refresh, context));
	//klawisze BT (S3): komenda do telefonu tylko przy połączonym telefonie (sprawdza esp32BtControl::setAudioCommand); odpina czyszczenie przy zmianie urządzenia
	menu->appendButtonArrayWithFunctionPointer( { BUT3_SHORT_PRESS }, std::bind(radioMenuAudioBluetooth_AudioCommand, context, PlayPauseToggle));	//przełącznik play / pause - decyduje ESP32 (strumień A2DP)
	menu->appendButtonArrayWithFunctionPointer( { BUT4_SHORT_PRESS }, std::bind(radioMenuAudioBluetooth_AudioCommand, context, Next));
	menu->appendButtonArrayWithFunctionPointer( { BUT4_LONG_PRESS }, std::bind(radioMenuAudioBluetooth_AudioCommand, context, FastForward));	//co 750 ms przy trzymanym klawiszu (ESP32 powtarza long press)
	menu->appendButtonArrayWithFunctionPointer( { BUT2_SHORT_PRESS }, std::bind(radioMenuAudioBluetooth_AudioCommand, context, Previous));
	menu->appendButtonArrayWithFunctionPointer( { BUT2_LONG_PRESS }, std::bind(radioMenuAudioBluetooth_AudioCommand, context, Rewind));		//jak FastForward

	//ustawienie stepper motora

	//wyczyszczenie LED i ustawienie LED
	pHmiLeds->setLedAllCleaned();
	pHmiLeds->setLed(ledsController::sourceLed, COLOR_BLUE);
	//ustawienie diody BT connection
	if (pHmiLeds->sendDataToI2cTransmitQueueLeds() != pdTRUE) {	//kolejka TX do ESP32 pełna > 700 ms - diody bez zmiany, radio działa dalej
		pPrintf->feedPrintf("Bluetooth ReturnInit: LED send error (I2C TX queue full)");
	}
	parserFunction::led3RefreshToRadioMenu(radioDeviceEnumToName::getDeviceEnumAndName(radioDeviceEnumToName::RADIO_DEVICE_BLUETOOTH));	//led3 wg bieżącego stanu: klawisz wirtualny LED3REFRESH_VIRTUAL_KEYBOARD - task menu wykona funkcję led3 BIEŻĄCEGO urządzenia po zakończeniu ReturnInit
}

//wyjście z urządzenia (przejście do następnego audio, power off): BT Off + czekanie na high-Z pinów I2S ESP32
//(max BT_AUDIO_OFF_HIGHZ_WAIT_MS, odpytywanie co BT_AUDIO_OFF_HIGHZ_POLL_MS) - dopiero potem menu włącza następne
//źródło (wspólna szyna I2S -> DAC); na końcu usunięcie obiektu BT
void radioMenuAudioBluetooth_DestroyInit(void *context) {
	(void) context;
	pPrintf->feedPrintf("Bluetooth DestroyInit");
	//Włączenie audio mute na korektorze audio i wzmacniacz audio wyłaczyć

	if (pEsp32BtControl == nullptr) {	//nieudany Init - BT nie został włączony, nie ma na co czekać ani czego usuwać
		return;
	}
	//BT Off (ESP32: high-Z I2S, potem OFF) + żądanie stanu - ESP32 wykonuje komendy po kolei, więc migawka (z highZenabled) przychodzi PO Off
	pEsp32BtControl->setDeviceOnOff(BT_AUDIO_DEVICE_OFF);
	pEsp32BtControl->getAllStates();
	//czekanie na high-Z pinów I2S ESP32 (stan z parsera; setDeviceOnOff(OFF) ustawił highZdisabled do potwierdzenia)
	TickType_t waitStart = xTaskGetTickCount();
	while (pEsp32BtControl->isI2sPinsState_HIGH_Z() != highZenabled) {
		if ((xTaskGetTickCount() - waitStart) >= pdMS_TO_TICKS(BT_AUDIO_OFF_HIGHZ_WAIT_MS)) {
			pPrintf->feedPrintf("Bluetooth DestroyInit: ESP32 I2S high-Z not confirmed in %d ms (link DOWN?) - continue", BT_AUDIO_OFF_HIGHZ_WAIT_MS);
			break;
		}
		vTaskDelay(pdMS_TO_TICKS(BT_AUDIO_OFF_HIGHZ_POLL_MS));
	}
	pPrintf->feedPrintf("Bluetooth DestroyInit: I2S high-Z wait %u ms", (unsigned int) ((xTaskGetTickCount() - waitStart) * portTICK_PERIOD_MS));

	//destroj urządzenia
	esp32BtControl *btToDelete = pEsp32BtControl;
	pEsp32BtControl = nullptr;	//najpierw wskaźnik (funkcje klawiszy BT sprawdzają nullptr), potem delete
	delete btToDelete;
}

/********************************************************************
 * @brief  Dioda statusu (led3, errorLed) urządzenia Bluetooth:
 * 			połączenie z telefonem (BT)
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
 * radioMenuAudioBluetooth_ReturnInit(), odpinana przy zmianie urządzenia
 * (radioMenu -> buildExecutableButtonsArrayEmpty()).
 *
 * KTO AKTYWUJE: parserFunction::led3RefreshToRadioMenu()
 * (comunication_esp32i2cComunicationDriver.cpp) wkłada klawisz
 * LED3REFRESH_VIRTUAL_KEYBOARD do kolejki menu; woła ją wykrywający
 * zmianę stanu, od którego zależy led3 - tu: esp32BtControl::processReceivedData() przy zmianie połączony <-> niepołączony z telefonem.
 * Klawisz wkłada też (przez tę samą funkcję) ReturnInit TEGO
 * urządzenia - led3 od razu wg bieżącego stanu.
 * Task menu (manageRadioButtonsAndMenu -> executeButtonFunction)
 * wykonuje funkcję led3 BIEŻĄCEGO urządzenia.
 *
 * @param  [context] [void*] radioMenu* (z ReturnInit; nieużywany)
 *
 * @return NONE
 *
 * @note   Połączony telefon (CONNECTED) - COLOR_MEDIA_CONNECTED (zielony
 * 			ciągły); pozostałe stany - COLOR_MEDIA_NOT_CONNECTED (miga czerwony /
 * 			zielony). Wysyła wszystkie diody (ramka LED zawiera 3 diody).
 * 			Obiekt BT nie istnieje (pEsp32BtControl == nullptr, nieudany
 * 			Init) - COLOR_MEDIA_NOT_INSERTED (czerwony ciągły).
 * @warning Kontekst: task menu (jedyny użytkownik ledsController) -
 * 			nie wołać z innego tasku.
 *******************************************************************/
void radioMenuAudioBluetooth_Led3Refresh(void *context) {
	(void) context;
	if (pEsp32BtControl == nullptr) {
		pHmiLeds->setLed(ledsController::errorLed, COLOR_MEDIA_NOT_INSERTED);	//obiekt BT nie powstał (BT Init) - czerwony ciągły
	} else if (pEsp32BtControl->isConnectionState() == BT_ESP_A2D_CONNECTION_STATE_CONNECTED) {
		pHmiLeds->setLed(ledsController::errorLed, COLOR_MEDIA_CONNECTED);		//telefon połączony - zielony ciągły
	} else {
		pHmiLeds->setLed(ledsController::errorLed, COLOR_MEDIA_NOT_CONNECTED);	//DISCONNECTED / CONNECTING / DISCONNECTING - miga czerwony / zielony
	}
	if (pHmiLeds->sendDataToI2cTransmitQueueLeds() != pdTRUE) {	//kolejka TX do ESP32 pełna > 700 ms - diody bez zmiany
		pPrintf->feedPrintf("Bluetooth Led3Refresh: LED send error (I2C TX queue full)");
	}
}

/********************************************************************
 * @brief  Klawisze BT (BUT2, BUT3, BUT4): komenda audio do telefonu
 *
 * Wiązana w radioMenuAudioBluetooth_ReturnInit() z komendą danego
 * klawisza; odpinana przy zmianie urządzenia.
 *
 * @param  [context] [void*] radioMenu* (z ReturnInit; nieużywany)
 * @param  [audioCommand] [bt_AudioCommand] komenda klawisza (BUT3:
 * 			PlayPauseToggle - przełącznik po stronie ESP32)
 *
 * @return NONE
 *
 * @note   Połączenie z telefonem sprawdza setAudioCommand() (bez
 * 			połączenia - tylko log).
 *******************************************************************/
void radioMenuAudioBluetooth_AudioCommand(void *context, bt_AudioCommand audioCommand) {
	(void) context;
	if (pEsp32BtControl == nullptr) {	//obiekt BT już usunięty (np. klawisz czekał w kolejce przy zmianie źródła)
		return;
	}
	pEsp32BtControl->setAudioCommand(audioCommand);	//sprawdza połączenie z telefonem
}
