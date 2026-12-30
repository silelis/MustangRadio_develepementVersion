/*
 * device_audioFilesPlayer_alacLibrary.c
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Kompiluje część C dekodera ALAC firmy Apple z katalogu Middlewares/Third_Party/alac.
 * Pliki autora bez zmian, licencja Apache 2.0 (LICENSE), bez kodera. Źródło:
 * https://github.com/macosforge/alac, commit
 * c38887c5c5e64a4b31108733bd79ca9b2496d987.
 *
 * Tego katalogu CubeIDE sam nie kompiluje (wykluczony w .cproject), dlatego tutaj. Część C++
 * (ALACDecoder.cpp) dołącza device_audioFilesPlayer_alac.cpp.
 */

#if __has_include("../../../../../Middlewares/Third_Party/alac/ALACDecoder.h")

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize ("O2", "no-strict-aliasing")	//także w Debug (-O0): bez optymalizacji dekodowanie może nie nadążyć za graniem
#define inline inline __attribute__((always_inline))
#define __inline__ __inline__ __attribute__((always_inline))
#endif

#define TARGET_RT_LITTLE_ENDIAN 1	//biblioteka rozpoznaje sama tylko PC

#include "../../../../../Middlewares/Third_Party/alac/EndianPortable.c"
#include "../../../../../Middlewares/Third_Party/alac/ALACBitUtilities.c"
#include "../../../../../Middlewares/Third_Party/alac/ag_dec.c"
#include "../../../../../Middlewares/Third_Party/alac/dp_dec.c"
#include "../../../../../Middlewares/Third_Party/alac/matrix_dec.c"

#endif
