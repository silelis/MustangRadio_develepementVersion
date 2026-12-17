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

struct btAudioState {	//stan BT odebrany z ESP32 (ramki I2C_COMMAND_GROUP_BTAUDIO); piszą WYŁĄCZNIE esp32BtControl::processReceivedData (parser) i setDeviceOnOff(OFF) (highZdisabled); czytać przez gettery esp32BtControl
	bool btAudioDeviceOn_Off;									//BT_SUBCOMMAND_STATE_DEVICE_ON_OFF -BT_AUDIO_DEVICE_ON / BT_AUDIO_DEVICE_OFF
	i2sPinStates highZstateState;								//BT_SUBCOMMAND_STATE_I2S_PINS -przełączenie DAC na inne źródło dopiero przy highZenabled
	bt_onConnCallbackStats onConnCallbackStates;				//BT_SUBCOMMAND_STATE_CONNECTION -stan połączenia z telefonem
	bt_onAVRCPlayStatusCallback onAVRCPlayStatusCallbackStates;	//BT_SUBCOMMAND_STATE_AVRC_PLAY_STATUS -stan odtwarzania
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


typedef enum {
    MEDIA_USB = 0,
	MEDIA_SD,
	MEDIA_COUNT // Automatycznie daje 2
} MediaSource_t;

struct storageMedia {
    //FATFS fs;					//wymaga plików nagfłowkowych
    char path[4];
    char label[34];
    //DWORD serialNumber;		//wymaga plików nagfłowkowych
    uint8_t isMounted;

    //skanowanie po indekcie (metoda leniwego przeszukiwania katalogów zawierjących jakiś plik
    uint16_t totalAudioDirs=0;    // Całkowita liczba katalogów (obliczona raz przy starcie)
    uint16_t currentDirIndex=0;   // Aktualnie wybrany indeks (0 .. totalAudioDirs - 1)
};


struct audioFilesPlayer{
	static const uint8_t supportedFilesCount = 3;
	const char supportedFiles[supportedFilesCount][4] = {"mp3", "aac", "wav"};
	storageMedia storage[MediaSource_t::MEDIA_COUNT];
	//FIL currentFile;			//wymaga plików nagfłowkowych
	//DIR dir;					//wymaga plików nagfłowkowych
};

struct radioMegaStruct {
//	_execute_t ExecutableButtonsArray[EXECUTALBE_BUTTONS_ARRAY_SIZE];

/*	struct {
		hmiLeds leds;
		//StepperPositionInPercents stepperPositionInBoardsPercents;
		stepperMotorStruct stepperMotorData;
	} humanMachineInterface;*/

	struct {
		uint8_t nodeIndex;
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

		audioFilesPlayer mp3Player;
		btAudioState bluetooth;	//stan BT: parser (esp32BtControl::processReceivedData) + obiekt esp32BtControl (konstruktor, menu BT)
	} audioDevices;

	struct {

		antenaPowerSupply antena[AntenaPowerSupply_t::ANTENA_COUNT];
	} peripheryDevices;
};

#endif /* INC_SILELIS_CODE_MENU_RADIOMEGASTRUCT_H_ */
