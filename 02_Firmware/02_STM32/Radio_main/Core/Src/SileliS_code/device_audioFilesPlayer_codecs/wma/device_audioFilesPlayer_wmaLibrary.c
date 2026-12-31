/*
 * device_audioFilesPlayer_wmaLibrary.c
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank
 *
 * Kompiluje dekoder WMA Standard z Middlewares/Third_Party/ffmpeg_wma. Są to
 * pliki FFmpeg n7.1 (https://github.com/FFmpeg/FFmpeg), licencja LGPL 2.1 lub
 * nowsza (COPYING.LGPLv2.1); zmienione są oznaczone na początku. Pliki
 * ffmpeg_compat i wmaDecoder są nasze, na tej samej licencji.
 *
 * LGPL: źródła tego katalogu i wszystko, co potrzebne do ponownego złożenia
 * programu, trzeba przekazać razem z programem. Warunki:
 * KONTEKST_MONETYZACJA_PODPIS_Ed25519.md, punkt 5.
 *
 * DLACZEGO TAK: katalogu biblioteki CubeIDE sam nie kompiluje (wykluczony w
 * .cproject), więc optymalizację można włączyć tutaj.
 */

#if __has_include("../../../../../Middlewares/Third_Party/ffmpeg_wma/wmaDecoder.h")

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize ("O2")	//także w Debug (-O0): bez optymalizacji dekodowanie może nie nadążyć za graniem
#pragma GCC optimize ("no-strict-aliasing")
#endif

#include "../../../../../Middlewares/Third_Party/ffmpeg_wma/ffmpeg_compat.c"
#include "../../../../../Middlewares/Third_Party/ffmpeg_wma/aactab.c"
#include "../../../../../Middlewares/Third_Party/ffmpeg_wma/wma_common.c"
#include "../../../../../Middlewares/Third_Party/ffmpeg_wma/wma_freqs.c"
#include "../../../../../Middlewares/Third_Party/ffmpeg_wma/wma.c"
#include "../../../../../Middlewares/Third_Party/ffmpeg_wma/wmadec.c"
#include "../../../../../Middlewares/Third_Party/ffmpeg_wma/wmaDecoder.c"

#endif
