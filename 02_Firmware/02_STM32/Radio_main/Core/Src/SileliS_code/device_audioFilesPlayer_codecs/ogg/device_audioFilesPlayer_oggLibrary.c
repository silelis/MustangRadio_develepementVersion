/*
 * device_audioFilesPlayer_oggLibrary.c
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Kompiluje biblioteki dekodera OGG Vorbis z Middlewares/Third_Party. Są to pliki
 * autorów bez zmian, licencja BSD (COPYING w każdym katalogu):
 *  - tremor: https://gitlab.xiph.org/xiph/tremor, commit
 *    820fb3237ea81af44c9cc468c8b4e20128e3e5ad,
 *  - libogg: https://github.com/xiph/ogg, commit
 *    06a5e0262cdc28aa4ae6797627a783b5010440f0.
 *
 * DLACZEGO TAK: katalogów tych bibliotek CubeIDE sam nie kompiluje (wykluczone w .cproject), więc
 * optymalizację można włączyć tutaj - bez zmian w bibliotece i w projekcie.
 */

#if __has_include("../../../../../Middlewares/Third_Party/libogg/include/ogg/ogg.h")

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize ("O2")	//także w Debug (-O0): bez optymalizacji dekodowanie może nie nadążyć za graniem
#pragma GCC optimize ("no-strict-aliasing")	//biblioteka czyta te same dane przez wskaźniki różnych typów
#endif

#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <alloca.h>
#endif

#if defined(__GNUC__) && !defined(__clang__)
#define __inline__ __inline__ __attribute__((always_inline))	//w Debug (-O0) GCC nie wstawia zwykłych inline - mnożenia byłyby osobnymi funkcjami
#endif


#include "../../../../../Middlewares/Third_Party/libogg/src/bitwise.c"
#include "../../../../../Middlewares/Third_Party/libogg/src/framing.c"

#if __has_include("../../../../../Middlewares/Third_Party/tremor/ivorbiscodec.h")	//Vorbis; samego libogg używa też Opus
//Te same nazwy funkcji lokalnych (static) w kilku plikach biblioteki - każdy plik dostaje własną.
#define ilog ilog_block
#include "../../../../../Middlewares/Third_Party/tremor/block.c"
#undef ilog
#define ilog ilog_info
#include "../../../../../Middlewares/Third_Party/tremor/info.c"
#undef ilog
#define ilog ilog_floor1
#include "../../../../../Middlewares/Third_Party/tremor/floor1.c"
#undef ilog
#define ilog ilog_mapping0
#include "../../../../../Middlewares/Third_Party/tremor/mapping0.c"
#undef ilog
#include "../../../../../Middlewares/Third_Party/tremor/codebook.c"
#include "../../../../../Middlewares/Third_Party/tremor/floor0.c"
#include "../../../../../Middlewares/Third_Party/tremor/mdct.c"
#include "../../../../../Middlewares/Third_Party/tremor/registry.c"
#include "../../../../../Middlewares/Third_Party/tremor/res012.c"
#include "../../../../../Middlewares/Third_Party/tremor/synthesis.c"
#include "../../../../../Middlewares/Third_Party/tremor/window.c"

//sharedbook.c bierze ze stosu 8 B na każdy wpis tabeli - tabele miewają tysiące wpisów, a stos taska to 24 KB.
//Dlatego tylko w tym pliku alloca() to malloc(); zwalnia oggLibraryFreeTemp() po vorbis_synthesis_init().
typedef struct oggTemp {
	struct oggTemp *pNext;
	double data[1];
} oggTemp_t;
static oggTemp_t *pOggTemp;
static void *oggTempAlloc(size_t size) {
	oggTemp_t *pNew = (oggTemp_t*) malloc(sizeof(oggTemp_t) + size);
	if (pNew == NULL) {
		abort();	//biblioteka tego nie sprawdza
	}
	pNew->pNext = pOggTemp;
	pOggTemp = pNew;
	return pNew->data;
}
void oggLibraryFreeTemp(void) {
	while (pOggTemp != NULL) {
		oggTemp_t *pNext = pOggTemp->pNext;
		free(pOggTemp);
		pOggTemp = pNext;
	}
}
#undef alloca
#define alloca(size) oggTempAlloc(size)
#define bitreverse bitreverse_sharedbook
#include "../../../../../Middlewares/Third_Party/tremor/sharedbook.c"
#undef bitreverse

#endif /* tremor */
#endif /* libogg */
