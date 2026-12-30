/*
 * device_audioFilesPlayer_ttaLibrary.c
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Kompiluje dekoder TTA z Middlewares/Third_Party/libtta: biblioteka True Audio
 * Software 1.2 dla odtwarzaczy sprzętowych, wersja z projektu Rockbox. Licencja
 * BSD (w nagłówku każdego pliku). Zmienione pliki są oznaczone na początku.
 * Nowsza libtta ma licencję LGPL / GPL - nie używać.
 *
 * DLACZEGO TAK: katalogu biblioteki CubeIDE sam nie kompiluje (wykluczony w
 * .cproject), więc optymalizację można włączyć tutaj.
 */

#if __has_include("../../../../../Middlewares/Third_Party/libtta/ttalib.h")

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize ("O2")	//także w Debug (-O0): bez optymalizacji dekodowanie może nie nadążyć za graniem
#pragma GCC optimize ("no-strict-aliasing")
#define inline inline __attribute__((always_inline))	//w Debug (-O0) GCC nie wstawia zwykłych inline
#endif

//makra Rockboxa: miejsce w pamięci i kolejność bajtów
#define ICODE_ATTR
#define ICONST_ATTR
#define IBSS_ATTR
#define ROCKBOX_LITTLE_ENDIAN
#include "../../../../../Middlewares/Third_Party/libtta/ttadec.c"

#endif
