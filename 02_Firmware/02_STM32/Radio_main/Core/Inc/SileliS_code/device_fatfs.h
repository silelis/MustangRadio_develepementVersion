/*
 * device_fatfs.h
 *
 * Obsługa systemu plików FatFs na STM32 - nośniki USB (pendrive, USB Host MSC)
 * i karta SD (SDMMC). Konfiguracja FatFs / USB Host / SDMMC z CubeMX:
 * FATFS/App/fatfs.h (SDPath, USBHPath, SDFatFS, USBHFatFS), USB_HOST/App/usb_host.h.
 */
#ifndef INC_SILELIS_CODE_DEVICE_FATFS_H_
#define INC_SILELIS_CODE_DEVICE_FATFS_H_

#include "fatfs.h"		//ff.h, ff_gen_drv.h, sd_diskio.h, usbh_diskio.h + ścieżki/obiekty dysków SD i USB (CubeMX)
#include "usb_host.h"	//ApplicationTypeDef / Appli_state - stan hosta USB (pendrive gotowy do zamontowania)
#include "hwConfigFile.h"	//MEDIA_DETECT_PERIOD_MS, MEDIA_DETECT_DEBOUNCE_MS
#include "FreeRTOS.h"
#include "semphr.h"		//ioMutex - dostęp do nośnika
#include <stdint.h>

/********************************************************************
 * fatfsMedia - nośnik z systemem plików FatFs, klasa bazowa dla USB
 * (pendrive) i SD (karta). Pochodne różnią się tylko wykrywaniem
 * nośnika (isMediaPresent). Obiekty statyczne tworzone przy starcie
 * radia - initTaskFunctions() (tasksFunctions.cpp); odtwarzacz
 * (audioFilesPlayer, menu USB / SD) dostaje wskaźnik z getDevice(), nie
 * tworzy ich.
 * Dane nośnika (storageMedia) - podgląd tylko do odczytu:
 * radioStruct.audioDevices.mp3Player.pStorage[] (jak pExecutableButtonsArray).
 * Klasa wykrywa, montuje i skanuje nośnik oraz podaje ścieżkę pliku po
 * indeksie. Wznowienie grania (resume) - do zrobienia, KONTEKST_MP3.md 9.2 A.
 *******************************************************************/
class fatfsMedia {
public:
	enum mediaSource_t : uint8_t {
		MEDIA_USB = 0,
		MEDIA_SD,
		MEDIA_COUNT
	};
	enum mediaState_t : uint8_t {
		MEDIA_STATE_NO_MEDIA = 0,	//brak nośnika
		MEDIA_STATE_INSERTED,		//nośnik wykryty (USB podłączone / karta włożona), jeszcze niezamontowany
		MEDIA_STATE_MOUNTED,		//f_mount OK, katalogi jeszcze nieprzeskanowane
		MEDIA_STATE_SCANNING,		//task skanujący w trakcie liczenia katalogów / plików
		MEDIA_STATE_SCANNED,		//totalAudioDirs policzone - można wybierać katalogi po indeksie
		MEDIA_STATE_REMOVED,		//nieużywany: po wyjęciu nośnika clearData() ustawia od razu MEDIA_STATE_NO_MEDIA
		MEDIA_STATE_ERROR			//nośnik obecny, ale błąd FatFs (lastIoError)
	};
	struct resumePoint_t {	//punkt wznowienia - skąd wznowić granie; ważny tylko, dopóki nośnik siedzi w gnieździe: wyjście z menu USB / SD - zostaje, wyjęcie nośnika - zerowany (clearData), ponowne włożenie - granie od początku; power off / on - przez NVS (KONTEKST_NVS pkt 7); do zrobienia: zapis przez odtwarzacz, NVS, blokada na spójność pól
		volatile uint32_t serialNumber = 0;	//numer seryjny wolumenu WŁOŻONEGO nośnika (f_getlabel po f_mount); punkt z NVS przyjmowany tylko przy równym numerze; 0 = brak nośnika / punktu
		volatile uint64_t fileOffset = 0;	//bajt w pliku (exFAT - 64 bit; odczyt 64 bit na M7 nie jest atomowy); MP3/AAC: ponowna synchronizacja ramki, WAV: wyrównanie do bloku
		volatile uint64_t fileSize = 0;		//kontrola: plik pod filePath ma ten sam rozmiar (f_stat) - inaczej (podmieniony plik) granie od początku
		char filePath[256] = "";			//pełna ścieżka ostatnio granego pliku - wznowienie od razu f_open() bez skanu; bez volatile (FatFs przyjmuje char*); ścieżka dłuższa - plik pomijany TĄ SAMĄ regułą co przy skanie
	};
	struct audioFilesCount_t {	//wynik skanu: ile plików audio jest na nośniku (osobno w każdym nośniku - storageMedia::audioFiles); lista rozszerzeń: audioFilesPlayerDecoder::extension
		volatile uint16_t totalAudioDirs = 0;	//liczba katalogów z co najmniej 1 plikiem audio - nawigacja po indeksie katalogu (0 … totalAudioDirs-1); zapis tylko task skanu, zerowane w clearData()
		volatile uint16_t totalAudioFiles = 0;	//liczba plików audio na całym nośniku; zapis tylko task skanu, zerowane w clearData()
	};
	struct storageMedia {	//dane nośnika - podgląd tylko do odczytu: radioStruct.audioDevices.mp3Player.pStorage[]; zapis tylko klasa
		char label[24] = "";	//etykieta WŁOŻONEGO nośnika (f_getlabel po f_mount; exFAT - bufor 24 znaki, FAT - 12) - do logów, NIE w resumePoint_t (rozmiar ramki I2C do NVS); czyszczona przy wyjęciu
		resumePoint_t resume;	//punkt wznowienia tego nośnika (numer seryjny włożonego nośnika + miejsce wznowienia; NVS - KONTEKST_NVS pkt 7, 8)
		audioFilesCount_t audioFiles;	//wynik skanu tego nośnika (totalAudioDirs, totalAudioFiles)
		volatile mediaState_t state = MEDIA_STATE_NO_MEDIA;	//zapis tylko mediaScanTask, odczyt dowolny task
		volatile FRESULT lastIoError = FR_OK;	//ostatni błąd f_read / f_write / f_opendir... zgłoszony przez reportIoError(); obsługuje mediaDetectTask
		bool isAudioReady(void) const { return (state == MEDIA_STATE_SCANNED) && (audioFiles.totalAudioFiles > 0); }	//true = nośnik przeskanowany i ma co najmniej 1 plik audio (opis: device_fatfs.cpp)
	};

