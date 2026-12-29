/*
 * device_fatfs.cpp
 *
 * Obsługa systemu plików FatFs na STM32 - nośniki USB i SD
 * (opis: device_fatfs.h).
 */
#include <SileliS_code/device_fatfs.h>
#include <SileliS_code/device_audioFilesPlayer_decoder.h>	//lista rozszerzeń plików audio
#include <SileliS_code/menu_radioMegaStruct.h>	//radioStruct - podgląd danych nośnika (pStorage)
#include <assert.h>
#include <stdio.h>	//snprintf
#include <string.h>
#include <strings.h>	//strcasecmp

extern "C" ApplicationTypeDef Appli_state;	//usb_host.c - stan hosta USB (ustawiany w USBH_UserProcess, task USB); brak deklaracji w usb_host.h
extern SD_HandleTypeDef hsd1;	//sdmmc.c - uchwyt karty SD (kasowanie zapamiętanego błędu HAL)
extern USBH_HandleTypeDef hUsbHostHS;	//usb_host.c - uchwyt hosta USB (task USB: pole thread)
extern radioMegaStruct radioStruct;	//tasksFunctions.cpp - podgląd danych nośnika (pStorage[])

fatfsMedia *fatfsMedia::pDevices[fatfsMedia::MEDIA_COUNT] = { nullptr, nullptr };
//Obiekty plików; BEZ CACHE: DMA pisze sektory do bufora w FIL - z cache f_read() mógłby oddać stary fragment pliku.
//Osobno, bo reszta fatfsMedia jest w zwykłym RAM, z cache. Nie są zerowane przy starcie - przygotowuje je f_open(), a przed otwarciem chroni isFileOpen.
DMA_NOCACHE static FIL audioFileMemory[fatfsMedia::MEDIA_COUNT];

/********************************************************************
 * @brief  Konstruktor nośnika: zapamiętuje źródło i nazwę, podpina
 * 			podgląd danych w radioStruct
 *
 * @param  [source] [mediaSource_t] MEDIA_USB / MEDIA_SD - indeks w
 * 			radioStruct.audioDevices.mp3Player.pStorage[]
 * @param  [name] [const char*] nazwa do logów ("USB" / "SD"),
 * 			literał (wskaźnik zapamiętywany, nie kopia)
 * @param  [pFileSystem] [FATFS*] obiekt FatFs nośnika (fatfs.c)
 * @param  [pDrivePath] [const char*] ścieżka dysku (fatfs.c)
 *
 * @return NONE
 *
 * @note   Jak radioMenu / pExecutableButtonsArray: dane w klasie,
 * 			radioStruct tylko odczyt. Obiekty static w initTaskFunctions()
 * 			- radioStruct (globalny) istnieje już przy wywołaniu.
 *******************************************************************/
fatfsMedia::fatfsMedia(mediaSource_t source, const char *name, FATFS *pFileSystem, const char *pDrivePath) :
		audioFile(audioFileMemory[source]), source(source), name(name), pFileSystem(pFileSystem), pDrivePath(pDrivePath) {
	ioMutex = xSemaphoreCreateMutex();
	assert(ioMutex != nullptr);
	walkMutex = xSemaphoreCreateMutex();
	assert(walkMutex != nullptr);
	playerWakeSemaphore = xSemaphoreCreateBinary();
	assert(playerWakeSemaphore != nullptr);
	radioStruct.audioDevices.mp3Player.pStorage[source] = &data;	//podgląd w radioStruct (tylko odczyt) - jak radioMenu / pExecutableButtonsArray
	pDevices[source] = this;
}

/********************************************************************
 * @brief  Obiekt nośnika USB / SD
 *
 * PO CO: taski nośników i odtwarzacz potrzebują metod (lockIo, odczyt
 * pliku), a radioStruct...pStorage[] daje tylko dane do odczytu.
 *
 * @param  [source] [mediaSource_t] MEDIA_USB / MEDIA_SD
 *
 * @return [fatfsMedia*] nośnik; nullptr - zły indeks albo obiekt
 * 			jeszcze nieutworzony (przed initTaskFunctions())
 *
 * @note   Obiekty static - wskaźnik ważny do wyłączenia radia.
 *******************************************************************/
fatfsMedia *fatfsMedia::getDevice(mediaSource_t source) {
	return (source < MEDIA_COUNT) ? pDevices[source] : nullptr;
}

