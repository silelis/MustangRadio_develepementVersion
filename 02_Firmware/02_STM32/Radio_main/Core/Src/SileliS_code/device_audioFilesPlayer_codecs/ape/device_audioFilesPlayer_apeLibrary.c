/*
 * device_audioFilesPlayer_apeLibrary.c
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Kompiluje dekoder APE (Monkey's Audio) z Middlewares/Third_Party/monkeysaudio.
 * To nasz mały dekoder w C, napisany na podstawie Monkey's Audio SDK 13.74
 * (Matthew T. Ashland, licencja BSD - License.txt w tym katalogu). Oryginalny
 * SDK (C++, wątki, wyjątki, bufor całej ramki) nie nadaje się na STM32.
 * Dekodery APE z Rockboxa i ffmpeg mają licencję GPL / LGPL - nie używać.
 *
 * DLACZEGO TAK: katalogu biblioteki CubeIDE sam nie kompiluje (wykluczony w
 * .cproject), więc optymalizację można włączyć tutaj.
 */

#if __has_include("../../../../../Middlewares/Third_Party/monkeysaudio/apeDecoder.h")

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize ("O2")	//także w Debug (-O0): bez optymalizacji dekodowanie może nie nadążyć za graniem
#pragma GCC optimize ("no-strict-aliasing")
#endif

#include "../../../../../Middlewares/Third_Party/monkeysaudio/apeDecoder.c"

#endif
