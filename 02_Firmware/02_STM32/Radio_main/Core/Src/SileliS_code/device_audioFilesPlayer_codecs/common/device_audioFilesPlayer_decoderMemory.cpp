/*
 * device_audioFilesPlayer_decoderMemory.cpp
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank
 *
 * Pamięć jednego utworu, z której nic nie wycieka.
 *
 * PO CO: moduły MOD / XM / S3M / IT zajmują nawet kilkaset KB w setkach
 * kawałków. Każdy kawałek trafia na listę, a destruktor dekodera zwalnia całą
 * listę - także po błędzie w połowie otwierania, wyjęciu karty i zmianie menu.
 *
 * MIEJSCE DLA RADIA: utwór nie może zabrać całej pamięci, bo malloc() i new
 * wołają też inne taski (I2C, menu). Po każdym przydziale musi się jeszcze
 * zmieścić RAM_RESERVE_FOR_RADIO; jeżeli nie - przydział się nie udaje i plik
 * jest pomijany. Stosy tasków są gdzie indziej (sterta FreeRTOS).
 *
 * Gra jeden plik naraz, więc lista jest jedna.
 */

#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderMemory.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static constexpr size_t RAM_RESERVE_FOR_RADIO = 64 * 1024;			//[B] w jednym kawałku

struct alignas(8) memoryBlock_t {									//leży tuż przed pamięcią oddaną bibliotece
	memoryBlock_t *pNext;
	memoryBlock_t *pPrevious;
	size_t size;													//[B] bez tego nagłówka
};
static memoryBlock_t *pFirstBlock = nullptr;
static size_t usedBytes = 0;										//suma size; po utworze musi być 0 (podgląd w debuggerze)

/********************************************************************
 * @brief  Przydziela pamięć i dopisuje ją do listy utworu
 *
 * @param  [size] [size_t] bajtów
 *
 * @return [void*] NULL - brak pamięci albo zostałoby mniej niż
 * 			RAM_RESERVE_FOR_RADIO
 *******************************************************************/
void *decoderMemoryAlloc(size_t size) {
	if (size > SIZE_MAX - sizeof(memoryBlock_t)) {
		return nullptr;
	}
	memoryBlock_t *pBlock = (memoryBlock_t*) malloc(sizeof(memoryBlock_t) + size);
	if (pBlock == nullptr) {
		return nullptr;
	}
	void *pReserve = malloc(RAM_RESERVE_FOR_RADIO);
	free(pReserve);
	if (pReserve == nullptr) {
		free(pBlock);
		return nullptr;
	}
	pBlock->size = size;
	pBlock->pPrevious = nullptr;
	pBlock->pNext = pFirstBlock;
	if (pFirstBlock != nullptr) {
		pFirstBlock->pPrevious = pBlock;
	}
	pFirstBlock = pBlock;
	usedBytes += size;
	return pBlock + 1;
}

void *decoderMemoryCalloc(size_t count, size_t size) {
	if ((size > 0) && (count > SIZE_MAX / size)) {
		return nullptr;
	}
	void *pMemory = decoderMemoryAlloc(count * size);
	if (pMemory != nullptr) {
		memset(pMemory, 0, count * size);
	}
	return pMemory;
}

void *decoderMemoryRealloc(void *pMemory, size_t size) {
	void *pNew = decoderMemoryAlloc(size);
	if ((pNew != nullptr) && (pMemory != nullptr)) {
		const size_t oldSize = (static_cast<memoryBlock_t*>(pMemory) - 1)->size;
		memcpy(pNew, pMemory, (oldSize < size) ? oldSize : size);
		decoderMemoryFree(pMemory);
	}
	return pNew;
}

void decoderMemoryFree(void *pMemory) {
	if (pMemory == nullptr) {
		return;
	}
	memoryBlock_t *pBlock = static_cast<memoryBlock_t*>(pMemory) - 1;
	if (pBlock->pPrevious != nullptr) {
		pBlock->pPrevious->pNext = pBlock->pNext;
	} else {
		pFirstBlock = pBlock->pNext;
	}
	if (pBlock->pNext != nullptr) {
		pBlock->pNext->pPrevious = pBlock->pPrevious;
	}
	usedBytes -= pBlock->size;
	free(pBlock);
}

void decoderMemoryFreeAll(void) {
	while (pFirstBlock != nullptr) {
		decoderMemoryFree(pFirstBlock + 1);
	}
}
