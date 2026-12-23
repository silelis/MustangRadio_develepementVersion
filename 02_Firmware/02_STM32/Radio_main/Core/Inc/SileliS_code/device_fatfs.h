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
 * (audioFilesPlayer, menu USB / SD) dostaje referencję, nie tworzy ich.
 * Dane nośnika (storageMedia) - podgląd tylko do odczytu:
 * radioStruct.audioDevices.mp3Player.pStorage[] (jak pExecutableButtonsArray).
 * Krok 1 (KONTEKST_MP3.md 9.4): wykrywanie (NO_MEDIA / INSERTED / ERROR)
 * i czyszczenie danych; montowanie, skanowanie, punkt wznowienia - kolejne kroki.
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
		MEDIA_STATE_REMOVED,		//wyjęty bez odmontowania - do sprzątnięcia (zatrzymać odtwarzanie, f_mount(NULL)), punkt wznowienia zachowany
		MEDIA_STATE_ERROR			//nośnik obecny, ale błąd FatFs (lastIoError)
	};
	struct resumePoint_t {	//punkt wznowienia - skąd wznowić granie; w RAM tylko przy włożonym nośniku: włożenie - odczyt z NVS, wyjście z urządzenia / power off - zapis do NVS, wyjęcie nośnika - zapis do NVS, potem skasowanie (clearData); NVS w kilku blobach (KONTEKST_NVS pkt 7, 8); zapis: odtwarzacz (przyszły), spójność pól - blokada (dodać z odtwarzaczem)
		volatile uint32_t serialNumber = 0;	//numer seryjny wolumenu WŁOŻONEGO nośnika (f_getlabel po f_mount - wpisany od razu, przed odczytem NVS); odpowiedź NVS przepisywana do resume tylko przy równym numerze - inaczej punkt pusty; 0 = brak nośnika / punktu
		volatile uint64_t fileOffset = 0;	//bajt w pliku (exFAT - 64 bit; odczyt 64 bit na M7 nie jest atomowy); MP3/AAC: ponowna synchronizacja ramki, WAV: wyrównanie do bloku
		volatile uint64_t fileSize = 0;		//kontrola: plik pod filePath ma ten sam rozmiar (f_stat) - inaczej (podmieniony plik) granie od początku
		char filePath[256] = "";			//pełna ścieżka ostatnio granego pliku - wznowienie od razu f_open() bez skanu; bez volatile (FatFs przyjmuje char*); ścieżka dłuższa - plik pomijany TĄ SAMĄ regułą co przy skanie
	};
	struct supportedAudioFiles {	//obsługiwane pliki audio: lista rozszerzeń (static - wspólna dla nośników, podgląd: radioStruct.audioDevices.mp3Player.pStorage[]->audioFiles.extension) + wynik skanu (osobno w każdym nośniku - storageMedia::audioFiles)
		static constexpr uint8_t count = 3;
		static constexpr char extension[count][5] = { "mp3", "aac", "wav" };	//rozszerzenia bez kropki; [5] - zmieszczą się "flac", "opus" (KONTEKST_MP3.md 9.5); lista rośnie z dekoderami; C++17: static constexpr = inline - bez definicji w .cpp
		volatile uint16_t totalAudioDirs = 0;	//liczba katalogów z co najmniej 1 plikiem audio - nawigacja po indeksie katalogu (0 … totalAudioDirs-1); zapis tylko task skanu, zerowane w clearData()
		volatile uint16_t totalAudioFiles = 0;	//liczba plików audio na całym nośniku; zapis tylko task skanu, zerowane w clearData()
	};
	struct storageMedia {	//dane nośnika - podgląd tylko do odczytu: radioStruct.audioDevices.mp3Player.pStorage[]; zapis tylko klasa
		char label[24] = "";	//etykieta WŁOŻONEGO nośnika (f_getlabel po f_mount - krok 2; exFAT - bufor 24 znaki, FAT - 12) - do logów, NIE w resumePoint_t (rozmiar ramki I2C do NVS); czyszczona przy wyjęciu
		resumePoint_t resume;	//punkt wznowienia tego nośnika (numer seryjny włożonego nośnika + miejsce wznowienia; NVS - KONTEKST_NVS pkt 7, 8)
		supportedAudioFiles audioFiles;	//wynik skanu tego nośnika (totalAudioDirs, totalAudioFiles) + dostęp do wspólnej listy rozszerzeń
		volatile mediaState_t state = MEDIA_STATE_NO_MEDIA;	//zapis tylko mediaScanTask, odczyt dowolny task
		volatile FRESULT lastIoError = FR_OK;	//ostatni błąd f_read / f_write / f_opendir... zgłoszony przez reportIoError(); obsługuje mediaDetectTask
		bool isAudioReady(void) const { return (state == MEDIA_STATE_SCANNED) && (audioFiles.totalAudioFiles > 0); }	//true = nośnik przeskanowany i ma co najmniej 1 plik audio (opis: device_fatfs.cpp)
	};

	fatfsMedia(mediaSource_t source, const char *name, FATFS *pFileSystem, const char *pDrivePath);	//wpisuje &data do radioStruct.audioDevices.mp3Player.pStorage[source]
	virtual ~fatfsMedia() = default;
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

protected:
	SemaphoreHandle_t ioMutex = nullptr;	//jeden użytkownik nośnika naraz (skan / wykrywanie SD / przyszły odtwarzacz)

private:
	static_assert(_FS_LOCK == 0, "CubeMX: FATFS _FS_LOCK = 0 - tablica blokad FatFs jest wspolna dla USB i SD, bez ochrony miedzy taskami");
	static const uint8_t maxScanDepth = 8;	//poziomy katalogów razem z głównym; głębsze pomijane

	void clearData(void);	//odmontowanie + czyszczenie danych nośnika po wyjęciu
	FRESULT mount(void);	//f_mount + etykieta i numer seryjny
	FRESULT scanAudioFiles(void);	//liczy katalogi i pliki audio
	bool isChangePending(void) const { return changeId != handledChangeId; }	//true = nośnik wyjęty / włożony ponownie od rozpoczęcia obsługi
	static bool isAudioFile(const char *fileName);	//rozszerzenie z supportedAudioFiles, wielkość liter bez znaczenia

	volatile bool mediaPresent = false;	//zapis tylko mediaDetectTask
	volatile uint32_t changeId = 0;		//+1 przy każdym włożeniu / wyjęciu; zapis tylko mediaDetectTask
	uint32_t handledChangeId = 0;		//changeId nośnika, który obsługuje mediaScanTask
	DIR scanDirs[maxScanDepth];		//robocze skanu - w obiekcie (static), nie na stosie taska
	uint16_t scanPathLength[maxScanDepth];
	FILINFO scanFileInfo;
	char scanPath[256];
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
