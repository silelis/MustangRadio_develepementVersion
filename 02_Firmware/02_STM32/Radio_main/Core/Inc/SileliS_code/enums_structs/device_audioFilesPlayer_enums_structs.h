/*
 * device_audioFilesPlayer_enums_structs.h
 *
 *  Created on: Dec 29, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_ENUMS_STRUCTS_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_ENUMS_STRUCTS_H_

#include <SileliS_code/device_fatfs.h>									//fatfsMedia::storageMedia - dane nośników USB / SD
#include <SileliS_code/device_audioFilesPlayer_decoderSwitch.h>			//audioFormat_t
#include "FreeRTOS.h"
#include "semphr.h"

//todo: tylko do developmentu. W Release nie ma tego nigdy (brak symbolu DEBUG).
#ifdef DEBUG
#define AUDIO_DECODE_TIME_MEASURE										//pomiar czasu dekodowania (log na końcu pliku); zakomentować po sprawdzeniu
																		//wszystkich kodeków
#define TEST_FILE_CRC32													//test odczytu: log sumy kontrolnej pliku przed jego graniem. USUNĄĆ razem z
																		//kodem po sprawdzeniu SD i USB
#endif

//Enumy i struktury klasy audioFilesPlayer - osobno, żeby deklaracja klasy była krótka. audioFilesPlayer po nich dziedziczy, więc są
//jej częścią: na zewnątrz audioFilesPlayer::audioFilesMedia. Same definicje typów: nie zajmują pamięci, nie tworzyć obiektu tej klasy.
class audioFilesPlayerTypes {
public:
	enum stm32I2sPinsState_t : uint8_t {								//stan pinów I2S STM32 (PA4 / PA5 / PA7); stan pinów ESP32:
																		//radioStruct.audioDevices.bluetooth.highZstateState
		STM32_I2S_PINS_HIGH_Z = 0,										//szyna wolna (tak jest też po resecie)
		STM32_I2S_PINS_ACTIVE											//STM32 nadaje na I2S
	};

	struct audioFilesMedia {
		struct nowPlaying_t {											//co gra teraz - podgląd (wyświetlacz, debugger); zapis tylko audioDecodeTask
			volatile audioFilesPlayerDecoderSwitch::audioFormat_t format = audioFilesPlayerDecoderSwitch::AUDIO_FORMAT_UNKNOWN;
																		//UNKNOWN = nic nie gra; reszta pól to wtedy ostatni plik
			volatile uint32_t sampleRate = 0;							//[Hz]; częstotliwość pliku = ustawiona w I2S (prepareI2s())
			volatile uint8_t channels = 0;								//1 = mono, 2 = stereo (w pliku)
			volatile uint16_t bitrate = 0;								//[kbit/s], ostatnia ramka
			volatile uint32_t frameCount = 0;							//zagrane ramki tego pliku
			volatile uint32_t playedSamples = 0;						//zagrane próbki na kanał; / sampleRate = ile sekund gra plik (bez pauzy)
			volatile uint32_t underrunCount = 0;						//ile razy zabrakło danych i DMA zagrało ciszę (ma być 0)
#ifdef AUDIO_DECODE_TIME_MEASURE
			volatile uint32_t decodeLoad = 0;							//[%] czas dekodowania / czas trwania dźwięku, średnia pliku; > 100 = dekoder
																		//nie nadąża
			volatile uint32_t decodeTimeMaxUs = 0;						//[us] najdłużej dekodowana ramka pliku
#endif
			volatile uint16_t dirIdx = 0;								//katalog, 0 … totalAudioDirs-1
			volatile uint16_t fileIdx = 0;								//plik w katalogu, od 0
			char filePath[256] = "";									//pełna ścieżka
		};
		const fatfsMedia::storageMedia *pStorage[fatfsMedia::MEDIA_COUNT] = { nullptr, nullptr };
																		//dane nośników (tylko odczyt) - ustawiane w konstruktorze fatfsMedia; indeks
																		//fatfsMedia::MEDIA_USB / MEDIA_SD
		stm32I2sPinsState_t stm32I2sPinsState = STM32_I2S_PINS_HIGH_Z;	//po starcie high-Z; zmieniają tylko metody i2sOn() / i2sOff()
		bool audioPlayRandom = false;									//false - po kolei, true - losowo; zerowane przy wejściu do urządzenia
																		//(konstruktor odtwarzacza)
		volatile bool isPlayError = false;								//true = granie stoi: błąd DMA I2S albo żaden plik nie nadaje się do grania;
																		//do wyjęcia karty lub wyjścia z urządzenia
		nowPlaying_t nowPlaying;
	};

protected:																//tylko dla audioFilesPlayer
	enum playResult_t : uint8_t {										//czym skończyło się granie pliku
		PLAY_FILE_END = 0,												//zagrany do końca albo przerwany klawiszem (command)
		PLAY_FILE_FAILED,												//nie do zagrania - następny plik
		PLAY_STOPPED													//wyjście z menu albo błąd DMA I2S
	};
	enum playerCommand_t : uint8_t {									//jednorazowe polecenie klawisza dla audioDecodeTask
		COMMAND_NONE = 0,
		COMMAND_NEXT_FILE,												//przerwać plik i grać następny
		COMMAND_PREVIOUS_FILE,											//przerwać plik i grać od początku ten sam albo poprzedni
		COMMAND_FFORWARD,												//przeskoczyć w przód o FFORWARD_FREWIND_STEP_TIME_S; za końcem pliku -
																		//następny
		COMMAND_FREWIND,												//cofnąć o FFORWARD_FREWIND_STEP_TIME_S; najdalej na początek pliku
		//tylko wewnątrz audioDecodeTask (nie z klawisza): wybrany plik jest uszkodzony, szukać dalej w tę samą stronę
		COMMAND_NEXT_FILE_CURRENT_CORRUPTED,
		COMMAND_PREVIOUS_FILE_CURRENT_CORRUPTED
	};
	struct fileData_t {													//dane pliku gotowe dla dekodera - ciągły kawałek fileBuffer
		const uint8_t *pData = nullptr;									//pierwszy niezużyty bajt
		size_t size = 0;												//ile bajtów od pData
		bool isLast = false;											//true = dalej już nic nie ma (koniec pliku)
		uint8_t nextHalf = 0;											//którą połowę fileBuffer pobrać następną
		uint8_t heldHalves = 0;											//ile połów dekoder pobrał i jeszcze nie oddał
		uint64_t filePosition = 0;										//miejsce pData w pliku [B]
		uint64_t fileSize = 0;											//[B]
	};
	struct i2sWrite_t {													//miejsce zapisu dźwięku w i2sBuffer
		int16_t *pI2sHalf = nullptr;									//zapisywana połowa i2sBuffer; nullptr = żadna
		size_t i2sHalfUsed = 0;											//ile próbek już w niej jest (L i R osobno)
		uint8_t i2sReadyHalves = 0;										//ile połów oddano od prepareI2s() - DMA startuje po dwóch
	};
	struct workingVariables_t {											//stan pracy tasków
		uint8_t createdTaskCount = 0;									//ile z TASK_COUNT tasków powstało (brak pamięci = mniej); na tyle czeka
																		//stopTasks()
		bool isFileReading = false;										//plik otwarty, fileReadTask go czyta; używa tylko audioDecodeTask
		volatile bool isPaused = false;									//true = pauza: audioDecodeTask zamiast pliku gra zera; pisze togglePause()
		volatile playerCommand_t command = COMMAND_NONE;				//polecenie klawisza; piszą metody klawiszy (task menu), wykonuje i zeruje
																		//audioDecodeTask
		volatile bool stopRequest = false;								//true = oba taski mają się zakończyć (wyjście z menu)
		volatile FRESULT fileReadResult = FR_OK;						//powód przerwania odczytu; pisze fileReadTask, czyta audioDecodeTask
	};
	//Każdy semafor to dwa pola:
	//xxxSemaphore - uchwyt (wskaźnik); tylko jego podaje się do xSemaphoreTake() / xSemaphoreGive()
	//xxxSemaphoreMemory - pamięć, w której FreeRTOS trzyma ten semafor (licznik, czekające taski); używana raz, przy tworzeniu.
	//PO CO własna pamięć: bez niej FreeRTOS brałby ją ze sterty i utworzenie semafora mogłoby się nie udać
	struct semaphores_t {
		SemaphoreHandle_t fileReadStartSemaphore;						//audioDecodeTask -> fileReadTask: plik otwarty, zacznij czytać
		SemaphoreHandle_t fileReadDoneSemaphore;						//fileReadTask -> audioDecodeTask: skończyłem, plik można zamknąć
		SemaphoreHandle_t tasksEndedSemaphore;							//licznik zakończonych tasków - czeka na niego stopTasks()
		StaticSemaphore_t fileReadStartSemaphoreMemory;
		StaticSemaphore_t fileReadDoneSemaphoreMemory;
		StaticSemaphore_t tasksEndedSemaphoreMemory;
	};
};

#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_ENUMS_STRUCTS_H_ */
