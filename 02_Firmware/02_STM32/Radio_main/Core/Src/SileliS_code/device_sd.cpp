/*
 * device_sd.cpp
 *
 *  Created on: Dec 29, 2026
 *      Author: dbank
 */

#include <SileliS_code/device_sd.h>

extern SD_HandleTypeDef hsd1;	//sdmmc.c - uchwyt karty SD (kasowanie zapamiętanego błędu HAL)
extern "C" void SD_abortTransfer(void);	//sd_diskio.c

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
		fatfsMedia(MEDIA_SD, "SD", SDPath) {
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
	if (xSemaphoreTake(semaphores.ioMutex, 0) != pdTRUE) {
		return cardDetection.stablePresent;
	}
	if (cardDetection.stablePresent) {
		rawPresent = (BSP_SD_GetCardState() == SD_TRANSFER_OK);	//CMD13: brak odpowiedzi = karta wyjęta
	} else {
		SD_abortTransfer();	//karta wyjęta w trakcie odczytu: układ SDMMC1 nadal czeka na dane
		hsd1.ErrorCode = HAL_SD_ERROR_NONE;	//HAL nie kasuje błędu po nieudanej próbie / wyjęciu karty i HAL_SD_Init() odrzuca wtedy także sprawną kartę
		rawPresent = (BSP_SD_Init() == MSD_OK);	//próba inicjalizacji: brak odpowiedzi = brak karty
	}
	xSemaphoreGive(semaphores.ioMutex);
	if (rawPresent != cardDetection.stablePresent) {
		if (++cardDetection.changeCounter >= debounceSamples) {
			cardDetection.stablePresent = rawPresent;
			cardDetection.changeCounter = 0;
		}
	} else {
		cardDetection.changeCounter = 0;
	}
	return cardDetection.stablePresent;
}
