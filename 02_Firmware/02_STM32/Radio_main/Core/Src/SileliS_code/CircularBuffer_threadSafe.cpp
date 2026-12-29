/*
 * CircularBuffer_threadSafe.cpp
 *
 *  Created on: Dec 29, 2026
 *      Author: dbank
 *
 * Bufor kołowy z dwóch połów, bezpieczny między taskami i przerwaniem DMA.
 *
 * KTO DO CZEGO MA PRAWO: połowa należy albo do zapisującego (od waitForFree()
 * do commitWrite()), albo do czytającego (od waitForFull() do release(); przy
 * DMA - od commitWrite() do switchHalfFromISR()). Osobny semafor binarny na
 * każdą połowę - dwa sygnały na jednym semaforze zlałyby się w jeden.
 *
 * Czytający task może trzymać obie połowy naraz (ramka MP3 na granicy).
 */

#include <SileliS_code/CircularBuffer_threadSafe.h>
#include "task.h"	//taskENTER_CRITICAL
#include <assert.h>
#include <string.h>

/********************************************************************
 * @brief  Konstruktor: obie połowy wolne
 *
 * @param  [pMemory] [uint8_t*] pamięć 2 * halfSize bajtów; dla DMA -
 * 			tablica z makrem DMA_NOCACHE (hwConfigFile.h)
 * @param  [halfSize] [size_t] rozmiar połowy [B]
 *******************************************************************/
CircularBuffer::CircularBuffer(uint8_t *pMemory, size_t halfSize) :
		pMemory(pMemory), halfSize(halfSize) {
	assert(pMemory);
	assert(halfSize > 0);
	for (uint8_t i = 0; i < HALF_COUNT; i++) {
		halves[i].freeSemaphore = xSemaphoreCreateBinaryStatic(&halves[i].freeSemaphoreMemory);
		halves[i].fullSemaphore = xSemaphoreCreateBinaryStatic(&halves[i].fullSemaphoreMemory);
	}
	reset();
}

/********************************************************************
 * @brief  Destruktor: usuwa semafory, pamięci danych nie zwalnia
 *
 * @note   Najpierw zakończyć taski i DMA, które używają bufora.
 *******************************************************************/
CircularBuffer::~CircularBuffer() {
	for (uint8_t i = 0; i < HALF_COUNT; i++) {
		vSemaphoreDelete(halves[i].freeSemaphore);
		vSemaphoreDelete(halves[i].fullSemaphore);
	}
}

/********************************************************************
 * @brief  Powrót do stanu początkowego: obie połowy wolne i wyzerowane
 *
 * @note   Tylko gdy żaden task ani DMA nie używa bufora. Zeruje pamięć,
 * 			bo RAM_DMA nie jest zerowany przy starcie radia.
 *******************************************************************/
void CircularBuffer::reset(void) {
	memset(pMemory, 0, HALF_COUNT * halfSize);
	for (uint8_t i = 0; i < HALF_COUNT; i++) {
		halves[i].full = false;
		halves[i].skipped = false;
		halves[i].validBytes = 0;
		halves[i].last = false;
		xSemaphoreTake(halves[i].fullSemaphore, 0);
		xSemaphoreGive(halves[i].freeSemaphore);	//już wolna - wynik pdFALSE bez znaczenia
	}
	workingVariables.writeHalf = 0;
	workingVariables.readHalf = 0;
	workingVariables.releaseHalf = 0;
	workingVariables.underrunCount = 0;
	workingVariables.aborted = false;
}

/********************************************************************
 * @brief  Zapisujący: czeka na wolną połowę
 *
 * @return [uint8_t*] początek połowy (getHalfSize() bajtów);
 * 			nullptr - abort(), zakończyć pracę
 *
 * @note   Po zapisie zawsze commitWrite(). Przy błędzie odczytu pliku
 * 			nie wołać commitWrite(), tylko abort().
 *******************************************************************/
uint8_t *CircularBuffer::waitForFree(void) {
	if (workingVariables.aborted) {
		return nullptr;
	}
	xSemaphoreTake(halves[workingVariables.writeHalf].freeSemaphore, portMAX_DELAY);
	return workingVariables.aborted ? nullptr : &pMemory[workingVariables.writeHalf * halfSize];
}

/********************************************************************
 * @brief  Zapisujący: połowa gotowa do odczytu
 *
 * @param  [validBytes] [size_t] ile bajtów jest ważnych
 * @param  [isLast] [bool] true = więcej danych nie będzie (koniec pliku)
 *
 * @return [bool]
 * @retval [true] połowa przekazana czytającemu
 * @retval [false] za późno: DMA już zaczęło tę połowę i gra ciszę; te
 * 			dane przepadają, następne trafią do kolejnej połowy
 *
 * @note   Sekcja krytyczna: przerwanie DMA nie może wejść między
 * 			sprawdzenie skipped a ustawienie full.
 *******************************************************************/
bool CircularBuffer::commitWrite(size_t validBytes, bool isLast) {
	assert(validBytes <= halfSize);
	const uint8_t half = workingVariables.writeHalf;
	workingVariables.writeHalf = (workingVariables.writeHalf + 1) % HALF_COUNT;
	halves[half].validBytes = validBytes;
	halves[half].last = isLast;
	taskENTER_CRITICAL();
	const bool inTime = !halves[half].skipped;
	halves[half].skipped = false;
	halves[half].full = inTime;
	taskEXIT_CRITICAL();
	if (inTime) {
		xSemaphoreGive(halves[half].fullSemaphore);
	}
	return inTime;
}

