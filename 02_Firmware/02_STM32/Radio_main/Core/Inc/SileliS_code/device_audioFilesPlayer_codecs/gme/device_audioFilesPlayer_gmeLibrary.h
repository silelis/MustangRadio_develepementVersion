/*
 * device_audioFilesPlayer_gmeLibrary.h
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_GMELIBRARY_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_GMELIBRARY_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

//Biblioteka Game Music Emu opakowana dla dekodera muzyki z gier. Opis: device_audioFilesPlayer_gmeLibrary.cpp.
#ifdef __cplusplus
extern "C" {
#endif
#define GME_FILE_PADDING 8											//[B] zer za plikiem: ostatnie polecenie uszkodzonego VGM może być ucięte

typedef struct {
	uint32_t sampleRate;											//[Hz]; dźwięk zawsze stereo
	uint64_t samples;												//czas utworu w próbkach na kanał
} gmeLibraryInfo_t;

bool gmeLibraryOpen(uint8_t *pFile, size_t size, uint32_t defaultSeconds, gmeLibraryInfo_t *pInfo);
																	//pFile: cały plik i GME_FILE_PADDING, z decoderMemoryAlloc(); przejmuje go
																	//biblioteka. defaultSeconds: czas, gdy nie ma go w pliku
void gmeLibraryGenerate(int16_t *pPcm, size_t samples);
size_t gmeLibraryGetBufferedSamples(void);							//ile gotowych próbek na kanał czeka w bibliotece
bool gmeLibraryGetState(size_t number, void **ppMemory, size_t *pSize);	//kolejne kawałki pamięci zmienianej w czasie grania; false = nie ma więcej

bool gmeLibraryUnpack(uint8_t *pOut, size_t outSize, const uint8_t *pPacked, size_t packedSize);	//deflate; false = uszkodzone dane

//Tylko dla plików ...Library*: pamięć biblioteki, dopisywana do stanu z gmeLibraryGetState()
void *gmeLibraryRealloc(void *pMemory, size_t size);
void gmeLibraryFree(void *pMemory);
#ifdef __cplusplus
}
#endif

#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_GMELIBRARY_H_ */