/********************************************************************
 * @brief  Wykrycie włożenia / wyjęcia nośnika i zgłoszonych błędów FatFs
 *
 * NIE ZAPISUJE STANU NOŚNIKA - TYLKO MÓWI, CZY OBUDZIĆ mediaScanTask!
 * Zmiana obecności: mediaPresent + changeId (+1). Po changeId trwający
 * skan poznaje, że nośnik wyjęto, także przy szybkim wyjęciu i włożeniu.
 *
 * @param  NONE
 *
 * @return [bool]
 * @retval [true] włożenie / wyjęcie albo nieobsłużony błąd FatFs
 * @retval [false] bez zmiany
 *
 * @note   Wołać tylko z mediaDetectTask (co MEDIA_DETECT_PERIOD_MS).
 *******************************************************************/
bool fatfsMedia::detectChange(void) {
	const bool present = isMediaPresent();
	if (present != mediaPresent) {
		mediaPresent = present;
		changeId = changeId + 1;
		return true;
	}
	return present && (data.lastIoError != FR_OK) && (data.state != MEDIA_STATE_ERROR);
}

/********************************************************************
 * @brief  Jeden krok obsługi nośnika: sprzątanie / montowanie / skan
 *
 * JEDYNE MIEJSCE ZAPISU STANU NOŚNIKA (task mediaScanTask)!
 * NO_MEDIA -> INSERTED -> MOUNTED -> SCANNING -> SCANNED; błąd FatFs ->
 * ERROR (do wyjęcia nośnika). Nośnik wyjęty w dowolnym momencie ->
 * odmontowanie, czyszczenie, NO_MEDIA; włożony ponownie -> od początku.
 *
 * @param  NONE
 *
 * @return [bool]
 * @retval [true] krok wykonany - zawołać ponownie
 * @retval [false] nic do zrobienia (brak nośnika / przeskanowany /
 * 			błąd) - task może zasnąć
 *
 * @note   Wołać tylko z mediaScanTask tego nośnika.
 *******************************************************************/
bool fatfsMedia::processNextStep(void) {
	FRESULT result;
	if ((data.state != MEDIA_STATE_NO_MEDIA) && isChangePending()) {	//wyjęty (także: wyjęty i włożony ponownie)
		clearData();
		return true;
	}
	switch (data.state) {
	case MEDIA_STATE_NO_MEDIA:
		handledChangeId = changeId;	//przed odczytem mediaPresent - późniejsza zmiana zostanie zauważona
		if (!mediaPresent) {
			return false;
		}
		data.state = MEDIA_STATE_INSERTED;
		return true;
	case MEDIA_STATE_INSERTED:
		result = mount();
		break;
	case MEDIA_STATE_MOUNTED:
		data.state = MEDIA_STATE_SCANNING;
		result = scanAudioFiles();
		break;
	case MEDIA_STATE_ERROR:
		return false;	//do wyjęcia nośnika
	default:
		result = data.lastIoError;	//błąd zgłoszony przez reportIoError() (np. odtwarzacz)
		if (result == FR_OK) {
			return false;
		}
		break;
	}
	if (isChangePending()) {
		return true;	//wyjęty w trakcie - sprzątanie w następnym kroku
	}
	if (result != FR_OK) {
		data.state = MEDIA_STATE_ERROR;
		data.lastIoError = result;
	} else {
		data.state = (data.state == MEDIA_STATE_INSERTED) ? MEDIA_STATE_MOUNTED : MEDIA_STATE_SCANNED;
	}
	return true;
}

/********************************************************************
 * @brief  Budzi task dekodera odtwarzacza
 *
 * PO CO: odtwarzacz nie musi co chwilę sprawdzać stanu karty i ESP32 -
 * śpi, a ten, kto coś zmienił, go budzi.
 *
 * PO CO semafor tutaj, a nie w odtwarzaczu: odtwarzacz istnieje tylko w
 * menu SD / USB, a nośnik zawsze. Inne taski nigdy nie sięgną więc do
 * usuniętego obiektu.
 *
 * KTO WOŁA: mediaScanTask (zmiana stanu nośnika), parser I2C (stan pinów
 * I2S ESP32), ReturnInit menu (powrót łącza), stopTasks() (wyjście z menu).
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Dowolny task, nie z przerwania. Gdy nikt nie czeka, semafor
 * 			zostaje dany: następne waitForWake() wróci od razu, a dekoder
 * 			tylko raz więcej sprawdzi stan. Zdarzenie nie ginie.
 *******************************************************************/