/********************************************************************
 * @brief  Czytający task: czeka na następną pełną połowę
 *
 * @param  [pValidBytes] [size_t*] wynik: liczba ważnych bajtów
 * @param  [pIsLast] [bool*] wynik: true = ostatnie dane
 *
 * @return [uint8_t*] początek połowy; nullptr - abort()
 *
 * @note   Wolno pobrać drugą połowę przed oddaniem pierwszej; trzeciej
 * 			nie (task czekałby bez końca) - najpierw release().
 *******************************************************************/
uint8_t *CircularBuffer::waitForFull(size_t *pValidBytes, bool *pIsLast) {
	assert(pValidBytes);
	assert(pIsLast);
	if (workingVariables.aborted) {
		return nullptr;
	}
	const uint8_t half = workingVariables.readHalf;
	xSemaphoreTake(halves[half].fullSemaphore, portMAX_DELAY);
	if (workingVariables.aborted) {
		return nullptr;
	}
	workingVariables.readHalf = (workingVariables.readHalf + 1) % HALF_COUNT;
	*pValidBytes = halves[half].validBytes;
	*pIsLast = halves[half].last;
	return &pMemory[half * halfSize];
}

/********************************************************************
 * @brief  Czytający task: oddaje najstarszą pobraną połowę
 *
 * @note   Raz na każde udane waitForFull(), gdy zużyty jest ostatni
 * 			bajt połowy.
 *******************************************************************/
void CircularBuffer::release(void) {
	const uint8_t half = workingVariables.releaseHalf;
	workingVariables.releaseHalf = (workingVariables.releaseHalf + 1) % HALF_COUNT;
	halves[half].full = false;
	xSemaphoreGive(halves[half].freeSemaphore);
}

/********************************************************************
 * @brief  Czytający DMA: połowa zagrana, DMA zaczyna drugą
 *
 * Zagrana połowa wraca do zapisującego. Druga niegotowa -> zera (cisza
 * zamiast starego dźwięku) i licznik underrunCount.
 *
 * @param  [finishedHalf] [uint8_t] 0 - przerwanie "połowa",
 * 			1 - przerwanie "koniec"
 * @param  [pTaskWoken] [BaseType_t*] do portYIELD_FROM_ISR()
 *
 * @return [bool]
 * @retval [true] druga połowa gotowa
 * @retval [false] druga połowa niegotowa - DMA gra ciszę
 *
 * @note   Tylko z przerwania DMA o priorytecie nie wyższym niż
 * 			configMAX_SYSCALL_INTERRUPT_PRIORITY.
 *******************************************************************/
bool CircularBuffer::switchHalfFromISR(uint8_t finishedHalf, BaseType_t *pTaskWoken) {
	const uint8_t nextHalf = (finishedHalf + 1) % HALF_COUNT;
	halves[finishedHalf].full = false;
	xSemaphoreGiveFromISR(halves[finishedHalf].freeSemaphore, pTaskWoken);
	if (halves[nextHalf].full) {
		return true;
	}
	if (xSemaphoreTakeFromISR(halves[nextHalf].freeSemaphore, pTaskWoken) != pdTRUE) {
		halves[nextHalf].skipped = true;	//zapisujący właśnie ją wypełnia - commitWrite() zwróci false
	}
	memset(&pMemory[nextHalf * halfSize], 0, halfSize);
	workingVariables.underrunCount = workingVariables.underrunCount + 1;
	return false;
}

/********************************************************************
 * @brief  Stop: budzi taski czekające w waitForFree() / waitForFull()
 *
 * @note   Dowolny task. Od tej chwili obie funkcje zwracają nullptr, aż
 * 			do reset().
 *******************************************************************/
void CircularBuffer::abort(void) {
	workingVariables.aborted = true;
	for (uint8_t i = 0; i < HALF_COUNT; i++) {
		xSemaphoreGive(halves[i].freeSemaphore);
		xSemaphoreGive(halves[i].fullSemaphore);
	}
}

/********************************************************************
 * @brief  Stop z przerwania: jak abort()
 *
 * PO CO: po błędzie DMA nie ma już przerwań "połowa" / "koniec" - bez
 * obudzenia zapisujący czekałby w waitForFree() bez końca.
 *
 * @param  [pTaskWoken] [BaseType_t*] do portYIELD_FROM_ISR()
 *
 * @return NONE
 *
 * @note   Tylko z przerwania o priorytecie nie wyższym niż
 * 			configMAX_SYSCALL_INTERRUPT_PRIORITY.
 *******************************************************************/
void CircularBuffer::abortFromISR(BaseType_t *pTaskWoken) {
	workingVariables.aborted = true;
	for (uint8_t i = 0; i < HALF_COUNT; i++) {
		xSemaphoreGiveFromISR(halves[i].freeSemaphore, pTaskWoken);
		xSemaphoreGiveFromISR(halves[i].fullSemaphore, pTaskWoken);
	}
}
