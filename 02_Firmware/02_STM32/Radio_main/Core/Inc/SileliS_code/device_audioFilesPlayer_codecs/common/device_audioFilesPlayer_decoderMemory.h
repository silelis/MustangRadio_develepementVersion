/*
 * device_audioFilesPlayer_decoderMemory.h
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_DECODERMEMORY_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_DECODERMEMORY_H_

#include <stddef.h>

//Pamięć jednego utworu dla bibliotek, które trzymają w RAM próbki albo cały plik (muzyka retro). Zwykłe funkcje C, bo wołają je
//biblioteki przez #define malloc... w swoim pliku ...Library.c. Opis: device_audioFilesPlayer_decoderMemory.cpp.
#ifdef __cplusplus
extern "C" {
#endif
void *decoderMemoryAlloc(size_t size);								//NULL = brak pamięci albo zostałoby za mało dla radia
void *decoderMemoryCalloc(size_t count, size_t size);				//wyzerowana
void *decoderMemoryRealloc(void *pMemory, size_t size);				//NULL = stary blok zostaje
void decoderMemoryFree(void *pMemory);
void decoderMemoryFreeAll(void);									//destruktor dekodera: zwalnia wszystko, czego biblioteka nie oddała
#ifdef __cplusplus
}
#endif

#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_DECODERMEMORY_H_ */
