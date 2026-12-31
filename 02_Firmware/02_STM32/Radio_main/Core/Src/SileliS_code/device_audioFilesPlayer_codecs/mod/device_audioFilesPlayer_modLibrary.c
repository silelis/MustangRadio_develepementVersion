/*
 * device_audioFilesPlayer_modLibrary.c
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank
 *
 * Kompiluje libxmp-lite 4.6.2 z Middlewares/Third_Party/libxmp-lite: moduły
 * MOD, XM, S3M i IT. Licencja MIT (README): https://xmp.sourceforge.net. Pliki
 * autorów bez zmian (tylko potrzebne; xmp.h leży obok nich).
 *
 * DLACZEGO TAK: katalogu biblioteki CubeIDE sam nie kompiluje (wykluczony w
 * .cproject), więc optymalizację można włączyć tutaj. Pamięć biblioteki idzie
 * przez decoderMemory - patrz device_audioFilesPlayer_decoderMemory.cpp.
 */

#if __has_include("../../../../../Middlewares/Third_Party/libxmp-lite/xmp.h")

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize ("O2")	//także w Debug (-O0): bez optymalizacji dekodowanie może nie nadążyć za graniem
#pragma GCC optimize ("no-strict-aliasing")
#define inline inline __attribute__((always_inline))	//w Debug (-O0) GCC nie wstawia zwykłych inline
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderMemory.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/mod/device_audioFilesPlayer_modLibrary.h>
#define malloc decoderMemoryAlloc
#define calloc decoderMemoryCalloc
#define realloc decoderMemoryRealloc
#define free decoderMemoryFree

#undef DEBUG	//w Debug biblioteka pisałaby swoje komunikaty przez printf
#define LIBXMP_CORE_PLAYER	//tylko MOD, XM, S3M, IT
#include "../../../../../Middlewares/Third_Party/libxmp-lite/xmp.h"
//Bufory miksera: biblioteka liczy je dla 49 kHz z zapasem i bierze 148 KB. Najdłuższy takt przy MOD_SAMPLE_RATE i 20 BPM to 2,5 * 44100 / 20 = 5512
//próbek na kanał, czyli starczą 66 KB.
#undef XMP_MAX_FRAMESIZE
#define XMP_MAX_FRAMESIZE (2 * (5 * MOD_SAMPLE_RATE / (2 * XMP_MIN_BPM) + 1))

#include "../../../../../Middlewares/Third_Party/libxmp-lite/control.c"
#include "../../../../../Middlewares/Third_Party/libxmp-lite/dataio.c"
#include "../../../../../Middlewares/Third_Party/libxmp-lite/effects.c"
#include "../../../../../Middlewares/Third_Party/libxmp-lite/filter.c"
#include "../../../../../Middlewares/Third_Party/libxmp-lite/flow.c"
#include "../../../../../Middlewares/Third_Party/libxmp-lite/format.c"
#include "../../../../../Middlewares/Third_Party/libxmp-lite/hio.c"
#include "../../../../../Middlewares/Third_Party/libxmp-lite/lfo.c"
#include "../../../../../Middlewares/Third_Party/libxmp-lite/load.c"
#include "../../../../../Middlewares/Third_Party/libxmp-lite/load_helpers.c"
#define CAN_READ CAN_READ_memio	//taka sama nazwa funkcji lokalnej jest w mdataio.h
#include "../../../../../Middlewares/Third_Party/libxmp-lite/memio.c"
#undef CAN_READ
#include "../../../../../Middlewares/Third_Party/libxmp-lite/misc.c"
#include "../../../../../Middlewares/Third_Party/libxmp-lite/mix_all.c"
#include "../../../../../Middlewares/Third_Party/libxmp-lite/mixer.c"
#include "../../../../../Middlewares/Third_Party/libxmp-lite/period.c"
#include "../../../../../Middlewares/Third_Party/libxmp-lite/player.c"
#include "../../../../../Middlewares/Third_Party/libxmp-lite/read_event.c"
#define time(pResult) 1	//ziarno liczb losowych; STM32 nie ma time(), a stałe ziarno = utwór brzmi zawsze tak samo
#include "../../../../../Middlewares/Third_Party/libxmp-lite/rng.c"
#undef time
#include "../../../../../Middlewares/Third_Party/libxmp-lite/scan.c"
#include "../../../../../Middlewares/Third_Party/libxmp-lite/smix.c"
#include "../../../../../Middlewares/Third_Party/libxmp-lite/virtual.c"
#include "../../../../../Middlewares/Third_Party/libxmp-lite/loaders/common.c"
#include "../../../../../Middlewares/Third_Party/libxmp-lite/loaders/it_load.c"
#include "../../../../../Middlewares/Third_Party/libxmp-lite/loaders/itsex.c"
#include "../../../../../Middlewares/Third_Party/libxmp-lite/loaders/mod_load.c"
#define fx fx_s3m	//te same nazwy lokalne są w it_load.c
#define xlat_fx xlat_fx_s3m
#include "../../../../../Middlewares/Third_Party/libxmp-lite/loaders/s3m_load.c"
#undef fx
#undef xlat_fx
#include "../../../../../Middlewares/Third_Party/libxmp-lite/loaders/sample.c"
#include "../../../../../Middlewares/Third_Party/libxmp-lite/loaders/xm_load.c"

//Zamiast filetype.c: otwierania po nazwie pliku nie używamy (robi to audioFilesPlayerDecoderFile)
int libxmp_get_filetype(const char *path) {
	(void) path;
	return XMP_FILETYPE_NONE;
}

#endif
