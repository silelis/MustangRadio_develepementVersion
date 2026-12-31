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
	if (pSidC64 == NULL) {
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
	pSidC64->SIDheader = NULL;	//pFile zaraz zniknie, a w czasie grania nagłówek nie jest czytany
	return true;
}

void sidLibraryGenerate(int16_t *pPcm, size_t samples) {
	for (size_t i = 0; i < samples; i++) {
		pPcm[i] = cRSID_generateSample(pSidC64);
	}
}

void sidLibrarySync(void) {
	cRSID_syncC64();
}

bool sidLibraryGetState(size_t number, void **ppMemory, size_t *pSize) {
	static const size_t IO_START = 0xD000, IO_SIZE = 0x1000;		//rejestry układów, osobno do zapisu i do odczytu
	switch (number) {
	case 0:
		*ppMemory = pSidC64;
		*pSize = offsetof(cRSID_C64instance, RAMbank);				//rejestry; za nimi leżą już tylko pamięci
		return true;
	case 1:
		*ppMemory = pSidC64->RAMbank;
		*pSize = 0x10000;
		return true;
	case 2:
		*ppMemory = &pSidC64->IObankWR[IO_START];
		*pSize = IO_SIZE;
		return true;
	case 3:
		*ppMemory = &pSidC64->IObankRD[IO_START];
		*pSize = IO_SIZE;
		return true;
	default:
		return false;
	}
}

#endif
