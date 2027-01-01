/*
 * myPrintfTask.cpp
 *
 *  Created on: Sep 21, 2024
 *      Author: dbank
 *
 * WSPÓLNA klasa STM32 i ESP32 - opis w myPrintfTask.h.
 */

#ifdef ESP_PLATFORM
#include "common/myPrintfTask/myPrintfTask.h"
#else
#include "myPrintfTask/myPrintfTask.h"
#endif

/********************************************************************
 * @brief  Konstruktor - kolejka logów (elementy i2cFrame_transmitQueue:
 * 			pData = tekst char[], dataSize = długość z '\0')
 *
 * @param  [huart] [UART_HandleTypeDef*] (tylko STM32) UART konsoli
 * @param  [printfTaskQueueLength] [UBaseType_t] długość kolejki logów
 *******************************************************************/
#ifdef ESP_PLATFORM
myPrintfTask::myPrintfTask(UBaseType_t printfTaskQueueLength) :
		i2cQueue4DynamicData(printfTaskQueueLength) {
}
#else
myPrintfTask::myPrintfTask(UART_HandleTypeDef *huart,
		UBaseType_t printfTaskQueueLength) :
		i2cQueue4DynamicData(printfTaskQueueLength) {
	this->pHuart = huart;
}
#endif

myPrintfTask::~myPrintfTask() {
}

/********************************************************************
 * @brief  Formatuje tekst (jak printf) i wkłada go do kolejki taska
 * 			printującego
 *
 * Długość: vsnprintf(NULL, 0, ...) + 1, bufor new (std::nothrow)
 * char[], formatowanie, QueueSend z czekaniem PRINTF_FEED_TIMEOUT_MS
 * (hwConfigFile.h każdej strony: STM32 700 ms jak dotąd, ESP32 0 - task
 * logujący nie czeka). Przy pełnej kolejce QueueSend sam zwalnia bufor,
 * log jest liczony w droppedLogs (wypisze go task printujący).
 *
 * @param  [format] [const char*] format jak w printf, BEZ końcowego
 * 			"\n" - koniec linii dokleja myPrintf()
 *
 * @return [BaseType_t] pdTRUE - log w kolejce; pdFALSE - brak pamięci
 * 			albo pełna kolejka (log pominięty)
 *
 * @note   NIE z przerwania (new, QueueSend). Kontekst: dowolny task.
 *******************************************************************/
BaseType_t myPrintfTask::feedPrintf(const char *format, ...) {

	BaseType_t retVal = pdFALSE;
	i2cFrame_transmitQueue itemToPrint;

	va_list args;
	va_start(args, format);

	// Najpierw określamy długość wynikowego sformatowanego ciągu
	itemToPrint.dataSize = vsnprintf(NULL, 0, format, args) + 1;
	// Resetujemy va_list, aby móc go użyć ponownie
	va_end(args);
	va_start(args, format);

	// Alokujemy odpowiednią ilość pamięci
	char *buffer = new (std::nothrow) char[itemToPrint.dataSize];

	if (buffer != NULL) {	//C6 (brak RAM zatrzymywał radio): bez assert - log pominięty i policzony w droppedLogs
		// Właściwe formatowanie do bufora
		vsnprintf(buffer, itemToPrint.dataSize, format, args);
		itemToPrint.pData = buffer;
		retVal = this->QueueSend(&itemToPrint, pdMS_TO_TICKS(PRINTF_FEED_TIMEOUT_MS));	//przy niepowodzeniu QueueSend sam zwalnia buffer
	}
	if (retVal != pdTRUE) {
		__atomic_add_fetch(&this->droppedLogs, 1, __ATOMIC_RELAXED);	//log pominięty - licznik (kilka tasków naraz)
	}

	va_end(args);

	return retVal;
}

/********************************************************************
 * @brief  Wypisuje jeden log z kolejki i zwalnia jego bufor
 *
 * Wołać TYLKO z taska printującego (po QueueReceive). Najpierw - gdy
 * były pominięte logi - linia "printf: N log(s) dropped (queue full)".
 * Wyjście: STM32 - HAL_UART_Transmit (blokująco, task o niskim
 * priorytecie) + "\r\n"; ESP32 - stdout + "\n" (newlib zamienia na
 * CRLF wg konfiguracji konsoli).
 *
 * @param  [itemToPrint] [i2cFrame_transmitQueue] log z kolejki
 *
 * @return NONE
 *
 * @note   Zwalnia itemToPrint.pData - wywołujący NIE zwalnia (double
 * 			free).
 *******************************************************************/
void myPrintfTask::myPrintf(i2cFrame_transmitQueue itemToPrint) {
	uint32_t dropped = __atomic_exchange_n(&this->droppedLogs, 0, __ATOMIC_RELAXED);
#ifdef ESP_PLATFORM
	if (dropped != 0) {
		printf("printf: %lu log(s) dropped (queue full)\n", (unsigned long) dropped);
	}
	fwrite(itemToPrint.pData, 1, itemToPrint.dataSize - 1, stdout);	//bez końcowego '\0'
	fputs("\n", stdout);
#else
	if (dropped != 0) {
		char droppedText[48];
		int droppedLen = snprintf(droppedText, sizeof(droppedText), "printf: %lu log(s) dropped (queue full)\r\n", (unsigned long) dropped);
		HAL_UART_Transmit(this->pHuart, (const uint8_t*) droppedText, droppedLen, 150);
	}
	HAL_UART_Transmit(this->pHuart, (const uint8_t*) itemToPrint.pData,
			itemToPrint.dataSize, 150);
	HAL_UART_Transmit(this->pHuart, (const uint8_t*) "\r\n", 2, 150);
#endif
	this->QueueDeleteDataFromPointer(itemToPrint);
}