void fatfsMedia::wakePlayer(void) {
	xSemaphoreGive(playerWakeSemaphore);
}

/********************************************************************
 * @brief  Usypia task dekodera, aż ktoś zawoła wakePlayer()
 *
 * @param  NONE
 *
 * @return NONE - po powrocie zawsze sprawdzić stan od nowa
 *
 * @note   Tylko audioDecodeTask.
 *******************************************************************/
void fatfsMedia::waitForWake(void) {
	xSemaphoreTake(playerWakeSemaphore, portMAX_DELAY);
}

/********************************************************************
 * @brief  Zajęcie nośnika przed wywołaniem FatFs
 *
 * PO CO: komenda sprawdzająca obecność karty SD nie może wejść w trakcie
 * odczytu, a odmontowanie w trakcie pracy innego taska na plikach.
 *
 * @param  NONE
 *
 * @return [bool]
 * @retval [true] nośnik zajęty przez wołającego - po FatFs unlockIo()
 * @retval [false] nośnik niedostępny - nie wołać FatFs ani unlockIo()
 *
 * @note   Zajmować na JEDNO wywołanie FatFs, nie na cały skan.
 *******************************************************************/
bool fatfsMedia::lockIo(void) {
	return xSemaphoreTake(ioMutex, portMAX_DELAY) == pdTRUE;
}

/********************************************************************
 * @brief  Zwolnienie nośnika po wywołaniu FatFs (para do lockIo)
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Z tego samego taska co lockIo().
 *******************************************************************/
void fatfsMedia::unlockIo(void) {
	xSemaphoreGive(ioMutex);
}

/********************************************************************
 * @brief  Montowanie nośnika + etykieta i numer seryjny wolumenu
 *
 * @param  NONE
 *
 * @return [FRESULT] FR_OK albo błąd FatFs (np. FR_NO_FILESYSTEM);
 * 			FR_NOT_READY - nośnik wyjęty
 *
 * @note   Prywatna - woła processNextStep().
 *******************************************************************/
FRESULT fatfsMedia::mount(void) {
	DWORD volumeSerial = 0;
	if (!lockIo()) {
		return FR_NOT_READY;
	}
	FRESULT result = f_mount(pFileSystem, pDrivePath, 1);	//1 = od razu czyta nośnik (0 zwraca OK bez sprawdzenia)
	if (result == FR_OK) {
		result = f_getlabel(pDrivePath, data.label, &volumeSerial);
	}
	unlockIo();
	if (result == FR_OK) {
		data.resume.serialNumber = volumeSerial;
	}
	return result;
}

/********************************************************************
 * @brief  Czy plik ma rozszerzenie obsługiwanego pliku audio
 *
 * @param  [fileName] [const char*] nazwa pliku
 *
 * @return [bool]
 * @retval [true] rozszerzenie z listy audioFilesPlayerDecoder::extension
 * @retval [false] inne rozszerzenie albo brak
 *
 * @note   Wielkość liter bez znaczenia (.MP3 = .mp3).
 *******************************************************************/
bool fatfsMedia::isAudioFile(const char *fileName) {
	const char *pDot = strrchr(fileName, '.');
	if (pDot == nullptr) {
		return false;
	}
	for (uint8_t i = 0; i < audioFilesPlayerDecoder::extensionCount; i++) {
		if (strcasecmp(pDot + 1, audioFilesPlayerDecoder::extension[i]) == 0) {
			return true;
		}
	}
	return false;
}

/********************************************************************
 * @brief  Skan nośnika: liczba katalogów z muzyką i plików audio
 *
 * @param  NONE
 *
 * @return [FRESULT] FR_OK - cały nośnik policzony; inaczej błąd FatFs /
 * 			FR_NOT_READY (nośnik wyjęty)
 *
 * @note   Prywatna - woła processNextStep().
 *******************************************************************/
FRESULT fatfsMedia::scanAudioFiles(void) {
	xSemaphoreTake(walkMutex, portMAX_DELAY);
	const FRESULT result = walkAudioFiles(nullptr);
	xSemaphoreGive(walkMutex);
	return result;
}