	fatfsMedia(mediaSource_t source, const char *name, FATFS *pFileSystem, const char *pDrivePath);	//wpisuje &data do radioStruct.audioDevices.mp3Player.pStorage[source]
	virtual ~fatfsMedia() = default;
	static fatfsMedia *getDevice(mediaSource_t source);	//obiekt nośnika USB / SD; nullptr = jeszcze nieutworzony
	virtual bool isMediaPresent(void) = 0;	//true = nośnik obecny (wołać tylko z mediaDetectTask - SD ma stan eliminacji drgań)
	bool detectChange(void);				//tylko mediaDetectTask: obecność + zgłoszone błędy; true = obudzić mediaScanTask (stanu nie zapisuje)
	bool processNextStep(void);				//tylko mediaScanTask: jeden krok (sprzątanie / montowanie / skan); true = stan się zmienił, wołać ponownie
	virtual bool lockIo(void);				//przed KAŻDYM wywołaniem FatFs na tym nośniku; false = nośnik niedostępny - FatFs nie wołać, unlockIo() nie wołać
	virtual void unlockIo(void);			//po wywołaniu FatFs, tylko gdy lockIo() zwróciło true
	const storageMedia &getData(void) const { return data; }	//podgląd danych (tylko odczyt)
	void reportIoError(FRESULT result);		//zgłoszenie wyniku operacji FatFs (dowolny task); != FR_OK -> obsłuży mediaDetectTask
	mediaState_t getState(void) const { return data.state; }
	FRESULT getLastIoError(void) const { return data.lastIoError; }
	mediaSource_t getSource(void) const { return source; }
	const char *getName(void) const { return name; }
	const char *getStateName(void) const;	//nazwa stanu do logów
	void wakePlayer(void);					//budzi odtwarzacz: zmienił się stan nośnika albo ESP32, albo jest polecenie
	void waitForWake(void);					//tylko task dekodera: śpi do wakePlayer()
	FRESULT getFilePath(uint16_t dirIdx, uint16_t fileIdx, char *pPath, size_t pathSize);	//pełna ścieżka pliku (katalog, plik - od 0); tylko po skanie
	//odczyt pliku - jeden plik naraz, wszystkie cztery metody tylko z jednego taska (task odczytu odtwarzacza)
	FRESULT openFile(const char *pPath, uint64_t *pFileSize);	//poprzedni plik zamyka
	FRESULT readFile(uint8_t *pBuffer, size_t size, size_t *pBytesRead);	//FR_OK i *pBytesRead < size = koniec pliku
	FRESULT seekFile(uint64_t offset);
	void closeFile(void);

protected:
	SemaphoreHandle_t ioMutex = nullptr;	//jeden użytkownik nośnika naraz (skan / wykrywanie SD / odtwarzacz)

private:
	static_assert(_FS_LOCK == 0, "CubeMX: FATFS _FS_LOCK = 0 - tablica blokad FatFs jest wspolna dla USB i SD, bez ochrony miedzy taskami");
	static const uint8_t maxScanDepth = 8;	//poziomy katalogów razem z głównym; głębsze pomijane

