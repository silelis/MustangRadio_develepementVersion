/*
 * radioMegaStruct.h
 *
 *  Created on: May 5, 2025
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_MENU_RADIOMEGASTRUCT_H_
#define INC_SILELIS_CODE_MENU_RADIOMEGASTRUCT_H_
#include <SileliS_code/menu_bindKeyboardToFunction.h>
#include "comunicationStructures.h"
#include <SileliS_code/device_audio_esp32bluetooth.h>	//esp32BtControl::btAudioState - stan BT
#include <SileliS_code/device_fatfs.h>	//fatfsMedia::storageMedia, supportedAudioFiles - nośniki USB / SD

/*
 Radio FM (Frequency Modulation)
 Region					Zakres częstotliwości							Skok strojenia
 Europa (w tym Polska)	87 500 000 Hz – 108 000 000 Hz (87,5–108 MHz)	100 000 Hz (100 kHz)
 Ameryka Północna		88 000 000 Hz – 108 000 000 Hz (88–108 MHz)		200 000 Hz (200 kHz)
 Japonia					76 000 000 Hz – 95 000 000 Hz (76–95 MHz)		100 000 Hz (100 kHz)
 Rosja (dawniej OIRT)	65 500 000 Hz – 74 000 000 Hz (65,5–74 MHz)		100 000 Hz (100 kHz)

 Radio AM (Amplitude Modulation)
 Region					Zakres częstotliwości							Skok strojenia
 Europa (LW/MW)			148 500 Hz – 1 602 000 Hz (148,5 kHz–1,602 MHz)	9 000 Hz (9 kHz)
 Ameryka Północna (MW)	530 000 Hz – 1 710 000 Hz (530 kHz–1,71 MHz)	10 000 Hz (10 kHz)
 Krótkofalówka (SW)		2 300 000 Hz – 26 100 000 Hz (2,3–26,1 MHz)		5 000 Hz (5 kHz)
 Lotnicze (AM)			118 000 000 Hz – 137 000 000 Hz (118–137 MHz)	25 000 Hz (25 kHz)
 */

enum regionFM {
	fm_USA, fm_EU, fm_Japan
};

enum regionAM {
	am_USA, am_EU
};

enum regionDABplus {
	dab_USA, dab_EU
};

struct FM_AM_parameters {
	uint32_t minFreq;
	uint32_t maxFreq;
	uint32_t stepFreq;
	uint32_t currentFreq;
};

typedef enum {
    ANTENA_FM_AM = 0,
	ANTENA_DAB,
	ANTENA_COUNT // Automatycznie daje 2
} AntenaPowerSupply_t;

struct antenaPowerSupply{
	GPIO_TypeDef *port;
	uint16_t pin;
	bool isPowered = false;
};


struct audioFilesMedia{	//podgląd nośników USB / SD (tylko odczyt, np. menu / debugger); nazwa audioFilesPlayer - klasa odtwarzacza (KONTEKST_MP3.md 9.2 B)
	const fatfsMedia::storageMedia *pStorage[fatfsMedia::MEDIA_COUNT] = { nullptr, nullptr };	//dane nośników - ustawiane w konstruktorze fatfsMedia; indeks fatfsMedia::MEDIA_USB / MEDIA_SD
	const char (*pSupportedFiles)[fatfsMedia::supportedAudioFiles::count][5] = &fatfsMedia::supportedAudioFiles::extension;	//lista obsługiwanych rozszerzeń (statyczna w fatfsMedia)
};

struct radioMegaStruct {
	const _execute_t (*pExecutableButtonsArray)[EXECUTALBE_BUTTONS_ALL_ARRAY_SIZE] = nullptr;	//podgląd bindKeyboardToFunction::ExecutableButtonsArray (tylko odczyt, np. debugger) - ustawiany w konstruktorze radioMenu; bindowanie klawiszy tylko przez klasy menu

/*	struct {
		hmiLeds leds;
		//StepperPositionInPercents stepperPositionInBoardsPercents;
		stepperMotorStruct stepperMotorData;
	} humanMachineInterface;*/

	struct {
		//inMenuNodeIndex - POZYCJA urządzenia w liście menu audio (myList::index: 1 = pierwszy węzeł, kolejność addAtEnd
		//w radioMenu::createDeviceMenuList_audio()); zmienia się, gdy zmieni się kolejność / liczba węzłów listy.
		//NIE jest to enum urządzenia radioDeviceEnumToName::radioDevice_t (uint16_t, w radioDeviceNameEnum_t.enumVal,
		//w węźle mI_Device.enumVal) - enum to stała TOŻSAMOŚĆ urządzenia (np. RADIO_DEVICE_USB = 1004 zawsze), niezależna
		//od pozycji w menu: do porównań (guard led3) i zapisu w NVS. Pozycja (uint8_t) - tylko do poruszania się po liście.
		uint8_t inMenuNodeIndex;
		struct {
			struct {
				enum regionFM region;
				struct FM_AM_parameters tuneParams;
				//bool activeAntena;
				//antena switch pin
			} FM;

			struct {
				enum regionAM region;
				struct FM_AM_parameters tuneParams;
				//bool activeAntena;
				//antena switch pin
			} AM;

			struct {
				//enum regionDABplus region;
				//bool activeAntena;
				//antena switch pin
			} DABplus;
			struct {

				struct {
					GPIO_TypeDef *port;
					uint16_t pin;
				} switchAntena;
			} antena;
		} radioTuner;

		audioFilesMedia mp3Player;
		esp32BtControl::btAudioState bluetooth;	//stan BT: parser (esp32BtControl::processReceivedData) + obiekt esp32BtControl (konstruktor, menu BT)
	} audioDevices;

	struct {

		antenaPowerSupply antena[AntenaPowerSupply_t::ANTENA_COUNT];
	} peripheryDevices;
};

#endif /* INC_SILELIS_CODE_MENU_RADIOMEGASTRUCT_H_ */
