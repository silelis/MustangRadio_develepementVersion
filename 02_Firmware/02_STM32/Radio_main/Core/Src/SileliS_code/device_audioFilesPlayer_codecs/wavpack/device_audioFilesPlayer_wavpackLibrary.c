/*
 * device_audioFilesPlayer_wavpackLibrary.c
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Kompiluje dekoder WavPack z Middlewares/Third_Party/wavpack. Są to pliki
 * autora (tylko te potrzebne do dekodowania; zmieniony i oznaczony jest tylko
 * unpack_seek.c: skoki z małym buforem), licencja BSD (COPYING):
 * https://github.com/dbry/WavPack, commit
 * 1ee7bb751b5360bc748145b7e015481e2257703d.
 *
 * DLACZEGO TAK: katalogu biblioteki CubeIDE sam nie kompiluje (wykluczony w
 * .cproject), więc optymalizację można włączyć tutaj.
 */

#if __has_include("../../../../../Middlewares/Third_Party/wavpack/include/wavpack.h")

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize ("O2")	//także w Debug (-O0): bez optymalizacji dekodowanie może nie nadążyć za graniem
#pragma GCC optimize ("no-strict-aliasing")
#endif

#include "../../../../../Middlewares/Third_Party/wavpack/src/common_utils.c"
#include "../../../../../Middlewares/Third_Party/wavpack/src/decorr_utils.c"
#include "../../../../../Middlewares/Third_Party/wavpack/src/entropy_utils.c"
#include "../../../../../Middlewares/Third_Party/wavpack/src/open_utils.c"
#include "../../../../../Middlewares/Third_Party/wavpack/src/read_words.c"
#include "../../../../../Middlewares/Third_Party/wavpack/src/tags.c"
#include "../../../../../Middlewares/Third_Party/wavpack/src/unpack.c"
#include "../../../../../Middlewares/Third_Party/wavpack/src/unpack_floats.c"
#include "../../../../../Middlewares/Third_Party/wavpack/src/unpack_seek.c"
#include "../../../../../Middlewares/Third_Party/wavpack/src/unpack_utils.c"

#endif
