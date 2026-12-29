/*
 * menu_radioMenu_audio_sd.cpp
 *
 *  Created on: 15 lis 2026
 *      Author: dbank
 */

#include <SileliS_code/menu_radioMenu_audio_sd.h>
#include "myPrintfTask/myPrintfTask.h"
#include <SileliS_code/device_ledsController.h>
#include <SileliS_code/menu_radioMenu.h>	//radioMenu (context) - bindowanie klawiszy w ReturnInit
#include <SileliS_code/comunication_esp32i2cComunicationDriver.h>	//parserFunction::led3RefreshToRadioMenu() - led3 wg stanu po ReturnInit
#include <SileliS_code/device_audio_esp32bluetooth.h>	//esp32BtControl::setDeviceOnOff() - ESP32 oddaje szynę I2S
#include <SileliS_code/comunication_i2cEngine.h>	//pi2cMaster->getTransmitQueue() - kolejka TX do ESP32
#include <SileliS_code/device_audioFilesPlayer.h>	//audioFilesPlayer - odtwarzacz, I2S STM32
#include <new>	//std::nothrow

extern myPrintfTask *pPrintf;
extern ledsController *pHmiLeds;	//obiekt sterowania diodami HMI (ESP32 przez I2C) - tworzony w tasksFunctions.cpp:203
extern radioMegaStruct radioStruct;	//tasksFunctions.cpp - podgląd danych nośnika (pStorage[]) dla led3
extern i2cMaster *pi2cMaster;		//tasksFunctions.cpp - kolejka TX do ESP32
static audioFilesPlayer *pAudioFilesPlayer = nullptr;	//odtwarzacz: istnieje od radioMenuAudioSd_Init do _DestroyInit

//wersja testowa: tylko log, context (radioMenu*) nieużywany

//wejście do urządzenia (power on / przejście z poprzedniego audio): utworzenie urządzenia + ReturnInit (klawisze, LED, stepper)
void radioMenuAudioSd_Init(void *context) {
	pPrintf->feedPrintf("SD Init");
	//inicjuj urządzenie (w tym antena i active antena oraz i2s)
	if (pAudioFilesPlayer == nullptr) {
		pAudioFilesPlayer = new (std::nothrow) audioFilesPlayer(&radioStruct.audioDevices.mp3Player, fatfsMedia::getDevice(fatfsMedia::MEDIA_SD));
		const bool isPlayerReady = (pAudioFilesPlayer != nullptr) && pAudioFilesPlayer->isReady();
		if (!isPlayerReady) {	//brak pamięci na obiekt albo jego taski
			pPrintf->feedPrintf("SD Init: audioFilesPlayer - out of memory");
			assert(isPlayerReady);	//debug: stop tutaj; z NDEBUG radio działa dalej bez odtwarzania, led3 czerwona
			delete pAudioFilesPlayer;
			pAudioFilesPlayer = nullptr;
		}
	}

	//odczyt aktualnego numeru węzła RadioMenu

	//przełączenie wejścia korektora audio i wy  łaczneie audio mute

	//Wzmacniacz audio włączony

	//załaczenie grania

	radioMenuAudioSd_ReturnInit(context);
}

