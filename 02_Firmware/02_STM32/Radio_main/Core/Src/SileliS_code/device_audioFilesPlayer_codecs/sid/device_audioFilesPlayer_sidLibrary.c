/*
 * device_audioFilesPlayer_sidLibrary.c
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank
 *
 * Kompiluje cRSID 1.0 (Hermit - Mihaly Horvath, 2022) z
 * Middlewares/Third_Party/crsid, kopia z projektu Rockbox. Licencja WTF:
 * wolno wszystko, autor prosi o podanie nazwiska (README.txt). Zmienione pliki
 * są oznaczone na początku.
 *
 * DLACZEGO TAK: katalogu biblioteki CubeIDE sam nie kompiluje (wykluczony w
 * .cproject), więc optymalizację można włączyć tutaj.
 *
 * PAMIĘĆ: biblioteka ma jeden stały obiekt cRSID_C64 (263 KB). Makro zamienia
 * go na wskaźnik, więc pamięć jest zajęta tylko w czasie grania SID.
 *
 * ZAPIS STANU (do przewijania): emulatora nie da się cofnąć. Stan to rejestry
 * i te strony pamięci po 256 B, które zmieniły się od początku utworu -
 * zwykle kilka KB zamiast 263 KB.
 */

#if __has_include("../../../../../Middlewares/Third_Party/crsid/libcRSID.h")

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize ("O2")	//także w Debug (-O0): bez optymalizacji dekodowanie może nie nadążyć za graniem
#pragma GCC optimize ("no-strict-aliasing")
#define inline inline __attribute__((always_inline))	//w Debug (-O0) GCC nie wstawia zwykłych inline
#endif

#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderMemory.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/sid/device_audioFilesPlayer_sidLibrary.h>
#include <string.h>

#define cRSID_C64 (*pSidC64)	//patrz PAMIĘĆ wyżej
#include "../../../../../Middlewares/Third_Party/crsid/libcRSID.c"

#define PAGE_SIZE 256u
#define RAM_PAGES 256u												//cała pamięć C64
#define IO_PAGES 16u												//rejestry układów: 0xD000...0xDFFF, osobno do zapisu i do odczytu
#define IO_START 0xD000u
#define ALL_PAGES (RAM_PAGES + 2 * IO_PAGES)
#define STATE_SIZE offsetof(cRSID_C64instance, RAMbank)				//rejestry; za nimi leżą już tylko pamięci

struct sidSnapshot {
	uint8_t state[STATE_SIZE];
	uint16_t pageCount;
	uint16_t pageNumbers[ALL_PAGES];
	uint8_t pages[];												//pageCount stron
};

static uint8_t *pStartMemory;										//ALL_PAGES stron z chwili otwarcia utworu

static uint8_t *getPage(size_t number) {
	if (number < RAM_PAGES) {
		return &pSidC64->RAMbank[number * PAGE_SIZE];
	}
	number -= RAM_PAGES;
	return (number < IO_PAGES) ? &pSidC64->IObankWR[IO_START + number * PAGE_SIZE] : &pSidC64->IObankRD[IO_START + (number - IO_PAGES) * PAGE_SIZE];
}

/********************************************************************
 * @brief  Wczytuje program do pamięci C64 i uruchamia domyślny utwór
 *
 * @param  [pFile] [uint8_t*] nagłówek SID_HEADER_SIZE i program
 * @param  [size] [size_t] razem bajtów; program musi mieścić się w 64 KB
 * 			pamięci C64 (sprawdza dekoder)
 *
 * @return [bool] false - brak pamięci albo zły plik
 *
 * @note   Pamięć zwalnia decoderMemoryFreeAll().
 *******************************************************************/
bool sidLibraryOpen(uint8_t *pFile, size_t size) {
	pSidC64 = decoderMemoryCalloc(1, sizeof(cRSID_C64instance));
	pStartMemory = decoderMemoryAlloc(ALL_PAGES * PAGE_SIZE);
	if ((pSidC64 == NULL) || (pStartMemory == NULL)) {
		return false;
	}
	C64 = pSidC64;	//zmienne w CPU.c
	CPU = &pSidC64->CPU;
	TimerCycles = 0;	//obliczenia odłożone w poprzednim utworze (C64.c, SID.c)
	ADSRnow = 0;
	memset(ADSRlast, 0, sizeof(ADSRlast));
	(void) cRSID_init(SID_SAMPLE_RATE, 0);
	cRSID_SIDheader *pHeader = cRSID_processSIDfile(pSidC64, pFile, (int) size);
	if (pHeader == NULL) {
		return false;
	}
	cRSID_initSIDtune(pSidC64, pHeader, pHeader->DefaultSubtune);
	if (pSidC64->IObankWR[0xD41D] == 0) {
		pSidC64->IObankWR[0xD41D] = 1;	//próbki PlaySID: biblioteka pamięta je w zmiennych static - tu kasuje resztę po poprzednim utworze
	}
	cRSID_syncC64();
	pSidC64->SIDheader = NULL;	//pFile zaraz zniknie, a w czasie grania nagłówek nie jest czytany
	for (size_t i = 0; i < ALL_PAGES; i++) {
		memcpy(&pStartMemory[i * PAGE_SIZE], getPage(i), PAGE_SIZE);
	}
	return true;
}

void sidLibraryGenerate(int16_t *pPcm, size_t samples) {
	for (size_t i = 0; i < samples; i++) {
		pPcm[i] = cRSID_generateSample(pSidC64);
	}
}

sidSnapshot_t *sidLibrarySave(void) {
	cRSID_syncC64();	//biblioteka odkłada część obliczeń na później
	size_t changed = 0;
	for (size_t i = 0; i < ALL_PAGES; i++) {
		changed += memcmp(&pStartMemory[i * PAGE_SIZE], getPage(i), PAGE_SIZE) != 0;
	}
	sidSnapshot_t *pSnapshot = decoderMemoryAlloc(sizeof(sidSnapshot_t) + changed * PAGE_SIZE);
	if (pSnapshot == NULL) {
		return NULL;
	}
	memcpy(pSnapshot->state, pSidC64, STATE_SIZE);
	pSnapshot->pageCount = 0;
	for (size_t i = 0; i < ALL_PAGES; i++) {
		if (memcmp(&pStartMemory[i * PAGE_SIZE], getPage(i), PAGE_SIZE) != 0) {
			memcpy(&pSnapshot->pages[pSnapshot->pageCount * PAGE_SIZE], getPage(i), PAGE_SIZE);
			pSnapshot->pageNumbers[pSnapshot->pageCount++] = (uint16_t) i;
		}
	}
	return pSnapshot;
}

void sidLibraryRestore(const sidSnapshot_t *pSnapshot) {
	cRSID_syncC64();
	memcpy(pSidC64, pSnapshot->state, STATE_SIZE);
	for (size_t i = 0; i < ALL_PAGES; i++) {
		memcpy(getPage(i), &pStartMemory[i * PAGE_SIZE], PAGE_SIZE);
	}
	for (size_t i = 0; i < pSnapshot->pageCount; i++) {
		memcpy(getPage(pSnapshot->pageNumbers[i]), &pSnapshot->pages[i * PAGE_SIZE], PAGE_SIZE);
	}
}

#endif
