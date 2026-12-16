/*
 * myPrintfTask.h
 *
 *  Created on: Sep 21, 2024
 *      Author: dbank
 *
 * WSPÓLNA klasa STM32 i ESP32 (od 2026-12-15, dawniej tylko STM32 -
 * Core/Inc/SileliS_code). Logi przez task printujący: feedPrintf()
 * formatuje tekst i wkłada go do kolejki, wypisuje go task o niskim
 * priorytecie (myPrintf). Task, który loguje, nie czeka na UART -
 * logi nie wpływają na czasy I2C / BT (KONTEKST_ESP32_PRINTF.md).
 * Różnice platform tylko w wyjściu tekstu (myPrintf) i w konstruktorze.
 */

#ifndef INC_MYPRINTFTASK_H_
#define INC_MYPRINTFTASK_H_

#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <new>
#include <assert.h>
#ifdef  /*TOOLCHAIN_ENVIRONMENT == __esp32__ */ ESP_PLATFORM
	#include "common/comunicationProtocol/comunicationProtocol.h"
	#include "common/i2c_slave_master_queueClass/i2c_slave_master_queueClass.h"
#elif /*TOOLCHAIN_ENVIRONMENT == __stm32__ */ __ARM_ARCH
#include "comunicationProtocol.h"
#include "i2c_slave_master_queueClass.h"
#include "usart.h"
#else
	#error "TOOLCHAIN_ENVIRONMENT which is unknown!!!!"
#endif

class myPrintfTask: public i2cQueue4DynamicData {
public:
#ifdef ESP_PLATFORM
	myPrintfTask(UBaseType_t printfTaskQueueLength);	//ESP32: wyjście - stdout (konsola UART0)
#else
	myPrintfTask(UART_HandleTypeDef *huart, UBaseType_t printfTaskQueueLength);	//STM32: wyjście - podany UART (HAL)
#endif
	virtual ~myPrintfTask();
	BaseType_t feedPrintf(const char *format, ...) __attribute__((format(printf, 2, 3)));	//format sprawdzany przez kompilator jak w printf
	void myPrintf(i2cFrame_transmitQueue itemToPrint);

private:
#ifndef ESP_PLATFORM
	UART_HandleTypeDef *pHuart;
#endif
	volatile uint32_t droppedLogs = 0;	//logi pominięte przy pełnej kolejce (feedPrintf z czekaniem PRINTF_FEED_TIMEOUT_MS) - wypisuje task printujący przy następnym logu
};

extern myPrintfTask *pPrintf;	//obiekt logów - tworzony w tasksFunctions.cpp (STM32 i ESP32); nullptr do utworzenia

#endif /* INC_MYPRINTFTASK_H_ */
