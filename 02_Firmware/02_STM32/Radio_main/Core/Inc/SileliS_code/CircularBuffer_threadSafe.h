/*
 * CircularBuffer_threadSafe.h
 *
 *  Created on: Dec 29, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_CIRCULARBUFFER_THREADSAFE_H_
#define INC_SILELIS_CODE_CIRCULARBUFFER_THREADSAFE_H_

#include <SileliS_code/enums_structs/CircularBuffer_threadSafe_enums_structs.h>
																//typy klasy
#include "FreeRTOS.h"
#include "semphr.h"
#include <stddef.h>
#include <stdint.h>

//Bufor kołowy z dwóch połów: jeden zapisujący, jeden czytający (task albo DMA). Pełny opis: CircularBuffer_threadSafe.cpp.
//To NIE jest szablon CircularBuffer z github silelis/STM32-libs-and-drivers (tamten: po jednym elemencie, bez ochrony między taskami).
//Enumy i struktury: CircularBuffer_threadSafe_enums_structs.h - są częścią klasy.
class CircularBuffer : public CircularBufferTypes {
public:
	static constexpr uint8_t HALF_COUNT = 2;

	CircularBuffer(uint8_t *pMemory, size_t halfSize);			//pMemory: 2 * halfSize bajtów, nie jest zwalniana
	~CircularBuffer();
	CircularBuffer(const CircularBuffer&) = delete;
	CircularBuffer &operator=(const CircularBuffer&) = delete;

	//zapisujący (task)
	uint8_t *waitForFree(void);									//czeka na wolną połowę; nullptr = abort()
	bool commitWrite(size_t validBytes, bool isLast);			//połowa zapisana; false = spóźniona, DMA zagrało ciszę

	//czytający - task
	uint8_t *waitForFull(size_t *pValidBytes, bool *pIsLast);	//czeka na następną pełną połowę; nullptr = abort()
	void release(void);											//oddaje najstarszą pobraną połowę

	//czytający - DMA
	bool switchHalfFromISR(uint8_t finishedHalf, BaseType_t *pTaskWoken);
																//false = następna połowa niegotowa, wyzerowana

	void abort(void);											//budzi czekające taski (stop)
	void abortFromISR(BaseType_t *pTaskWoken);					//jak abort(), z przerwania (błąd DMA)
	void reset(void);											//stan początkowy; tylko gdy nikt nie używa bufora

	size_t getHalfSize(void) const { return halfSize; }
	uint32_t getUnderrunCount(void) const { return workingVariables.underrunCount; }
																//ile razy DMA zagrało ciszę

private:
	uint8_t *const pMemory;
	const size_t halfSize;
	half_t halves[HALF_COUNT];
	workingVariables_t workingVariables;
};

#endif /* INC_SILELIS_CODE_CIRCULARBUFFER_THREADSAFE_H_ */
