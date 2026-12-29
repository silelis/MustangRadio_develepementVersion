/*
 * device_fatfs.h
 *
 * Obsługa systemu plików FatFs na STM32 - nośniki USB (pendrive, USB Host MSC)
 * i karta SD (SDMMC). Konfiguracja FatFs / USB Host / SDMMC z CubeMX:
 * FATFS/App/fatfs.h (SDPath, USBHPath), USB_HOST/App/usb_host.h.
 */
#ifndef INC_SILELIS_CODE_DEVICE_FATFS_H_
#define INC_SILELIS_CODE_DEVICE_FATFS_H_

#include <SileliS_code/enums_structs/device_fatfs_enums_structs.h>	//typy klasy
#include "fatfs.h"													//ff.h, ff_gen_drv.h, sd_diskio.h, usbh_diskio.h + ścieżki/obiekty dysków SD i USB
																	//(CubeMX)
#include "usb_host.h"												//ApplicationTypeDef / Appli_state - stan hosta USB (pendrive gotowy do
																	//zamontowania)
#include "hwConfigFile.h"											//MEDIA_DETECT_PERIOD_MS, MEDIA_DETECT_DEBOUNCE_MS
#include "FreeRTOS.h"
#include "semphr.h"													//ioMutex - dostęp do nośnika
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
 * indeksie. Punkt wznowienia grania (resume) zapisuje odtwarzacz.
 *******************************************************************/
//Enumy i struktury: device_fatfs_enums_structs.h - są częścią klasy.
class fatfsMedia : public fatfsMediaTypes {
public:
	fatfsMedia(mediaSource_t source, const char *name, const char *pDrivePath);
																	//wpisuje &data do radioStruct.audioDevices.mp3Player.pStorage[source]
	virtual ~fatfsMedia() = default;
	static fatfsMedia *getDevice(mediaSource_t source);				//obiekt nośnika USB / SD; nullptr = jeszcze nieutworzony
	virtual bool isMediaPresent(void) = 0;							//true = nośnik obecny (wołać tylko z mediaDetectTask - SD ma stan eliminacji
																	//drgań)
	bool detectChange(void);										//tylko mediaDetectTask: obecność + zgłoszone błędy; true = obudzić mediaScanTask
																	//(stanu nie zapisuje)
	bool processNextStep(void);										//tylko mediaScanTask: jeden krok (sprzątanie / montowanie / skan); true = stan
																	//się zmienił, wołać ponownie
	virtual bool lockIo(void);										//przed KAŻDYM wywołaniem FatFs na tym nośniku; false = nośnik niedostępny - FatFs
																	//nie wołać, unlockIo() nie wołać
	virtual void unlockIo(void);									//po wywołaniu FatFs, tylko gdy lockIo() zwróciło true
	const storageMedia &getData(void) const { return data; }		//podgląd danych (tylko odczyt)
	void reportIoError(FRESULT result);								//zgłoszenie wyniku operacji FatFs (dowolny task); != FR_OK -> obsłuży
																	//mediaDetectTask
	mediaState_t getState(void) const { return data.state; }
	FRESULT getLastIoError(void) const { return data.lastIoError; }
	mediaSource_t getSource(void) const { return config.source; }
	const char *getName(void) const { return config.name; }
	const char *getStateName(void) const;							//nazwa stanu do logów
	void wakePlayer(void);											//budzi odtwarzacz: zmienił się stan nośnika albo ESP32, albo jest polecenie
	void waitForWake(void);											//tylko task dekodera: śpi do wakePlayer()
	FRESULT getFilePath(uint16_t dirIdx, uint16_t fileIdx, char *pPath, size_t pathSize);
																	//pełna ścieżka pliku (katalog, plik - od 0); tylko po skanie
	FRESULT countFilesInDir(uint16_t dirIdx, uint16_t *pFilesInDir);
																	//ile plików audio ma katalog (od 0); tylko po skanie
	void cancelSearch(bool isCancelled) { workingVariables.isSearchCancelled = isCancelled; }
																	//true = przerywa getFilePath() i countFilesInDir() (wyjście z menu; na dużej
																	//karcie trwają sekundy); false = szukanie znów dozwolone
	//odczyt pliku - jeden plik naraz, wszystkie cztery metody tylko z jednego taska (task odczytu odtwarzacza)
	FRESULT openFile(const char *pPath, uint64_t *pFileSize);		//poprzedni plik zamyka
	FRESULT readFile(uint8_t *pBuffer, size_t size, size_t *pBytesRead);
																	//FR_OK i *pBytesRead < size = koniec pliku
	FRESULT seekFile(uint64_t offset);
	void closeFile(void);
	bool isMediaChanged(void) const { return workingVariables.changeId != workingVariables.fileChangeId; }
																	//true = od otwarcia ostatniego pliku nośnik wyjęto (mógł już wrócić inny)
	void saveResumePoint(const resumePoint_t &point);				//skąd wznowić granie z tego nośnika; numer seryjny bez zmian

protected:
	semaphores_t semaphores;

private:
	static_assert(_FS_LOCK == 0, "CubeMX: FATFS _FS_LOCK = 0 - tablica blokad FatFs jest wspolna dla USB i SD, bez ochrony miedzy taskami");

	void clearData(void);											//odmontowanie + czyszczenie danych nośnika po wyjęciu
	FRESULT mount(void);											//f_mount + etykieta i numer seryjny
	FRESULT scanAudioFiles(void);									//liczy katalogi i pliki audio
	FRESULT walkAudioFiles(const audioFileSearch_t *pSearch);		//przejście katalogów: nullptr = skan (liczniki), inaczej szukanie; wołać z
																	//zajętym walkMutex
	bool lockFile(void);											//lockIo() + ten sam nośnik co przy openFile()
	FRESULT checkFileResult(FRESULT result);						//zgłasza błąd nośnika z odczytu pliku
	bool isChangePending(void) const { return workingVariables.changeId != workingVariables.handledChangeId; }
																	//true = nośnik wyjęty / włożony ponownie od rozpoczęcia obsługi
	static bool isAudioFile(const char *fileName);					//rozszerzenie z audioFilesPlayerDecoderSwitch::extension, wielkość liter bez
																	//znaczenia
	static fatfsMedia *pDevices[MEDIA_COUNT];						//obiekty nośników - wpisuje konstruktor, odczyt: getDevice()

	workingVariables_t workingVariables;
	scan_t scan;
	const mediaConfig_t config;
	storageMedia data;
};

#endif /* INC_SILELIS_CODE_DEVICE_FATFS_H_ */
