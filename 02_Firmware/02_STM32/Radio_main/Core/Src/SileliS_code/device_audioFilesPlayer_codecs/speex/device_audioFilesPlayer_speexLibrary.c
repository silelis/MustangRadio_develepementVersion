/*
 * device_audioFilesPlayer_speexLibrary.c
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Kompiluje dekoder Speex z Middlewares/Third_Party/speex. Są to pliki autorów
 * bez zmian (tylko te potrzebne do dekodowania; speex_config_types.h jest
 * nasz), licencja BSD (COPYING): https://github.com/xiph/speex, commit
 * 09b569d1b437e5edccf3406a38714ad795e46d38.
 *
 * DLACZEGO TAK: katalogu biblioteki CubeIDE sam nie kompiluje (wykluczony w
 * .cproject), więc optymalizację można włączyć tutaj.
 */

#if __has_include("../../../../../Middlewares/Third_Party/speex/include/speex/speex.h")

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize ("O2")	//także w Debug (-O0): bez optymalizacji dekodowanie może nie nadążyć za graniem
#pragma GCC optimize ("no-strict-aliasing")
#endif

//normalnie z config.h, który tworzy skrypt autorów
#define FLOATING_POINT
#define DISABLE_ENCODER
#define DISABLE_VBR
#define DISABLE_WARNINGS
#define DISABLE_NOTIFICATIONS
#define EXPORT

#include "../../../../../Middlewares/Third_Party/speex/libspeex/bits.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/cb_search.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/exc_10_16_table.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/exc_10_32_table.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/exc_20_32_table.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/exc_5_256_table.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/exc_5_64_table.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/exc_8_128_table.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/filters.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/gain_table.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/gain_table_lbr.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/hexc_10_32_table.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/hexc_table.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/high_lsp_tables.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/lpc.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/lsp.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/lsp_tables_nb.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/ltp.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/modes.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/modes_wb.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/nb_celp.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/quant_lsp.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/sb_celp.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/speex.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/speex_callbacks.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/stereo.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/vq.c"
#include "../../../../../Middlewares/Third_Party/speex/libspeex/window.c"

#endif