//powrót do urządzenia, które nie było niszczone (po timeout / długim EQ z peryferiów)
void radioMenuAudioSd_ReturnInit(void *context) {
	radioMenu *menu = (radioMenu*) context;	//context: radioMenu* (myList::execCurrent*)
	assert(menu);
	pPrintf->feedPrintf("SD ReturnInit");
	//BT Off (wspólna szyna I2S -> DAC): zwykle już wyłączony, ale Off z wyjścia z menu BT mógł zginąć przy łączu DOWN. ESP32 zawsze odsyła stan pinów, asynchronicznie w radioStruct.audioDevices.bluetooth.highZstateState;
	//obiekt chwilowy - poza menu BT pEsp32BtControl nie istnieje. ReturnInit wykonuje się też po link UP, więc komenda zgubiona przy łączu DOWN jest ponawiana
	esp32BtControl btControl(&radioStruct.audioDevices.bluetooth, pi2cMaster->getTransmitQueue());
	btControl.setDeviceOnOff(BT_AUDIO_DEVICE_OFF);
	btControl.getAllStates();	//drugie potwierdzenie high-Z, gdyby pierwsza ramka zginęła
	//I2S STM32 włącza sam odtwarzacz (audioDecodeTask), gdy ESP32 potwierdzi high-Z i karta ma pliki
	if (pAudioFilesPlayer != nullptr) {
		fatfsMedia::getDevice(fatfsMedia::MEDIA_SD)->wakePlayer();	//ReturnInit wykonuje się też po link UP - niech spróbuje od nowa
	}
	//bindowanie klawiatury
	menu->appendButtonArrayWithFunctionPointer( { LED3REFRESH_VIRTUAL_KEYBOARD },	//led3 - funkcja TEGO urządzenia; klawisz wkłada parserFunction::led3RefreshToRadioMenu(), odpina czyszczenie przy zmianie urządzenia
			std::bind(radioMenuAudioSd_Led3Refresh, context));
	menu->appendButtonArrayWithFunctionPointer( { BUT3_SHORT_PRESS }, std::bind(radioMenuAudioSd_TogglePause, context));	//pauza / graj dalej
	menu->appendButtonArrayWithFunctionPointer( { BUT4_SHORT_PRESS }, std::bind(radioMenuAudioSd_NextFile, context));	//następny plik
	menu->appendButtonArrayWithFunctionPointer( { BUT2_SHORT_PRESS }, std::bind(radioMenuAudioSd_PreviousFile, context));	//początek pliku / poprzedni plik
	menu->appendButtonArrayWithFunctionPointer( { BUT4_LONG_PRESS }, std::bind(radioMenuAudioSd_FastForward, context));	//przewijanie w przód
	menu->appendButtonArrayWithFunctionPointer( { BUT2_LONG_PRESS }, std::bind(radioMenuAudioSd_FastRewind, context));	//przewijanie w tył
	menu->appendButtonArrayWithFunctionPointer( { BUT3_LONG_RELEASED }, std::bind(radioMenuAudioSd_ToggleRandom, context));	//losowo / po kolei

	//ustawienie stepper motora

	//wyczyszczenie LED i ustawienie LED
	pHmiLeds->setLedAllCleaned();
	pHmiLeds->setLed(ledsController::sourceLed, COLOR_RED_BLUE);
	//ustawienie diody Media In
	if (pHmiLeds->sendDataToI2cTransmitQueueLeds() != pdTRUE) {	//kolejka TX do ESP32 pełna > 700 ms - diody bez zmiany, radio działa dalej
		pPrintf->feedPrintf("SD ReturnInit: LED send error (I2C TX queue full)");
	}
	parserFunction::led3RefreshToRadioMenu(radioDeviceEnumToName::getDeviceEnumAndName(radioDeviceEnumToName::RADIO_DEVICE_SD));	//led3 wg bieżącego stanu: klawisz wirtualny LED3REFRESH_VIRTUAL_KEYBOARD - task menu wykona funkcję led3 BIEŻĄCEGO urządzenia po zakończeniu ReturnInit
}

//wyjście z urządzenia (przejście do następnego audio)
void radioMenuAudioSd_DestroyInit(void *context) {
	(void) context;
	pPrintf->feedPrintf("SD DestroyInit");
	//Włączenie audio mute na korektorze audio i wzmacniacz audio wyłaczyć

	//destruktor: stop DMA, piny I2S w high-Z; dopiero potem menu włącza następne źródło
	delete pAudioFilesPlayer;	//delete nullptr - dozwolone
	pAudioFilesPlayer = nullptr;
}

/********************************************************************
 * @brief  Klawisz BUT3 krótko: pauza / graj dalej
 *
 * Wiązana w radioMenuAudioSd_ReturnInit(), odpinana przy zmianie
 * urządzenia.
 *
 * @param  [context] [void*] radioMenu* (z ReturnInit; nieużywany)
 *
 * @return NONE
 *
 * @note   Led3 bez zmian: pauzy nie sygnalizuje.
 *******************************************************************/
void radioMenuAudioSd_TogglePause(void *context) {
	(void) context;
	if (pAudioFilesPlayer != nullptr) {	//nullptr = nieudany Init
		pAudioFilesPlayer->togglePause();
	}
}

/********************************************************************
 * @brief  Klawisz BUT4 krótko: następny plik
 *
 * Wiązana w radioMenuAudioSd_ReturnInit(), odpinana przy zmianie
 * urządzenia.
 *
 * @param  [context] [void*] radioMenu* (z ReturnInit; nieużywany)
 *
 * @return NONE
 *******************************************************************/
void radioMenuAudioSd_NextFile(void *context) {
	(void) context;
	if (pAudioFilesPlayer != nullptr) {	//nullptr = nieudany Init
		pAudioFilesPlayer->playNextFile();
	}
}

/********************************************************************
 * @brief  Klawisz BUT2 krótko: początek pliku albo poprzedni plik
 *
 * Wiązana w radioMenuAudioSd_ReturnInit(), odpinana przy zmianie
 * urządzenia.
 *
 * @param  [context] [void*] radioMenu* (z ReturnInit; nieużywany)
 *
 * @return NONE
 *******************************************************************/
