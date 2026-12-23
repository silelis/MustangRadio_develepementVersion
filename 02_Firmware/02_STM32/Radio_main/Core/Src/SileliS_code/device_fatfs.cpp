/*
 * device_fatfs.cpp
 *
 * Obsługa systemu plików FatFs na STM32 - nośniki USB i SD
 * (opis: device_fatfs.h).
 */
#include <SileliS_code/device_fatfs.h>
#include <SileliS_code/menu_radioMegaStruct.h>	//radioStruct - podgląd danych nośnika (pStorage)
#include <assert.h>
#include <string.h>
#include <strings.h>	//strcasecmp

extern "C" ApplicationTypeDef Appli_state;	//usb_host.c - stan hosta USB (ustawiany w USBH_UserProcess, task USB); brak deklaracji w usb_host.h
extern SD_HandleTypeDef hsd1;	//sdmmc.c - uchwyt karty SD (kasowanie zapamiętanego błędu HAL)
extern USBH_HandleTypeDef hUsbHostHS;	//usb_host.c - uchwyt hosta USB (task USB: pole thread)
extern radioMegaStruct radioStruct;	//tasksFunctions.cpp - podgląd danych nośnika (pStorage[])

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
		source(source), name(name), pFileSystem(pFileSystem), pDrivePath(pDrivePath) {
	ioMutex = xSemaphoreCreateMutex();
	assert(ioMutex != nullptr);
	radioStruct.audioDevices.mp3Player.pStorage[source] = &data;	//podgląd w radioStruct (tylko odczyt) - jak radioMenu / pExecutableButtonsArray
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
 * @retval [true] rozszerzenie z listy supportedAudioFiles::extension
 * @retval [false] inne rozszerzenie albo brak
 *
 * @note   Wielkość liter bez znaczenia (.MP3 = .mp3).
 *******************************************************************/
bool fatfsMedia::isAudioFile(const char *fileName) {
	const char *pDot = strrchr(fileName, '.');
	if (pDot == nullptr) {
		return false;
	}
	for (uint8_t i = 0; i < supportedAudioFiles::count; i++) {
		if (strcasecmp(pDot + 1, supportedAudioFiles::extension[i]) == 0) {
			return true;
		}
	}
	return false;
}

/********************************************************************
 * @brief  Skan nośnika: liczba katalogów z muzyką i plików audio
 *
 * Bez rekurencji (stos taska). Pomija: pliki / katalogi ukryte i
 * systemowe, nazwy od kropki, ścieżki dłuższe niż bufor, katalogi
 * głębsze niż maxScanDepth.
 *
 * WYJĘCIE NOŚNIKA: przed każdym wpisem sprawdza isChangePending(); w
 * środku odczytu - błąd FatFs. W obu przypadkach skan kończy się sam.
 *
 * @param  NONE
 *
 * @return [FRESULT] FR_OK - cały nośnik policzony; inaczej błąd FatFs /
 * 			FR_NOT_READY (nośnik wyjęty)
 *
 * @note   Prywatna - woła processNextStep(). Po przerwaniu katalogów nie
 * 			trzeba zamykać (_FS_LOCK = 0 - f_closedir nic nie zwalnia).
 *******************************************************************/
FRESULT fatfsMedia::scanAudioFiles(void) {
	bool dirHasAudio[maxScanDepth] = { };
	uint8_t level = 0;
	FRESULT result;

	data.audioFiles.totalAudioDirs = 0;
	data.audioFiles.totalAudioFiles = 0;
	strncpy(scanPath, pDrivePath, sizeof(scanPath) - 1);
	scanPath[sizeof(scanPath) - 1] = '\0';
	scanPathLength[0] = strlen(scanPath);
	if (!lockIo()) {
		return FR_NOT_READY;
	}
	result = f_opendir(&scanDirs[0], scanPath);
	unlockIo();

	while (result == FR_OK) {
		if (isChangePending() || !lockIo()) {
			return FR_NOT_READY;
		}
		result = f_readdir(&scanDirs[level], &scanFileInfo);
		unlockIo();
		if (result != FR_OK) {
			break;
		}
		if (scanFileInfo.fname[0] == '\0') {	//koniec katalogu - powrót do nadrzędnego
			if (dirHasAudio[level]) {
				data.audioFiles.totalAudioDirs = data.audioFiles.totalAudioDirs + 1;
			}
			if (level == 0) {
				return FR_OK;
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
			continue;	//ścieżka za długa - ta sama reguła musi być przy wyborze pliku do grania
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
			dirHasAudio[level] = false;
			if (!lockIo()) {
				return FR_NOT_READY;
			}
			result = f_opendir(&scanDirs[level], scanPath);
			unlockIo();
		} else if (isAudioFile(scanFileInfo.fname) && (data.audioFiles.totalAudioFiles < UINT16_MAX)) {
			data.audioFiles.totalAudioFiles = data.audioFiles.totalAudioFiles + 1;
			dirHasAudio[level] = true;
		}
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
 * Punkt wznowienia MUSI być zapisany do NVS PRZED clearData()
 * (KONTEKST_NVS pkt 7) - po włożeniu odczytywany z NVS.
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Prywatna - woła tylko processNextStep() (mediaScanTask).
 * 			Z odtwarzaczem: zapis punktu wznowienia do NVS przed
 * 			kasowaniem (przy wyjściu z menu USB / SD punkt zostaje -
 * 			clearData() woła tylko wyjęcie nośnika).
 *******************************************************************/
void fatfsMedia::clearData(void) {
	xSemaphoreTake(ioMutex, portMAX_DELAY);	//wprost, nie lockIo(): nośnika już nie ma; f_mount(NULL) go nie czyta
	f_mount(nullptr, pDrivePath, 0);
	xSemaphoreGive(ioMutex);
	data.lastIoError = FR_OK;
	data.audioFiles.totalAudioDirs = 0;
	data.audioFiles.totalAudioFiles = 0;
	data.resume = resumePoint_t();	//wartości domyślne ze struktury (serial 0 = brak punktu); zapis do NVS - wcześniej (KONTEKST_NVS pkt 7)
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
