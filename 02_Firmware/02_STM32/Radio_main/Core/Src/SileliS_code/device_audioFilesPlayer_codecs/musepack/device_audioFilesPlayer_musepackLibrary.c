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
//X1 (uszkodzony MPC SV8 zapisywał 4 B za tabelą przewijania): biblioteka zaokrągla w dół przy sprawdzaniu liczby wpisów i może
//zapisać o jeden za dużo. Biblioteki nie zmieniamy - w tym pliku każdy malloc() dostaje miejsce na jeden wpis więcej.
#define malloc(size) malloc((size) + sizeof(mpc_seek_t))
//X1: liczba wpisów jest z pliku, a tabela w pliku może być krótsza - bez tego biblioteka czyta RAM za swoim buforem. Używane tylko
//w mpc_demux_ST(); 16 B zapasu, bo jeden wpis to kilka bajtów.
#define mpc_bits_golomb_dec(pReader, k) (((pReader)->buff < &d->buffer[sizeof(d->buffer) - 16]) ? mpc_bits_golomb_dec(pReader, k) : 0)
#include "../../../../../Middlewares/Third_Party/musepack/libmpcdec/mpc_demux.c"
#undef mpc_bits_golomb_dec
#undef malloc
#include "../../../../../Middlewares/Third_Party/musepack/libmpcdec/requant.c"
#include "../../../../../Middlewares/Third_Party/musepack/libmpcdec/streaminfo.c"
#include "../../../../../Middlewares/Third_Party/musepack/libmpcdec/synth_filter.c"
#include "../../../../../Middlewares/Third_Party/musepack/common/crc32.c"

#endif
