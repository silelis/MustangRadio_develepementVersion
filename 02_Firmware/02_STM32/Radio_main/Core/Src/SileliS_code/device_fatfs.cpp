/*
 * device_fatfs.cpp
 *
 * Obsługa systemu plików FatFs na STM32 - nośniki USB i SD
 * (opis: device_fatfs.h).
 */
#include <SileliS_code/device_fatfs.h>
#include <SileliS_code/menu_radioMegaStruct.h>	//radioStruct - podgląd danych nośnika (pStorage)

extern "C" ApplicationTypeDef Appli_state;	//usb_host.c - stan hosta USB (ustawiany w USBH_UserProcess, task USB); brak deklaracji w usb_host.h
extern radioMegaStruct radioStruct;	//tasksFunctions.cpp - podgląd danych nośnika (pStorage[])

/********************************************************************
 * @brief  Konstruktor nośnika: zapamiętuje źródło i nazwę, podpina
 * 			podgląd danych w radioStruct
 *
 * @param  [source] [mediaSource_t] MEDIA_USB / MEDIA_SD - indeks w
 * 			radioStruct.audioDevices.mp3Player.pStorage[]
 * @param  [name] [const char*] nazwa do logów ("USB" / "SD"),
 * 			literał (wskaźnik zapamiętywany, nie kopia)
 *
 * @return NONE
 *
 * @note   Jak radioMenu / pExecutableButtonsArray: dane w klasie,
 * 			radioStruct tylko odczyt. Obiekty static w initTaskFunctions()
 * 			- radioStruct (globalny) istnieje już przy wywołaniu.
 *******************************************************************/
fatfsMedia::fatfsMedia(mediaSource_t source, const char *name) :
		source(source), name(name) {
	radioStruct.audioDevices.mp3Player.pStorage[source] = &data;	//podgląd w radioStruct (tylko odczyt) - jak radioMenu / pExecutableButtonsArray
}

/********************************************************************
 * @brief  Wykrycie włożenia / wyjęcia nośnika i obsługa zgłoszonych
 * 			błędów FatFs
 *
 * Brak nośnika -> clearData() (czyszczenie, także błędu). Nośnik
 * obecny: z NO_MEDIA -> INSERTED; zgłoszony błąd (lastIoError) ->
 * MEDIA_STATE_ERROR. Wyjęcie zwykle daje najpierw błąd f_read, potem
 * zmianę pinu - błąd czyszczony przy wyjęciu.
 *
 * @param  NONE
 *
 * @return [bool]
 * @retval [true] stan się zmienił
 * @retval [false] bez zmiany
 *
 * @note   Wołać tylko z mediaDetectTask (co MEDIA_DETECT_PERIOD_MS).
 * 			Krok 2: ERROR -> próba ponownego montowania; wyjęcie
 * 			zamontowanego -> REMOVED + zatrzymanie użytkowników nośnika.
 *******************************************************************/
bool fatfsMedia::detectChange(void) {
	if (!isMediaPresent()) {
		if (data.state != MEDIA_STATE_NO_MEDIA) {
			clearData();
			return true;
		}
		return false;
	}
	if (data.state == MEDIA_STATE_NO_MEDIA) {
		data.state = MEDIA_STATE_INSERTED;
		return true;
	}
	if ((data.lastIoError != FR_OK) && (data.state != MEDIA_STATE_ERROR)) {
		data.state = MEDIA_STATE_ERROR;
		return true;
	}
	return false;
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
 * 			obsługa w mediaDetectTask (detectChange).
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
 * Kasuje zgłoszony błąd FatFs, zeruje wynik skanu (liczba katalogów
 * i plików audio), etykietę nośnika i punkt wznowienia (resume,
 * także numer seryjny), ustawia stan MEDIA_STATE_NO_MEDIA.
 * Punkt wznowienia MUSI być zapisany do NVS PRZED clearData()
 * (KONTEKST_NVS pkt 7) - po włożeniu odczytywany z NVS.
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Prywatna - woła tylko detectChange() (mediaDetectTask).
 * 			Krok 2: + zatrzymanie użytkowników nośnika, f_mount(NULL),
 * 			pola skanowania; zapis punktu wznowienia do NVS przed
 * 			kasowaniem (przy wyjściu z menu USB / SD punkt zostaje -
 * 			clearData() woła tylko wyjęcie nośnika).
 *******************************************************************/
void fatfsMedia::clearData(void) {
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
		fatfsMedia(MEDIA_USB, "USB") {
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
 * @brief  Konstruktor nośnika SD (karta microSD, SDMMC1)
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Obiekt static w initTaskFunctions() - jeden na radio.
 *******************************************************************/
sdCardMedia::sdCardMedia(void) :
		fatfsMedia(MEDIA_SD, "SD") {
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
 * 			Nie wołać w trakcie transferu SD z innego taska.
 *******************************************************************/
bool sdCardMedia::isMediaPresent(void) {
	bool rawPresent;
	if (stablePresent) {
		rawPresent = (BSP_SD_GetCardState() == SD_TRANSFER_OK);	//CMD13: brak odpowiedzi = karta wyjęta
	} else {
		rawPresent = (BSP_SD_Init() == MSD_OK);	//próba inicjalizacji: brak odpowiedzi = brak karty
	}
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