/********************************************************************
 * @brief  Pełna ścieżka pliku audio o podanym indeksie
 *
 * @param  [dirIdx] [uint16_t] katalog z muzyką, 0 … totalAudioDirs-1
 * @param  [fileIdx] [uint16_t] plik w katalogu, od 0
 * @param  [pPath] [char*] bufor na ścieżkę (np. "0:/Muzyka/a.mp3")
 * @param  [pathSize] [size_t] rozmiar bufora (256 mieści każdą ścieżkę
 * 			policzoną przez skan)
 *
 * @return [FRESULT] FR_OK; FR_NO_FILE - nie ma takiego pliku;
 * 			FR_NOT_READY - nośnik wyjęty / nieprzeskanowany; błąd FatFs
 *
 * @note   Task odtwarzacza (czyta kartę - nie wołać z taska menu).
 *******************************************************************/
FRESULT fatfsMedia::getFilePath(uint16_t dirIdx, uint16_t fileIdx, char *pPath, size_t pathSize) {
	assert(pPath);
	const audioFileSearch_t search = { dirIdx, fileIdx, pPath, pathSize };
	xSemaphoreTake(walkMutex, portMAX_DELAY);
	const FRESULT result = walkAudioFiles(&search);
	xSemaphoreGive(walkMutex);
	if ((result != FR_NO_FILE) && (result != FR_NOT_READY)) {	//po wyjęciu nośnika nie zgłaszać - błąd trafiłby na nośnik włożony później
		reportIoError(result);	//FR_OK - nic nie robi
	}
	return result;
}

/********************************************************************
 * @brief  Przejście katalogów nośnika: skan albo szukanie po indeksie
 *
 * PO CO JEDNA FUNKCJA: skan i wybór pliku muszą pomijać te same pliki i
 * iść w tej samej kolejności, inaczej indeksy się rozjadą.
 *
 * Bez rekurencji (stos taska). Pomija: pliki / katalogi ukryte i
 * systemowe, nazwy od kropki, ścieżki dłuższe niż bufor, katalogi
 * głębsze niż maxScanDepth. Katalog dostaje indeks przy pierwszym
 * pliku audio.
 *
 * WYJĘCIE NOŚNIKA: przed każdym wpisem porównuje changeId z wartością z
 * początku; w środku odczytu - błąd FatFs. Funkcja kończy się sama.
 *
 * @param  [pSearch] [const audioFileSearch_t*] nullptr - skan (liczniki
 * 			w data.audioFiles); inaczej szukanie pliku (wynik: pPath)
 *
 * @return [FRESULT] FR_OK - policzone / znalezione; FR_NO_FILE - brak
 * 			takiego indeksu; FR_NOT_READY - nośnik wyjęty; błąd FatFs
 *
 * @note   Prywatna, wołać z zajętym walkMutex. Po przerwaniu katalogów
 * 			nie trzeba zamykać (_FS_LOCK = 0 - f_closedir nic nie zwalnia).
 *******************************************************************/
