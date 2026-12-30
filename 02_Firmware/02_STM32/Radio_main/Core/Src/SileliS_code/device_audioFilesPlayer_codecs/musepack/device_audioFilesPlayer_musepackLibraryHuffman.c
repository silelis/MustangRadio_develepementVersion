/*
 * device_audioFilesPlayer_musepackLibraryHuffman.c
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Druga część biblioteki Musepack (tablice Huffmana) - opis i licencja:
 * device_audioFilesPlayer_musepackLibrary.c. Osobny plik, bo huffman.c
 * i mpc_decoder.c deklarują te same tablice raz z const, raz bez.
 */

#if __has_include("../../../../../Middlewares/Third_Party/musepack/include/mpc/mpcdec.h")

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize ("O2")	//także w Debug (-O0): bez optymalizacji dekodowanie może nie nadążyć za graniem
#pragma GCC optimize ("no-strict-aliasing")
#endif

#include "../../../../../Middlewares/Third_Party/musepack/libmpcdec/huffman.c"

#endif
