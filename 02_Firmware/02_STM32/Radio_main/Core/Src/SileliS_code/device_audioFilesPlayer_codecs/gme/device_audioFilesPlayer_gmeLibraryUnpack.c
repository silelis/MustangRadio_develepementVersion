/*
 * device_audioFilesPlayer_gmeLibraryUnpack.c
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank
 *
 * Kompiluje puff 2.3 z Middlewares/Third_Party/puff (Mark Adler, licencja zlib):
 * rozpakowanie VGZ. Plik autora bez zmian.
 */

#if __has_include("../../../../../Middlewares/Third_Party/puff/puff.c")

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize ("O2")	//także w Debug (-O0)
#endif

#include <SileliS_code/device_audioFilesPlayer_codecs/gme/device_audioFilesPlayer_gmeLibrary.h>
#include "../../../../../Middlewares/Third_Party/puff/puff.c"

bool gmeLibraryUnpack(uint8_t *pOut, size_t outSize, const uint8_t *pPacked, size_t packedSize) {
	unsigned long outLength = (unsigned long) outSize;
	unsigned long packedLength = (unsigned long) packedSize;
	return (puff(pOut, &outLength, pPacked, &packedLength) == 0) && (outLength == outSize);
}

#endif