FRESULT fatfsMedia::walkAudioFiles(const audioFileSearch_t *pSearch) {
	const uint32_t startChangeId = handledChangeId;	//przed odczytem stanu - późniejsza zmiana nośnika zostanie zauważona
	uint16_t filesInDir[maxScanDepth] = { };
	uint16_t dirIndex[maxScanDepth] = { };	//ważny, gdy filesInDir > 0
	uint16_t totalDirs = 0;
	uint16_t totalFiles = 0;
	uint8_t level = 0;
	FRESULT result;

	if (pSearch == nullptr) {
		data.audioFiles.totalAudioDirs = 0;
		data.audioFiles.totalAudioFiles = 0;
	} else if (data.state != MEDIA_STATE_SCANNED) {
		return FR_NOT_READY;
	}
	strncpy(scanPath, pDrivePath, sizeof(scanPath) - 1);
	scanPath[sizeof(scanPath) - 1] = '\0';
	scanPathLength[0] = strlen(scanPath);
	if ((changeId != startChangeId) || !lockIo()) {
		return FR_NOT_READY;
	}
	result = f_opendir(&scanDirs[0], scanPath);
	unlockIo();

	while (result == FR_OK) {
		if ((changeId != startChangeId) || !lockIo()) {
			return FR_NOT_READY;
		}
		result = f_readdir(&scanDirs[level], &scanFileInfo);
		unlockIo();
		if (result != FR_OK) {
			break;
		}
		if (scanFileInfo.fname[0] == '\0') {	//koniec katalogu - powrót do nadrzędnego
			if ((pSearch != nullptr) && (filesInDir[level] > 0) && (dirIndex[level] == pSearch->dirIdx)) {
				return FR_NO_FILE;	//w tym katalogu jest mniej plików
			}
			if (level == 0) {
				return (pSearch == nullptr) ? FR_OK : FR_NO_FILE;
			}
			level--;
			scanPath[scanPathLength[level]] = '\0';
			continue;
		}
		if ((scanFileInfo.fattrib & (AM_HID | AM_SYS)) || (scanFileInfo.fname[0] == '.')) {
			continue;
		}
		const size_t parentLength = scanPathLength[level];
		const bool needSeparator = (scanPath[parentLength - 1] != '/');
		const size_t nameLength = strlen(scanFileInfo.fname);
		if (parentLength + (needSeparator ? 1 : 0) + nameLength >= sizeof(scanPath)) {
			continue;	//ścieżka za długa
		}
		if (scanFileInfo.fattrib & AM_DIR) {
			if (level + 1 >= maxScanDepth) {
				continue;
			}
			size_t length = parentLength;
			if (needSeparator) {
				scanPath[length++] = '/';
			}
			memcpy(&scanPath[length], scanFileInfo.fname, nameLength + 1);
			level++;
			scanPathLength[level] = length + nameLength;
			filesInDir[level] = 0;
			if (!lockIo()) {
				return FR_NOT_READY;
			}
			result = f_opendir(&scanDirs[level], scanPath);
			unlockIo();
		} else if (isAudioFile(scanFileInfo.fname) && (totalFiles < UINT16_MAX)) {
			if (filesInDir[level] == 0) {
				dirIndex[level] = totalDirs++;
			}
			if ((pSearch != nullptr) && (dirIndex[level] == pSearch->dirIdx) && (filesInDir[level] == pSearch->fileIdx)) {
				const int length = snprintf(pSearch->pPath, pSearch->pathSize, "%s%s%s", scanPath, needSeparator ? "/" : "", scanFileInfo.fname);
				return ((length > 0) && ((size_t) length < pSearch->pathSize)) ? FR_OK : FR_INVALID_NAME;
			}
			filesInDir[level]++;
			totalFiles++;
			if (pSearch == nullptr) {
				data.audioFiles.totalAudioDirs = totalDirs;
				data.audioFiles.totalAudioFiles = totalFiles;
			}
		}
	}
	return result;
}

/********************************************************************
 * @brief  Otwarcie pliku do odczytu
 *
 * @param  [pPath] [const char*] pełna ścieżka (getFilePath())
 * @param  [pFileSize] [uint64_t*] wynik: rozmiar pliku [B] (zapis tylko
 * 			przy FR_OK)
 *
 * @return [FRESULT] FR_OK; FR_NO_FILE / FR_NO_PATH - nie ma pliku;
 * 			FR_NOT_READY - nośnik wyjęty / nieprzeskanowany; błąd FatFs
 *
 * @note   Jeden plik naraz: poprzedni zostaje zamknięty.
 *******************************************************************/
FRESULT fatfsMedia::openFile(const char *pPath, uint64_t *pFileSize) {
	assert(pPath);
	assert(pFileSize);
	closeFile();
	fileChangeId = handledChangeId;	//przed odczytem stanu - późniejsza zmiana nośnika zostanie zauważona
	if ((data.state != MEDIA_STATE_SCANNED) || !lockFile()) {
		return FR_NOT_READY;
	}
	const FRESULT result = f_open(&audioFile, pPath, FA_READ);
	unlockIo();
	if (result == FR_OK) {
		isFileOpen = true;
		*pFileSize = f_size(&audioFile);
	}
	return checkFileResult(result);
}

