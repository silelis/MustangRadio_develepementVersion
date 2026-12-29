/*
 * CircularBuffer_threadSafe_enums_structs.h
 *
 *  Created on: Dec 29, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_CIRCULARBUFFER_THREADSAFE_ENUMS_STRUCTS_H_
#define INC_SILELIS_CODE_CIRCULARBUFFER_THREADSAFE_ENUMS_STRUCTS_H_

#include "FreeRTOS.h"
#include "semphr.h"
#include <stddef.h>
#include <stdint.h>

//Enumy i struktury klasy CircularBuffer - osobno, żeby deklaracja klasy była krótka. CircularBuffer po nich dziedziczy,
//więc są jej częścią. Same definicje typów: nie zajmują pamięci, nie tworzyć obiektu tej klasy.
class CircularBufferTypes {
protected:										//tylko dla CircularBuffer
	struct half_t {								//jedna połowa bufora
		StaticSemaphore_t freeSemaphoreMemory;	//pamięć semaforów w obiekcie - tworzenie nie może się nie udać
		StaticSemaphore_t fullSemaphoreMemory;
		SemaphoreHandle_t freeSemaphore;		//połowa wolna: czytający -> zapisujący
		SemaphoreHandle_t fullSemaphore;		//połowa pełna: zapisujący -> czytający
		volatile bool full;						//połowa ma dane do odczytu (dla przerwania DMA)
		volatile bool skipped;					//DMA zaczęło tę połowę, zanim zapisujący skończył
		size_t validBytes;
		bool last;								//ostatnie dane (koniec pliku)
	};
	struct workingVariables_t {					//wartości początkowe: reset()
		uint8_t writeHalf;						//tylko zapisujący
		uint8_t readHalf;						//tylko czytający: następna do pobrania
		uint8_t releaseHalf;					//tylko czytający: następna do oddania
		volatile bool aborted;
		volatile uint32_t underrunCount;
	};
};

#endif /* INC_SILELIS_CODE_CIRCULARBUFFER_THREADSAFE_ENUMS_STRUCTS_H_ */