void radioMenuAudioSd_PreviousFile(void *context) {
	(void) context;
	if (pAudioFilesPlayer != nullptr) {	//nullptr = nieudany Init
		pAudioFilesPlayer->playPreviousFile();
	}
}

/********************************************************************
 * @brief  Klawisz BUT4 długo: przewijanie w przód
 *
 * ESP32 powtarza klawisz co 750 ms, dopóki jest trzymany; każde
 * powtórzenie to jeden skok. Puszczenie (BUT4_LONG_RELEASED) nic nie
 * robi - muzyka gra dalej od nowego miejsca.
 *
 * Wiązana w radioMenuAudioSd_ReturnInit(), odpinana przy zmianie
 * urządzenia.
 *
 * @param  [context] [void*] radioMenu* (z ReturnInit; nieużywany)
 *
 * @return NONE
 *******************************************************************/
void radioMenuAudioSd_FastForward(void *context) {
	(void) context;
	if (pAudioFilesPlayer != nullptr) {	//nullptr = nieudany Init
		pAudioFilesPlayer->fastForward();
	}
}

/********************************************************************
 * @brief  Klawisz BUT2 długo: przewijanie w tył
 *
 * Działa jak radioMenuAudioSd_FastForward(), tylko w drugą stronę: skok
 * na każde powtórzenie klawisza (co 750 ms), najdalej na początek
 * utworu. Puszczenie (BUT2_LONG_RELEASED) nic nie robi.
 *
 * Wiązana w radioMenuAudioSd_ReturnInit(), odpinana przy zmianie
 * urządzenia.
 *
 * @param  [context] [void*] radioMenu* (z ReturnInit; nieużywany)
 *
 * @return NONE
 *******************************************************************/
void radioMenuAudioSd_FastRewind(void *context) {
	(void) context;
	if (pAudioFilesPlayer != nullptr) {	//nullptr = nieudany Init
		pAudioFilesPlayer->fastRewind();
	}
}

/********************************************************************
 * @brief  Klawisz BUT3 długo: losowo / po kolei
 *
 * Dopiero po puszczeniu (BUT3_LONG_RELEASED): trzymany klawisz ESP32
 * powtarza co 750 ms i tryb zmieniałby się w kółko. Kolor led3
 * odświeża toggleRandom().
 *
 * Wiązana w radioMenuAudioSd_ReturnInit(), odpinana przy zmianie
 * urządzenia.
 *
 * @param  [context] [void*] radioMenu* (z ReturnInit; nieużywany)
 *
 * @return NONE
 *******************************************************************/
void radioMenuAudioSd_ToggleRandom(void *context) {
	(void) context;
	if (pAudioFilesPlayer != nullptr) {	//nullptr = nieudany Init
		pAudioFilesPlayer->toggleRandom();
	}
}

/********************************************************************
 * @brief  Dioda statusu (led3, errorLed) urządzenia SD:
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
 * radioMenuAudioSd_ReturnInit(), odpinana przy zmianie urządzenia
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
 * 1. brak nośnika albo odtwarzacz nie powstał - COLOR_MEDIA_NOT_INSERTED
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
void radioMenuAudioSd_Led3Refresh(void *context) {
	(void) context;
	//guard NA POCZĄTKU, przed jakimkolwiek odczytem danych nośnika: przy starcie radia na SD ReturnInit (konstruktor radioMenu) zgłasza led3 -
	//gdyby obiekt sdCardMedia jeszcze nie istniał (zmiana kolejności w initTaskFunctions()), pStorage[MEDIA_SD] == nullptr -> odczyt = HardFault
	const fatfsMedia::storageMedia *pMedia = radioStruct.audioDevices.mp3Player.pStorage[fatfsMedia::MEDIA_SD];
	if (pMedia == nullptr) {
		return;
	}
	const fatfsMedia::mediaState_t state = pMedia->state;	//jeden odczyt - stan zmienia mediaScanTask; późniejsza zmiana = nowe zgłoszenie led3
	if ((pAudioFilesPlayer == nullptr) || (state == fatfsMedia::MEDIA_STATE_NO_MEDIA) || (state == fatfsMedia::MEDIA_STATE_REMOVED)) {
		pHmiLeds->setLed(ledsController::errorLed, COLOR_MEDIA_NOT_INSERTED);	//brak nośnika albo odtwarzacz nie powstał (SD Init) - czerwony ciągły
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
		pPrintf->feedPrintf("SD Led3Refresh: LED send error (I2C TX queue full)");
	}
}
