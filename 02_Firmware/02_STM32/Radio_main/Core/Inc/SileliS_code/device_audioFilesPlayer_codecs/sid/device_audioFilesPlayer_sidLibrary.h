/*
 * device_audioFilesPlayer_sidLibrary.h
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_SIDLIBRARY_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_SIDLIBRARY_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

//Biblioteka cRSID opakowana dla dekodera SID. Osobno, bo jej nagłówki mają nazwy (C, N, Z, B...) kolidujące z resztą programu.
#ifdef __cplusplus
extern "C" {
#endif
#define SID_SAMPLE_RATE 44100										//[Hz]; filtry biblioteki są policzone dla tej częstotliwości
#define SID_HEADER_SIZE 0x7C										//[B] nagłówek PSID / RSID w wersji 2 i nowszych

typedef struct sidSnapshot sidSnapshot_t;							//stan całego C64 w jednej chwili

bool sidLibraryOpen(uint8_t *pFile, size_t size);					//pFile: nagłówek SID_HEADER_SIZE i program; po powrocie niepotrzebny
void sidLibraryGenerate(int16_t *pPcm, size_t samples);				//mono
sidSnapshot_t *sidLibrarySave(void);								//NULL = brak pamięci
void sidLibraryRestore(const sidSnapshot_t *pSnapshot);
#ifdef __cplusplus
}
#endif

#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_SIDLIBRARY_H_ */
