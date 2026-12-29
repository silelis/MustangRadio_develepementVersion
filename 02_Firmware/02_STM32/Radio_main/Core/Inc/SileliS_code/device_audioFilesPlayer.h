/*
 * device_audioFilesPlayer.h
 *
 *  Created on: Dec 27, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_H_

#include <SileliS_code/device_fatfs.h>	//fatfsMedia::storageMedia - dane nośników USB / SD
#include <SileliS_code/CircularBuffer_threadSafe.h>
#include <SileliS_code/device_audioFilesPlayer_decoder.h>
#include "task.h"

//todo: tylko do developmentu. W Release nie ma tego nigdy (brak symbolu DEBUG).
#ifdef DEBUG
#define AUDIO_DECODE_TIME_MEASURE	//pomiar czasu dekodowania (log na końcu pliku); zakomentować po sprawdzeniu wszystkich kodeków
#define TEST_FILE_CRC32				//test odczytu: log sumy kontrolnej pliku przed jego graniem. USUNĄĆ razem z kodem po sprawdzeniu SD i USB
#endif

//Odtwarzacz plików audio z USB / SD (KONTEKST_MP3.md 9.2 B). Obiekt istnieje tylko w menu USB / SD (Init -> DestroyInit);
//dane audioFilesMedia leżą w radioStruct.audioDevices.mp3Player - istnieją zawsze.
class audioFilesPlayer {
public:
	enum stm32I2sPinsState_t : uint8_t {	//stan pinów I2S STM32 (PA4 / PA5 / PA7); stan pinów ESP32: radioStruct.audioDevices.bluetooth.highZstateState
		STM32_I2S_PINS_HIGH_Z = 0,			//szyna wolna (tak jest też po resecie)
		STM32_I2S_PINS_ACTIVE				//STM32 nadaje na I2S
	};

	enum audioFormat_t : uint8_t {	//format rozpoznany po danych pliku; nowy kodek = nowa wartość
		AUDIO_FORMAT_UNKNOWN = 0,
		AUDIO_FORMAT_MP3
	};

	struct audioFilesMedia {
		struct nowPlaying_t {	//co gra teraz - podgląd (wyświetlacz, debugger); zapis tylko audioDecodeTask
			volatile audioFormat_t format = AUDIO_FORMAT_UNKNOWN;	//UNKNOWN = nic nie gra; reszta pól to wtedy ostatni plik
			volatile uint32_t sampleRate = 0;	//[Hz]; częstotliwość pliku = ustawiona w I2S (prepareI2s())
			volatile uint8_t channels = 0;		//1 = mono, 2 = stereo (w pliku)
			volatile uint16_t bitrate = 0;		//[kbit/s], ostatnia ramka
			volatile uint32_t frameCount = 0;	//zagrane ramki tego pliku
			volatile uint32_t underrunCount = 0;	//ile razy zabrakło danych i DMA zagrało ciszę (ma być 0)
#ifdef AUDIO_DECODE_TIME_MEASURE
			volatile uint32_t decodeLoad = 0;		//[%] czas dekodowania / czas trwania dźwięku, średnia pliku; > 100 = dekoder nie nadąża
			volatile uint32_t decodeTimeMaxUs = 0;	//[us] najdłużej dekodowana ramka pliku
#endif
			volatile uint16_t dirIdx = 0;		//katalog, 0 … totalAudioDirs-1
			volatile uint16_t fileIdx = 0;		//plik w katalogu, od 0
			char filePath[256] = "";			//pełna ścieżka
		};
		const fatfsMedia::storageMedia *pStorage[fatfsMedia::MEDIA_COUNT] = { nullptr, nullptr };	//dane nośników (tylko odczyt) - ustawiane w konstruktorze fatfsMedia; indeks fatfsMedia::MEDIA_USB / MEDIA_SD
		stm32I2sPinsState_t stm32I2sPinsState = STM32_I2S_PINS_HIGH_Z;	//po starcie high-Z; zmieniają tylko metody i2sOn() / i2sOff()
		bool audioPlayRandom = false;									//false - po kolei, true - losowo; przetrwa wyjście z menu
		nowPlaying_t nowPlaying;
	};

	audioFilesPlayer(audioFilesMedia *pMedia, fatfsMedia *pStorageDevice);	//pMedia - radioStruct.audioDevices.mp3Player; pStorageDevice - fatfsMedia::getDevice()
	~audioFilesPlayer();						//kończy taski, potem i2sOff() - piny I2S zawsze wracają do high-Z
	bool isReady(void) const { return createdTaskCount == TASK_COUNT; }	//false = brak pamięci na taski, obiekt usunąć

private:
	enum playResult_t : uint8_t {	//czym skończyło się granie pliku
		PLAY_FILE_END = 0,			//zagrany do końca
		PLAY_FILE_FAILED,			//nie do zagrania - następny plik
		PLAY_STOPPED				//wyjście z menu albo błąd DMA I2S
	};
	struct fileData_t {				//dane pliku gotowe dla dekodera - ciągły kawałek fileBuffer
		const uint8_t *pData = nullptr;	//pierwszy niezużyty bajt
		size_t size = 0;			//ile bajtów od pData
		bool isLast = false;		//true = dalej już nic nie ma (koniec pliku)
		uint8_t nextHalf = 0;		//którą połowę fileBuffer pobrać następną
		uint8_t heldHalves = 0;		//ile połów dekoder pobrał i jeszcze nie oddał
	};

	static constexpr size_t I2S_BUFFER_HALF_SIZE = 8192;	//[B]; 2048 próbek stereo 16 bit = 46 ms przy 44,1 kHz
	static constexpr size_t FILE_BUFFER_HALF_SIZE = 16384;	//[B]; ok. 0,4 s MP3 320 kbit/s
	static constexpr size_t FILE_BUFFER_RESERVE = 4096;		//[B] przed pierwszą połową: końcówka ramki z granicy 2 -> 1
	static constexpr uint8_t TASK_COUNT = 2;				//fileReadTask + audioDecodeTask

	bool i2sOn(void);	//piny -> I2S1; tylko przy łączu UP i pinach I2S ESP32 w high-Z (inaczej log, false)
	void i2sOff(void);	//stop DMA i I2S1, piny -> high-Z
	bool i2sSetSampleRate(uint32_t sampleRate);	//8000 - 96000 Hz; po i2sOn(), przed startem DMA
	bool i2sStartDma(void);	//start dźwięku; wcześniej zapełnić obie połowy i2sBuffer
	void i2sStopDma(void);	//stop dźwięku, piny zostają I2S
	uint8_t *waitForI2sFreeHalf(void);	//wolna połowa i2sBuffer; nullptr = stop albo błąd DMA

	bool startFileReading(const char *pPath, uint64_t offset, uint64_t *pFileSize);	//otwiera plik i budzi fileReadTask
	void stopFileReading(void);	//zatrzymuje fileReadTask i zamyka plik
	void fileReadTask(void);	//task 1: plik z karty -> fileBuffer
	void audioDecodeTask(void);	//task 2: fileBuffer -> dekoder -> i2sBuffer
	void stopTasks(void);		//kończy oba taski (destruktor)

	//wszystkie poniższe: tylko audioDecodeTask
	bool isMediaReady(void) const;	//karta włożona, przeskanowana i ma pliki audio
	FRESULT selectFile(void);		//który plik gra teraz -> filePath
	playResult_t playFile(const char *pPath);	//cały plik: otwarcie, granie, zamknięcie
#ifdef TEST_FILE_CRC32
	void logFileCrc32(const char *pPath);	//TEST CRC32 - USUNĄĆ po sprawdzeniu SD i USB
#endif
	playResult_t decodeFile(audioFilesPlayerDecoder *pDecoder, int16_t *pPcm);	//pętla: ramka -> I2S
	bool loadFileData(size_t minSize);		//co najmniej minSize ciągłych bajtów w fileData
	void consumeFileData(size_t size);		//zużyte bajty
	bool skipId3Tag(const char *pPath);		//omija blok ID3 (tytuł, wykonawca, obrazek okładki) - to nie jest dźwięk
	audioFormat_t detectFormat(void) const;
	audioFilesPlayerDecoder *createDecoder(audioFormat_t format) const;	//tylko playFile() - ona też usuwa dekoder
	static const char *getFormatName(audioFormat_t format);
	bool prepareI2s(uint32_t sampleRate);	//częstotliwość pliku; ta sama - DMA gra dalej
	static void convertMonoToStereo(int16_t *pPcm, size_t samples);
	bool writeStereoToI2s(const int16_t *pPcm, size_t samples);
	bool playI2sHalf(bool isFileEnd);		//oddaje połowę do zagrania, startuje DMA

	audioFilesMedia *pMedia;
	fatfsMedia *pStorageDevice;	//nośnik, z którego gra odtwarzacz (USB albo SD) - obiekt static, nie zwalniać
	CircularBuffer i2sBuffer;	//PCM 16 bit stereo: pisze task dekodera, czyta DMA
	CircularBuffer fileBuffer;	//skompresowane dane pliku: pisze fileReadTask, czyta audioDecodeTask

	//Każdy semafor to dwa pola:
	//xxxSemaphore - uchwyt (wskaźnik); tylko jego podaje się do xSemaphoreTake() / xSemaphoreGive()
	//xxxSemaphoreMemory - pamięć, w której FreeRTOS trzyma ten semafor (licznik, czekające taski); używana raz, przy tworzeniu.
	//PO CO własna pamięć: bez niej FreeRTOS brałby ją ze sterty i utworzenie semafora mogłoby się nie udać
	SemaphoreHandle_t fileReadStartSemaphore;	//audioDecodeTask -> fileReadTask: plik otwarty, zacznij czytać
	SemaphoreHandle_t fileReadDoneSemaphore;	//fileReadTask -> audioDecodeTask: skończyłem, plik można zamknąć
	SemaphoreHandle_t tasksEndedSemaphore;		//licznik zakończonych tasków - czeka na niego stopTasks()
	StaticSemaphore_t fileReadStartSemaphoreMemory;
	StaticSemaphore_t fileReadDoneSemaphoreMemory;
	StaticSemaphore_t tasksEndedSemaphoreMemory;

	uint8_t createdTaskCount = 0;		//ile z TASK_COUNT tasków powstało (brak pamięci = mniej); na tyle czeka stopTasks()
	bool isFileReading = false;			//plik otwarty, fileReadTask go czyta; używa tylko audioDecodeTask
	volatile bool stopRequest = false;	//true = oba taski mają się zakończyć (wyjście z menu)
	volatile FRESULT fileReadResult = FR_OK;	//powód przerwania odczytu; pisze fileReadTask, czyta audioDecodeTask

	//wszystkie poniższe: tylko audioDecodeTask
	fileData_t fileData;			//dane pliku dla dekodera
	int16_t *pI2sHalf = nullptr;	//zapisywana połowa i2sBuffer; nullptr = żadna
	size_t i2sHalfUsed = 0;			//ile próbek już w niej jest (L i R osobno)
	uint8_t i2sReadyHalves = 0;		//ile połów oddano od prepareI2s() - DMA startuje po dwóch
	static constexpr const char *TAG = "Audio files player log:";
};

#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_H_ */