/********************************************************************
 * @brief  Odczyt następnych bajtów otwartego pliku
 *
 * @param  [pBuffer] [uint8_t*] bufor; dla DMA karty SD adres wyrównany
 * 			do 4 B
 * @param  [size] [size_t] ile bajtów przeczytać
 * @param  [pBytesRead] [size_t*] wynik: ile przeczytano; przy błędzie 0
 *
 * @return [FRESULT]
 * @retval [FR_OK] odczytane; *pBytesRead < size = koniec pliku
 * @retval [FR_NOT_READY] nośnik wyjęty
 * @retval [inne] błąd FatFs - danych z bufora nie używać, także gdy
 * 			część bajtów została odczytana
 *
 * @note   Najszybciej, gdy size i miejsce w pliku są wielokrotnością
 * 			512 B: FatFs czyta wtedy prosto do pBuffer, bez kopiowania.
 * 			Karta może zatrzymać task do SD_TIMEOUT (1 s).
 *******************************************************************/
FRESULT fatfsMedia::readFile(uint8_t *pBuffer, size_t size, size_t *pBytesRead) {
	assert(pBuffer);
	assert(pBytesRead);
	UINT bytesRead = 0;
	*pBytesRead = 0;
	if (!isFileOpen) {
		return FR_INVALID_OBJECT;
	}
	if (!lockFile()) {
		return FR_NOT_READY;
	}
	const FRESULT result = f_read(&audioFile, pBuffer, size, &bytesRead);
	unlockIo();
	if (result == FR_OK) {
		*pBytesRead = bytesRead;
	}
	return checkFileResult(result);
}

/********************************************************************
 * @brief  Ustawienie miejsca odczytu w otwartym pliku
 *
 * @param  [offset] [uint64_t] bajt od początku pliku; za końcem pliku -
 * 			ustawia koniec
 *
 * @return [FRESULT] FR_OK; FR_NOT_READY - nośnik wyjęty; błąd FatFs
 *
 * @note   Po zmianie miejsca wyczyścić bufor pliku i zsynchronizować
 * 			dekoder.
 *******************************************************************/
FRESULT fatfsMedia::seekFile(uint64_t offset) {
	if (!isFileOpen) {
		return FR_INVALID_OBJECT;
	}
	if (!lockFile()) {
		return FR_NOT_READY;
	}
	const FRESULT result = f_lseek(&audioFile, offset);
	unlockIo();
	return checkFileResult(result);
}

/********************************************************************
 * @brief  Zamknięcie pliku
 *
 * @note   Bezpieczne także, gdy plik nie jest otwarty albo nośnik
 * 			wyjęto (FatFs nie jest wtedy wołany). Wynik f_close() pominięty:
 * 			plik tylko do odczytu, nic nie jest zapisywane.
 *******************************************************************/
void fatfsMedia::closeFile(void) {
	if (isFileOpen && lockFile()) {
		(void) f_close(&audioFile);
		unlockIo();
	}
	isFileOpen = false;
}

/********************************************************************
 * @brief  Zajęcie nośnika do pracy na otwartym pliku
 *
 * PO CO: po szybkim wyjęciu i włożeniu karty lockIo() znów się udaje,
 * ale plik należy do poprzedniego montowania.
 *
 * @return [bool]
 * @retval [true] nośnik zajęty - po FatFs unlockIo()
 * @retval [false] nośnik wyjęty albo zmieniony - nie wołać FatFs
 *
 * @note   Prywatna.
 *******************************************************************/
bool fatfsMedia::lockFile(void) {
	return (changeId == fileChangeId) && lockIo();
}

/********************************************************************
 * @brief  Zgłoszenie błędu nośnika z operacji na pliku
 *
 * Brak pliku albo zła ścieżka to nie błąd nośnika - bez zgłoszenia,
 * inaczej cały nośnik przeszedłby w ERROR.
 *
 * @param  [result] [FRESULT] wynik f_open / f_read / f_lseek
 *
 * @return [FRESULT] result bez zmian; FR_NOT_READY - nośnik wyjęto w
 * 			trakcie (bez zgłoszenia: błąd trafiłby na nośnik włożony później)
 *
 * @note   Prywatna. Wołać po unlockIo().
 *******************************************************************/
FRESULT fatfsMedia::checkFileResult(FRESULT result) {
	if (changeId != fileChangeId) {
		return FR_NOT_READY;
	}
	if ((result != FR_NO_FILE) && (result != FR_NO_PATH) && (result != FR_INVALID_NAME)) {
		reportIoError(result);	//FR_OK - nic nie robi
	}
	return result;
}