	void clearData(void);	//odmontowanie + czyszczenie danych nośnika po wyjęciu
	FRESULT mount(void);	//f_mount + etykieta i numer seryjny
	struct audioFileSearch_t {	//czego szuka walkAudioFiles()
		uint16_t dirIdx;	//katalog z muzyką (od 0)
		uint16_t fileIdx;	//plik w katalogu (od 0)
		char *pPath;		//wynik: ścieżka pliku
		size_t pathSize;
	};
	FRESULT scanAudioFiles(void);	//liczy katalogi i pliki audio
	FRESULT walkAudioFiles(const audioFileSearch_t *pSearch);	//przejście katalogów: nullptr = skan (liczniki), inaczej szukanie; wołać z zajętym walkMutex
	bool lockFile(void);	//lockIo() + ten sam nośnik co przy openFile()
	FRESULT checkFileResult(FRESULT result);	//zgłasza błąd nośnika z odczytu pliku
	bool isChangePending(void) const { return changeId != handledChangeId; }	//true = nośnik wyjęty / włożony ponownie od rozpoczęcia obsługi
	static bool isAudioFile(const char *fileName);	//rozszerzenie z audioFilesPlayerDecoder::extension, wielkość liter bez znaczenia
	static fatfsMedia *pDevices[MEDIA_COUNT];	//obiekty nośników - wpisuje konstruktor, odczyt: getDevice()

	volatile bool mediaPresent = false;	//zapis tylko mediaDetectTask
	volatile uint32_t changeId = 0;		//+1 przy każdym włożeniu / wyjęciu; zapis tylko mediaDetectTask
	volatile uint32_t handledChangeId = 0;	//changeId nośnika, który obsługuje mediaScanTask; czyta też task odtwarzacza
	SemaphoreHandle_t walkMutex = nullptr;	//pola robocze scan... niżej: skan albo szukanie pliku, nie naraz
	SemaphoreHandle_t playerWakeSemaphore = nullptr;	//wakePlayer() -> waitForWake()
	DIR scanDirs[maxScanDepth];		//robocze skanu - w obiekcie (static), nie na stosie taska
	uint16_t scanPathLength[maxScanDepth];
	FILINFO scanFileInfo;
	char scanPath[256];
	FIL &audioFile;					//plik otwarty przez openFile(); leży w audioFileMemory (device_fatfs.cpp) - bez cache
	bool isFileOpen = false;
	uint32_t fileChangeId = 0;		//changeId nośnika, z którego otwarto plik
	const mediaSource_t source;
	const char *const name;			//do logów: "USB" / "SD"
	FATFS *const pFileSystem;		//SDFatFS / USBHFatFS (fatfs.c)
	const char *const pDrivePath;	//SDPath / USBHPath (fatfs.c), np. "0:/"
	storageMedia data;
};

class usbMedia : public fatfsMedia {
public:
	usbMedia(void);
	bool isMediaPresent(void) override;	//Appli_state == APPLICATION_READY (pendrive wyenumerowany, klasa MSC gotowa)
	bool lockIo(void) override;			//+ wstrzymanie taska USB Host (nie zwolni danych MSC w trakcie odczytu)
	void unlockIo(void) override;
};

class sdCardMedia : public fatfsMedia {
public:
	sdCardMedia(void);
	bool isMediaPresent(void) override;	//komendy SD (BSP_SD_Init / CMD13), bez pinu detekcji + eliminacja drgań
private:
	static const uint8_t debounceSamples = MEDIA_DETECT_DEBOUNCE_MS / MEDIA_DETECT_PERIOD_MS;	//tyle kolejnych jednakowych odczytów zmienia stan (500 / 250 = 2)
	static_assert(debounceSamples >= 1, "MEDIA_DETECT_DEBOUNCE_MS musi byc >= MEDIA_DETECT_PERIOD_MS");
	bool stablePresent = false;
	uint8_t changeCounter = 0;
};

#endif /* INC_SILELIS_CODE_DEVICE_FATFS_H_ */
