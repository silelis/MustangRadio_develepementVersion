/*
 * device_audioFilesPlayer_musepackLibrary.c
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Kompiluje dekoder Musepack z Middlewares/Third_Party/musepack. Są to pliki
 * autorów (tylko te potrzebne do dekodowania; zmienione są oznaczone na
 * początku pliku), licencja BSD (COPYING): https://www.musepack.net,
 * libmpc r495.
 *
 * DLACZEGO TAK: katalogu biblioteki CubeIDE sam nie kompiluje (wykluczony w
 * .cproject), więc optymalizację można włączyć tutaj.
 */

#if __has_include("../../../../../Middlewares/Third_Party/musepack/include/mpc/mpcdec.h")

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize ("O2")	//także w Debug (-O0): bez optymalizacji dekodowanie może nie nadążyć za graniem
#pragma GCC optimize ("no-strict-aliasing")
#endif

#define log2 mpc_log2	//tablica biblioteki nazywa się jak funkcja z math.h
#include "../../../../../Middlewares/Third_Party/musepack/libmpcdec/mpc_bits_reader.c"
#undef log2
#include "../../../../../Middlewares/Third_Party/musepack/libmpcdec/mpc_decoder.c"
#include "../../../../../Middlewares/Third_Party/musepack/libmpcdec/mpc_demux.c"
#include "../../../../../Middlewares/Third_Party/musepack/libmpcdec/requant.c"
#include "../../../../../Middlewares/Third_Party/musepack/libmpcdec/streaminfo.c"
#include "../../../../../Middlewares/Third_Party/musepack/libmpcdec/synth_filter.c"
#include "../../../../../Middlewares/Third_Party/musepack/common/crc32.c"

#endif