/********************************************************************
 * @brief  Zgłoszenie wyniku operacji FatFs na tym nośniku
 *
 * @param  [result] [FRESULT] wynik f_read / f_write / f_opendir...
 * 			FR_OK - nic nie robi
 *
 * @return NONE
 *
 * @note   Dowolny task (zapis 4 B - atomowy). Zostaje ostatni błąd;
 * 			mediaDetectTask budzi mediaScanTask, ten ustawia stan ERROR.
 *******************************************************************/
void fatfsMedia::reportIoError(FRESULT result) {
	if (result != FR_OK) {
		data.lastIoError = result;
	}
}

/********************************************************************
 * @brief  Nazwa bieżącego stanu nośnika do logów
 *
 * @param  NONE
 *
 * @return [const char*] literał, np. "inserted", "error";
 * 			"unknown" dla wartości spoza mediaState_t
 *
 * @note   Dowolny task (tylko odczyt stanu).
 *******************************************************************/
const char *fatfsMedia::getStateName(void) const {
	switch (data.state) {
	case MEDIA_STATE_NO_MEDIA:	return "no media";
	case MEDIA_STATE_INSERTED:	return "inserted";
	case MEDIA_STATE_MOUNTED:	return "mounted";
	case MEDIA_STATE_SCANNING:	return "scanning";
	case MEDIA_STATE_SCANNED:	return "scanned";
	case MEDIA_STATE_REMOVED:	return "removed";
	case MEDIA_STATE_ERROR:		return "error";
	default:					return "unknown";
	}
}

/********************************************************************
 * @brief  Czyszczenie danych nośnika po wyjęciu
 *
 * Odmontowuje nośnik, kasuje zgłoszony błąd FatFs, zeruje wynik skanu (liczba katalogów
 * i plików audio), etykietę nośnika i punkt wznowienia (resume,
 * także numer seryjny), ustawia stan MEDIA_STATE_NO_MEDIA.
 * PO CO zerowany punkt wznowienia: po wyjęciu nie wiadomo, co się działo
 * z nośnikiem - po ponownym włożeniu granie zaczyna się od początku.
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Prywatna - woła tylko processNextStep() (mediaScanTask).
 * 			Przy wyjściu z menu USB / SD punkt wznowienia zostaje -
 * 			clearData() woła tylko wyjęcie nośnika.
 *******************************************************************/
void fatfsMedia::clearData(void) {
	xSemaphoreTake(ioMutex, portMAX_DELAY);	//wprost, nie lockIo(): nośnika już nie ma; f_mount(NULL) go nie czyta
	f_mount(nullptr, pDrivePath, 0);
	xSemaphoreGive(ioMutex);
	data.lastIoError = FR_OK;
	data.audioFiles.totalAudioDirs = 0;
	data.audioFiles.totalAudioFiles = 0;
	data.resume = resumePoint_t();	//wartości domyślne ze struktury (serial 0 = brak punktu)
	data.label[0] = '\0';						//pusta etykieta
	data.state = MEDIA_STATE_NO_MEDIA;
}

/********************************************************************
 * @brief  storageMedia::isAudioReady() (ciało w device_fatfs.h) -
 * 			czy z nośnika można grać
 *
 * PO CO: kolor led3 urządzeń USB / SD.
 *
 * @param  NONE
 *
 * @return [bool]
 * @retval [true] nośnik przeskanowany i ma co najmniej 1 plik audio
 * @retval [false] brak nośnika / nieprzeskanowany / błąd / 0 plików
 *
 * @note   Dowolny task (tylko odczyt).
 *******************************************************************/

/********************************************************************
 * @brief  Konstruktor nośnika USB (pendrive, USB Host MSC)
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Obiekt static w initTaskFunctions() - jeden na radio.
 *******************************************************************/
usbMedia::usbMedia(void) :
		fatfsMedia(MEDIA_USB, "USB", &USBHFatFS, USBHPath) {
}

/********************************************************************
 * @brief  Obecność pendrive'a
 *
 * @param  NONE
 *
 * @return [bool]
 * @retval [true] Appli_state == APPLICATION_READY (pendrive
 * 			wyenumerowany, klasa MSC gotowa do montowania)
 * @retval [false] brak urządzenia albo enumeracja w toku
 *
 * @note   Appli_state ustawia USBH_UserProcess (usb_host.c, task USB);
 * 			tu tylko odczyt. Bez eliminacji drgań - stos USB sam
 * 			obsługuje podłączanie / odłączanie.
 *******************************************************************/
