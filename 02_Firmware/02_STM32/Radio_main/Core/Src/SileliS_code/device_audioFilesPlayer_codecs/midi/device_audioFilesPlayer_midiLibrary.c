/*
 * device_audioFilesPlayer_midiLibrary.c
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Kompiluje syntezator MIDI Sonivox EAS z Middlewares/Third_Party/sonivox.
 * Pliki autorów bez zmian (tylko potrzebne do grania .mid), licencja Apache 2.0
 * (LICENSE, NOTICE): https://github.com/EmbeddedSynth/sonivox, commit
 * 86bd07341078084cb9f224b9e7d508fbf4751af0. Nasze są tam eas_options.h,
 * eas_version.h i eas_visibility.h - zwykle tworzy je CMake.
 *
 * DLACZEGO TAK: katalogu biblioteki CubeIDE sam nie kompiluje (wykluczony w
 * .cproject), więc optymalizację można włączyć tutaj.
 *
 * Na dole pliku: dostęp biblioteki do pamięci i pliku (funkcje EAS_HW...),
 * który każdy program pisze po swojemu.
 */

#if __has_include("../../../../../Middlewares/Third_Party/sonivox/arm-wt-22k/host_src/eas.h")

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize ("O2")	//także w Debug (-O0): bez optymalizacji dekodowanie może nie nadążyć za graniem
#pragma GCC optimize ("no-strict-aliasing")
#endif

#include <stdlib.h>
#include <string.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderMemory.h>

#include "../../../../../Middlewares/Third_Party/sonivox/arm-wt-22k/lib_src/eas_chorus.c"
#include "../../../../../Middlewares/Third_Party/sonivox/arm-wt-22k/lib_src/eas_filter.c"
#include "../../../../../Middlewares/Third_Party/sonivox/arm-wt-22k/lib_src/eas_flog.c"
#include "../../../../../Middlewares/Third_Party/sonivox/arm-wt-22k/lib_src/eas_math.c"
#include "../../../../../Middlewares/Third_Party/sonivox/arm-wt-22k/lib_src/eas_midi.c"
#include "../../../../../Middlewares/Third_Party/sonivox/arm-wt-22k/lib_src/eas_mixbuf.c"
#include "../../../../../Middlewares/Third_Party/sonivox/arm-wt-22k/lib_src/eas_mixer.c"
#include "../../../../../Middlewares/Third_Party/sonivox/arm-wt-22k/lib_src/eas_pan.c"
#include "../../../../../Middlewares/Third_Party/sonivox/arm-wt-22k/lib_src/eas_pcm.c"
#include "../../../../../Middlewares/Third_Party/sonivox/arm-wt-22k/lib_src/eas_public.c"
#include "../../../../../Middlewares/Third_Party/sonivox/arm-wt-22k/lib_src/eas_reverb.c"
#include "../../../../../Middlewares/Third_Party/sonivox/arm-wt-22k/lib_src/eas_smf.c"
#include "../../../../../Middlewares/Third_Party/sonivox/arm-wt-22k/lib_src/eas_tonecontrol.c"
#include "../../../../../Middlewares/Third_Party/sonivox/arm-wt-22k/lib_src/eas_voicemgt.c"
#include "../../../../../Middlewares/Third_Party/sonivox/arm-wt-22k/lib_src/eas_wtengine.c"
#include "../../../../../Middlewares/Third_Party/sonivox/arm-wt-22k/lib_src/eas_wtsynth.c"
#include "../../../../../Middlewares/Third_Party/sonivox/arm-wt-22k/lib_src/wt_200k_G.c"

void EAS_Report(int severity, const char *fmt, ...) {	//komunikaty biblioteki - pomijane
	(void) severity;
	(void) fmt;
}

void EAS_ReportEx(int severity, unsigned long hashCode, int serialNum, ...) {
	(void) severity;
	(void) hashCode;
	(void) serialNum;
}

typedef struct eas_hw_file_tag {
	EAS_FILE source;
	EAS_I32 position;
} EAS_HW_FILE;

EAS_RESULT EAS_HWInit(EAS_HW_DATA_HANDLE *pHWInstData) {
	*pHWInstData = NULL;
	return EAS_SUCCESS;
}

EAS_RESULT EAS_HWShutdown(EAS_HW_DATA_HANDLE hwInstData) {
	(void) hwInstData;
	return EAS_SUCCESS;
}

//A2 (MIDI przy braku RAM gubił pamięć na stałe): EAS_Init() kończy się wtedy błędem i nie oddaje tego, co już wziął. Wspólna
//pamięć dekoderów pamięta każdy blok - resztę zwalnia destruktor dekodera (decoderMemoryFreeAll()).
void *EAS_HWMalloc(EAS_HW_DATA_HANDLE hwInstData, EAS_I32 size) {
	(void) hwInstData;
	return (size > 0) ? decoderMemoryAlloc((size_t) size) : NULL;
}

void EAS_HWFree(EAS_HW_DATA_HANDLE hwInstData, void *p) {
	(void) hwInstData;
	decoderMemoryFree(p);
}

void *EAS_HWMemCpy(void *s1, const void *s2, EAS_I32 n) {
	return memcpy(s1, s2, (size_t) n);
}

void *EAS_HWMemSet(void *s, int c, EAS_I32 n) {
	return (s != NULL) ? memset(s, c, (size_t) n) : NULL;	//A2: SMF_CheckFileType() zeruje pamięć przed sprawdzeniem, czy ją dostał
}

EAS_I32 EAS_HWMemCmp(const void *s1, const void *s2, EAS_I32 n) {
	return (EAS_I32) memcmp(s1, s2, (size_t) n);
}

