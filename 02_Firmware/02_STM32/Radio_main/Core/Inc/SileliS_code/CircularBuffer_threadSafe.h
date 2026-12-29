/*
 * CircularBuffer_threadSafe.h
 *
 *  Created on: Dec 29, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_CIRCULARBUFFER_THREADSAFE_H_
#define INC_SILELIS_CODE_CIRCULARBUFFER_THREADSAFE_H_

#include "FreeRTOS.h"
#include "semphr.h"
#include <stddef.h>
#include <stdint.h>

//Bufor kołowy z dwóch połów: jeden zapisujący, jeden czytający (task albo DMA). Pełny opis: CircularBuffer_threadSafe.cpp.
//To NIE jest szablon CircularBuffer z github silelis/STM32-libs-and-drivers (tamten: po jednym elemencie, bez ochrony między taskami).
class CircularBuffer {
public:
	static constexpr uint8_t HALF_COUNT = 2;

	CircularBuffer(uint8_t *pMemory, size_t halfSize);	//pMemory: 2 * halfSize bajtów, nie jest zwalniana
	~CircularBuffer();
	CircularBuffer(const CircularBuffer&) = delete;
	CircularBuffer &operator=(const CircularBuffer&) = delete;

	//zapisujący (task)
	uint8_t *waitForFree(void);							//czeka na wolną połowę; nullptr = abort()
	bool commitWrite(size_t validBytes, bool isLast);	//połowa zapisana; false = spóźniona, DMA zagrało ciszę

	//czytający - task
	uint8_t *waitForFull(size_t *pValidBytes, bool *pIsLast);	//czeka na następną pełną połowę; nullptr = abort()
	void release(void);									//oddaje najstarszą pobraną połowę

	//czytający - DMA
	bool switchHalfFromISR(uint8_t finishedHalf, BaseType_t *pTaskWoken);	//false = następna połowa niegotowa, wyzerowana

	void abort(void);	//budzi czekające taski (stop)
	void abortFromISR(BaseType_t *pTaskWoken);	//jak abort(), z przerwania (błąd DMA)
	void reset(void);	//stan początkowy; tylko gdy nikt nie używa bufora

	size_t getHalfSize(void) const { return halfSize; }
	uint32_t getUnderrunCount(void) const { return underrunCount; }	//ile razy DMA zagrało ciszę

private:
	uint8_t *const pMemory;
	const size_t halfSize;
	StaticSemaphore_t freeSemaphoreMemory[HALF_COUNT];	//pamięć semaforów w obiekcie - tworzenie nie może się nie udać
	StaticSemaphore_t fullSemaphoreMemory[HALF_COUNT];
	SemaphoreHandle_t freeSemaphore[HALF_COUNT];		//połowa wolna: czytający -> zapisujący
	SemaphoreHandle_t fullSemaphore[HALF_COUNT];		//połowa pełna: zapisujący -> czytający
	volatile bool full[HALF_COUNT];			//połowa ma dane do odczytu (dla przerwania DMA)
	volatile bool skipped[HALF_COUNT];		//DMA zaczęło tę połowę, zanim zapisujący skończył
	size_t validBytes[HALF_COUNT];
	bool last[HALF_COUNT];					//ostatnie dane (koniec pliku)
	uint8_t writeHalf;		//tylko zapisujący
	uint8_t readHalf;		//tylko czytający: następna do pobrania
	uint8_t releaseHalf;	//tylko czytający: następna do oddania
	volatile bool aborted;
	volatile uint32_t underrunCount;
};

#endif /* INC_SILELIS_CODE_CIRCULARBUFFER_THREADSAFE_H_ */