bool usbMedia::isMediaPresent(void) {
	return (Appli_state == APPLICATION_READY);
}

/********************************************************************
 * @brief  Zajęcie pendrive'a przed FatFs + wstrzymanie taska USB Host
 *
 * PO CO: po wyjęciu pendrive'a task USB zwalnia dane klasy MSC i zeruje
 * pActiveClass, a biblioteka ST używa ich bez sprawdzenia. Gdyby zrobił to
 * w trakcie odczytu - HardFault / uszkodzona sterta. Wstrzymany zrobi to
 * po unlockIo(). Odczyt go nie potrzebuje (działa na przerwaniach USB);
 * wyjęcie kończy odczyt błędem (is_connected = 0 z przerwania).
 *
 * @param  NONE
 *
 * @return [bool]
 * @retval [true] pendrive gotowy, zajęty - po FatFs unlockIo()
 * @retval [false] pendrive wyjęty / niegotowy
 *
 * @note   Wołać z taska o priorytecie niższym niż task USB
 * 			(USBH_PROCESS_PRIO) - wtedy zatrzymujemy go tylko, gdy czeka.
 *******************************************************************/
bool usbMedia::lockIo(void) {
	if ((Appli_state != APPLICATION_READY) || !fatfsMedia::lockIo()) {
		return false;
	}
	vTaskSuspend((TaskHandle_t) hUsbHostHS.thread);
	if ((hUsbHostHS.gState == HOST_CLASS) && (hUsbHostHS.pActiveClass != nullptr)
			&& (hUsbHostHS.pActiveClass->pData != nullptr) && hUsbHostHS.device.is_connected) {
		return true;
	}
	unlockIo();
	return false;
}

/********************************************************************
 * @brief  Wznowienie taska USB Host i zwolnienie pendrive'a
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Z tego samego taska co lockIo().
 *******************************************************************/
void usbMedia::unlockIo(void) {
	vTaskResume((TaskHandle_t) hUsbHostHS.thread);
	fatfsMedia::unlockIo();
}

/********************************************************************
 * @brief  Konstruktor nośnika SD (karta microSD, SDMMC1)
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Obiekt static w initTaskFunctions() - jeden na radio.
 *******************************************************************/
sdCardMedia::sdCardMedia(void) :
		fatfsMedia(MEDIA_SD, "SD", &SDFatFS, SDPath) {
}

/********************************************************************
 * @brief  Obecność karty SD - komendy SD (bez pinu detekcji)
 *
 * Stan zmienia się dopiero po debounceSamples kolejnych jednakowych
 * wynikach próby (MEDIA_DETECT_DEBOUNCE_MS / MEDIA_DETECT_PERIOD_MS).
 *
 * @param  NONE
 *
 * @return [bool]
 * @retval [true] karta włożona (stan ustalony)
 * @retval [false] brak karty (stan ustalony)
 *
 * @note   Brak karty: BSP_SD_Init(), karta obecna: CMD13. Ma stan
 * 			(stablePresent, changeCounter) - wołać tylko z mediaDetectTask.
 * 			Karta zajęta (ioMutex - trwa odczyt): bez próby, poprzedni
 * 			wynik; wyjęcie wykryje błąd odczytu i następna próba.
 *******************************************************************/
bool sdCardMedia::isMediaPresent(void) {
	bool rawPresent;
	if (xSemaphoreTake(ioMutex, 0) != pdTRUE) {
		return stablePresent;
	}
	if (stablePresent) {
		rawPresent = (BSP_SD_GetCardState() == SD_TRANSFER_OK);	//CMD13: brak odpowiedzi = karta wyjęta
	} else {
		hsd1.ErrorCode = HAL_SD_ERROR_NONE;	//HAL nie kasuje błędu po nieudanej próbie / wyjęciu karty i HAL_SD_Init() odrzuca wtedy także sprawną kartę
		rawPresent = (BSP_SD_Init() == MSD_OK);	//próba inicjalizacji: brak odpowiedzi = brak karty
	}
	xSemaphoreGive(ioMutex);
	if (rawPresent != stablePresent) {
		if (++changeCounter >= debounceSamples) {
			stablePresent = rawPresent;
			changeCounter = 0;
		}
	} else {
		changeCounter = 0;
	}
	return stablePresent;
}
