/*
 * device_fatfs_enums_structs.h
 *
 *  Created on: Dec 29, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_FATFS_ENUMS_STRUCTS_H_
#define INC_SILELIS_CODE_DEVICE_FATFS_ENUMS_STRUCTS_H_

#include "fatfs.h"
#include "FreeRTOS.h"
#include "semphr.h"
#include <stdint.h>

//Enumy i struktury klasy fatfsMedia - osobno, żeby deklaracja klasy była krótka. fatfsMedia po nich dziedziczy,
//więc są jej częścią. Same definicje typów: nie zajmują pamięci, nie tworzyć obiektu tej klasy.
class fatfsMediaTypes {
public:
	enum mediaSource_t : uint8_t {
		MEDIA_USB = 0,
		MEDIA_SD,
		MEDIA_COUNT
	};
	enum mediaState_t : uint8_t {
		MEDIA_STATE_NO_MEDIA = 0,							//brak nośnika
		MEDIA_STATE_INSERTED,								//nośnik wykryty (USB podłączone / karta włożona), jeszcze niezamontowany
		MEDIA_STATE_MOUNTED,								//f_mount OK, katalogi jeszcze nieprzeskanowane
		MEDIA_STATE_SCANNING,								//task skanujący w trakcie liczenia katalogów / plików
		MEDIA_STATE_SCANNED,								//totalAudioDirs policzone - można wybierać katalogi po indeksie
		MEDIA_STATE_REMOVED,								//nieużywany: po wyjęciu nośnika clearData() ustawia od razu MEDIA_STATE_NO_MEDIA
		MEDIA_STATE_ERROR									//nośnik obecny, ale błąd FatFs (lastIoError)
	};
	struct resumePoint_t {									//punkt wznowienia - skąd wznowić granie; ważny tylko, dopóki nośnik siedzi w gnieździe:
															//wyjście z menu USB / SD - zostaje, wyjęcie nośnika - zerowany (clearData), ponowne
															//włożenie - granie od początku; power off / on - przez NVS (KONTEKST_NVS pkt 7); do
															//zrobienia: NVS. Zapis: saveResumePoint() (odtwarzacz)
		volatile uint32_t serialNumber = 0;					//numer seryjny wolumenu WŁOŻONEGO nośnika (f_getlabel po f_mount); punkt z NVS
															//przyjmowany tylko przy równym numerze; 0 = brak nośnika / punktu
		volatile uint64_t fileOffset = 0;					//bajt w pliku (exFAT - 64 bit; odczyt 64 bit na M7 nie jest atomowy); MP3/AAC: ponowna
															//synchronizacja ramki, WAV: wyrównanie do bloku
		volatile uint64_t fileSize = 0;						//kontrola: plik pod filePath ma ten sam rozmiar (f_stat) - inaczej (podmieniony plik)
															//granie od początku
		char filePath[256] = "";							//pełna ścieżka ostatnio granego pliku - wznowienie od razu f_open() bez skanu; bez
															//volatile (FatFs przyjmuje char*); ścieżka dłuższa - plik pomijany TĄ SAMĄ regułą co przy
															//skanie
		volatile uint16_t dirIdx = 0;						//numer katalogu i pliku pod filePath: następny / poprzedni liczą się od niego
		volatile uint16_t fileIdx = 0;
		volatile uint32_t playedSamples = 0;				//ile próbek na kanał już zagrano (czas utworu)
	};
	struct audioFilesCount_t {								//wynik skanu: ile plików audio jest na nośniku (osobno w każdym nośniku -
															//storageMedia::audioFiles); lista rozszerzeń: audioFilesPlayerDecoderSwitch::extension
		volatile uint16_t totalAudioDirs = 0;				//liczba katalogów z co najmniej 1 plikiem audio - nawigacja po indeksie katalogu (0 …
															//totalAudioDirs-1); zapis tylko task skanu, zerowane w clearData()
		volatile uint16_t totalAudioFiles = 0;				//liczba plików audio na całym nośniku; zapis tylko task skanu, zerowane w clearData()
	};
	struct storageMedia {									//dane nośnika - podgląd tylko do odczytu: radioStruct.audioDevices.mp3Player.pStorage[];
															//zapis tylko klasa
		char label[24] = "";								//etykieta WŁOŻONEGO nośnika (f_getlabel po f_mount; exFAT - bufor 24 znaki, FAT - 12) -
															//do logów, NIE w resumePoint_t (rozmiar ramki I2C do NVS); czyszczona przy wyjęciu
		resumePoint_t resume;								//punkt wznowienia tego nośnika (numer seryjny włożonego nośnika + miejsce wznowienia; NVS
															//- KONTEKST_NVS pkt 7, 8)
		audioFilesCount_t audioFiles;						//wynik skanu tego nośnika (totalAudioDirs, totalAudioFiles)
		volatile mediaState_t state = MEDIA_STATE_NO_MEDIA;	//zapis tylko mediaScanTask, odczyt dowolny task
		volatile FRESULT lastIoError = FR_OK;				//ostatni błąd f_read / f_write / f_opendir... zgłoszony przez reportIoError(); obsługuje
															//mediaDetectTask
		bool isAudioReady(void) const { return (state == MEDIA_STATE_SCANNED) && (audioFiles.totalAudioFiles > 0); }
															//true = nośnik przeskanowany i ma co najmniej 1 plik audio (opis: device_fatfs.cpp)
	};

protected:													//tylko dla fatfsMedia
	static const uint8_t maxScanDepth = 8;					//poziomy katalogów razem z głównym; głębsze pomijane
	struct semaphores_t {
		SemaphoreHandle_t ioMutex = nullptr;				//jeden użytkownik nośnika naraz (skan / wykrywanie SD / odtwarzacz)
		SemaphoreHandle_t walkMutex = nullptr;				//pola struktury scan_t: skan albo szukanie pliku, nie naraz
		SemaphoreHandle_t playerWakeSemaphore = nullptr;	//wakePlayer() -> waitForWake()
	};
	struct audioFileSearch_t {								//czego szuka walkAudioFiles()
		uint16_t dirIdx;									//katalog z muzyką (od 0)
		uint16_t fileIdx;									//plik w katalogu (od 0)
		char *pPath;										//wynik: ścieżka pliku
		size_t pathSize;
		uint16_t *pFilesInDir;								//wynik: ile plików ma katalog, gdy fileIdx w nim nie ma; nullptr = zbędne
	};
	struct workingVariables_t {
		volatile bool mediaPresent = false;					//zapis tylko mediaDetectTask
		volatile uint32_t changeId = 0;						//+1 przy każdym włożeniu / wyjęciu; zapis tylko mediaDetectTask
		volatile uint32_t handledChangeId = 0;				//changeId nośnika, który obsługuje mediaScanTask; czyta też task odtwarzacza
		volatile bool isSearchCancelled = false;			//true = szukanie pliku ma się przerwać (cancelSearch()); skanu nie dotyczy
		bool isFileOpen = false;
		uint32_t fileChangeId = 0;							//changeId nośnika, z którego otwarto plik
	};
	struct scan_t {											//robocze skanu - w obiekcie (static), nie na stosie taska
		DIR scanDirs[maxScanDepth];
		uint16_t scanPathLength[maxScanDepth];
		FILINFO scanFileInfo;
		char scanPath[256];
	};
	struct mediaConfig_t {									//stałe nośnika - wpisuje konstruktor
		mediaSource_t source;
		const char *name;									//do logów: "USB" / "SD"
		const char *pDrivePath;								//SDPath / USBHPath (fatfs.c), np. "0:/"
		FATFS *pFileSystem;									//system plików nośnika; leży w fileSystemMemory (device_fatfs.cpp) - bez cache
		FIL *pAudioFile;									//plik otwarty przez openFile(); leży w audioFileMemory (device_fatfs.cpp) - bez cache
	};
};

#endif /* INC_SILELIS_CODE_DEVICE_FATFS_ENUMS_STRUCTS_H_ */