EAS_RESULT EAS_HWOpenFile(EAS_HW_DATA_HANDLE hwInstData, EAS_FILE_LOCATOR locator, EAS_FILE_HANDLE *pFile, EAS_FILE_MODE mode) {
	(void) mode;
	*pFile = (EAS_FILE_HANDLE) EAS_HWMalloc(hwInstData, sizeof(EAS_HW_FILE));
	if (*pFile == NULL) {
		return EAS_ERROR_MALLOC_FAILED;
	}
	(*pFile)->source = *locator;
	(*pFile)->position = 0;
	return EAS_SUCCESS;
}

EAS_RESULT EAS_HWReadFile(EAS_HW_DATA_HANDLE hwInstData, EAS_FILE_HANDLE file, void *pBuffer, EAS_I32 n, EAS_I32 *pBytesRead) {
	(void) hwInstData;
	const EAS_I32 count = (n > 0) ? file->source.readAt(file->source.handle, pBuffer, (int) file->position, (int) n) : 0;
	file->position += count;
	if (pBytesRead != NULL) {
		*pBytesRead = count;
	}
	return (count == n) ? EAS_SUCCESS : EAS_EOF;
}

EAS_RESULT EAS_HWGetByte(EAS_HW_DATA_HANDLE hwInstData, EAS_FILE_HANDLE file, void *p) {
	return EAS_HWReadFile(hwInstData, file, p, 1, NULL);
}

EAS_RESULT EAS_HWGetWord(EAS_HW_DATA_HANDLE hwInstData, EAS_FILE_HANDLE file, void *p, EAS_BOOL msbFirst) {
	uint8_t data[2] = { 0 };
	const EAS_RESULT result = EAS_HWReadFile(hwInstData, file, data, sizeof(data), NULL);
	*(EAS_U16*) p = msbFirst ? (EAS_U16) ((data[0] << 8) | data[1]) : (EAS_U16) ((data[1] << 8) | data[0]);
	return result;
}

EAS_RESULT EAS_HWGetDWord(EAS_HW_DATA_HANDLE hwInstData, EAS_FILE_HANDLE file, void *p, EAS_BOOL msbFirst) {
	uint8_t data[4] = { 0 };
	const EAS_RESULT result = EAS_HWReadFile(hwInstData, file, data, sizeof(data), NULL);
	EAS_U32 value = 0;
	for (int i = 0; i < 4; i++) {
		value = (value << 8) | data[msbFirst ? i : (3 - i)];
	}
	*(EAS_U32*) p = value;
	return result;
}

EAS_RESULT EAS_HWFilePos(EAS_HW_DATA_HANDLE hwInstData, EAS_FILE_HANDLE file, EAS_I32 *pPosition) {
	(void) hwInstData;
	*pPosition = file->position;
	return EAS_SUCCESS;
}

EAS_RESULT EAS_HWFileSeek(EAS_HW_DATA_HANDLE hwInstData, EAS_FILE_HANDLE file, EAS_I32 position) {
	(void) hwInstData;
	if ((position < 0) || (position > file->source.size(file->source.handle))) {
		return EAS_ERROR_FILE_SEEK;
	}
	file->position = position;
	return EAS_SUCCESS;
}

EAS_RESULT EAS_HWFileSeekOfs(EAS_HW_DATA_HANDLE hwInstData, EAS_FILE_HANDLE file, EAS_I32 position) {
	const long long target = (long long) file->position + position;	//długość z uszkodzonego pliku może przepełnić 32 bity
	if ((target < 0) || (target > file->source.size(file->source.handle))) {
		return EAS_ERROR_FILE_SEEK;
	}
	return EAS_HWFileSeek(hwInstData, file, (EAS_I32) target);
}

EAS_RESULT EAS_HWFileLength(EAS_HW_DATA_HANDLE hwInstData, EAS_FILE_HANDLE file, EAS_I32 *pLength) {
	(void) hwInstData;
	*pLength = file->source.size(file->source.handle);
	return EAS_SUCCESS;
}

EAS_RESULT EAS_HWDupHandle(EAS_HW_DATA_HANDLE hwInstData, EAS_FILE_HANDLE file, EAS_FILE_HANDLE *pFile) {
	const EAS_RESULT result = EAS_HWOpenFile(hwInstData, &file->source, pFile, EAS_FILE_READ);
	if (result == EAS_SUCCESS) {
		(*pFile)->position = file->position;
	}
	return result;
}

EAS_RESULT EAS_HWCloseFile(EAS_HW_DATA_HANDLE hwInstData, EAS_FILE_HANDLE file) {
	EAS_HWFree(hwInstData, file);
	return EAS_SUCCESS;
}

EAS_RESULT EAS_HWVibrate(EAS_HW_DATA_HANDLE hwInstData, EAS_BOOL state) {	//z telefonów - w radiu nic nie robi (także dwie niżej)
	(void) hwInstData;
	(void) state;
	return EAS_SUCCESS;
}

EAS_RESULT EAS_HWLED(EAS_HW_DATA_HANDLE hwInstData, EAS_BOOL state) {
	return EAS_HWVibrate(hwInstData, state);
}

EAS_RESULT EAS_HWBackLight(EAS_HW_DATA_HANDLE hwInstData, EAS_BOOL state) {
	return EAS_HWVibrate(hwInstData, state);
}

EAS_BOOL EAS_HWYield(EAS_HW_DATA_HANDLE hwInstData) {
	(void) hwInstData;
	return EAS_FALSE;
}

#endif
