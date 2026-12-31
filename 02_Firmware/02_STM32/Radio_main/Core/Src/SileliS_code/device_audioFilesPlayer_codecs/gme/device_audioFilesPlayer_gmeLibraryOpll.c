/*
 * device_audioFilesPlayer_gmeLibraryOpll.c
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank
 *
 * Kompiluje emu2413 (licencja MIT, gme/ext/LICENSE): układ FM YM2413 / VRC7.
 * Osobno od device_audioFilesPlayer_gmeLibrary.cpp, bo to C i ma te same nazwy
 * stałych co emulator YM2612.
 */

#if __has_include("../../../../../Middlewares/Third_Party/game-music-emu/gme/Music_Emu.h")

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize ("O2")	//także w Debug (-O0): bez optymalizacji dekodowanie może nie nadążyć za graniem
#define inline inline __attribute__((always_inline))	//w Debug (-O0) GCC nie wstawia zwykłych inline
#endif

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderMemory.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/gme/device_audioFilesPlayer_gmeLibrary.h>

static void *allocChip(size_t size) {
	void *pMemory = gmeLibraryRealloc(NULL, size);
	if (pMemory != NULL) {
		memset(pMemory, 0, size);
	}
	return pMemory;
}
#define calloc(count, size) allocChip((count) * (size))
#define free gmeLibraryFree
#define EMU2413_TABLES_ALLOC decoderMemoryAlloc	//tablice nie zmieniają się w czasie grania, więc nie są częścią stanu

#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/ext/panning.c"
#undef PI
#include "../../../../../Middlewares/Third_Party/game-music-emu/gme/ext/emu2413.c"

#endif
