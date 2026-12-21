/*
 * tasksFunctions_rtos_stackOverflowHook.c
 *
 *  Created on: Dec 21, 2026
 *      Author: dbank
 */

#include <SileliS_code/tasksFunctions_rtos_stackOverflowHook.h>
#include <string.h>

volatile stackOverflowInfo_t stackOverflowInfo = { NULL, { 0 } };

/********************************************************************
 * @brief  Przepełnienie stosu taska - stop programu + informacja, który task
 *
 * Wołana z vApplicationStackOverflowHook (freertos.c, USER CODE 4), gdy
 * FreeRTOS przy przełączaniu tasków wykryje brak wzorca 0xA5 na dnie
 * stosu odchodzącego taska (configCHECK_FOR_STACK_OVERFLOW 2).
 * Wyłącza przerwania, zapisuje uchwyt i nazwę taska w stackOverflowInfo,
 * przerywa wysyłanie printfTask, wypisuje komunikat na UART i zatrzymuje
 * program: z debuggerem - breakpoint (__BKPT) w tej funkcji, bez debuggera -
 * pętla for(;;) w tej funkcji (PC zawsze tutaj).
 *
 * @param  [xTask] [TaskHandle_t] task z przepełnionym stosem
 * @param  [pcTaskName] [char*] nazwa taska (z jego TCB)
 * @param  [pStackOverflowUart] [UART_HandleTypeDef*] UART logów na komunikat;
 * 			NULL = bez komunikatu (tylko stop + stackOverflowInfo)
 *
 * @return NONE (nie wraca)
 *
 * @note   Kontekst: przełączanie tasków (PendSV) - bez printf / feedPrintf
 * 			(kolejka, malloc); komunikat przez HAL_UART_Transmit (polling,
 * 			działa przy wyłączonych przerwaniach).
 * @note   printfTask nie ruszy już nigdy (przerwania wyłączone, funkcja nie
 * 			wraca) - przerwanie jego transmisji (HAL_UART_AbortTransmit)
 * 			zwalnia UART (gState BUSY_TX -> READY).
 * @note   Nazwa kopiowana z limitem configMAX_TASK_NAME_LEN - TCB może
 * 			być już nadpisany (brak '\0').
 * @note   Opis konfiguracji, użycia i ograniczeń: tasksFunctions_rtos_stackOverflowHook.h.
 *******************************************************************/
void stackOverflowHandler(TaskHandle_t xTask, char *pcTaskName, UART_HandleTypeDef *pStackOverflowUart) {
	taskDISABLE_INTERRUPTS();	//stop przerwań i przełączania tasków - stan pamięci zostaje do analizy

	char name[configMAX_TASK_NAME_LEN];
	strncpy(name, pcTaskName, sizeof(name) - 1);
	name[sizeof(name) - 1] = '\0';

	stackOverflowInfo.task = xTask;
	for (uint8_t i = 0; i < sizeof(name); i++) {
		stackOverflowInfo.taskName[i] = name[i];
	}

	if ((pStackOverflowUart != NULL) && (pStackOverflowUart->gState != HAL_UART_STATE_RESET)) {	//UART ustawiony i zainicjalizowany
		HAL_UART_AbortTransmit(pStackOverflowUart);	//przerwanie wysyłania printfTask (gState -> READY)
		static const char header[] = "\r\n!!! STACK OVERFLOW: task ";
		HAL_UART_Transmit(pStackOverflowUart, (const uint8_t*) header, sizeof(header) - 1, 100);
		HAL_UART_Transmit(pStackOverflowUart, (const uint8_t*) name, strlen(name), 100);
		HAL_UART_Transmit(pStackOverflowUart, (const uint8_t*) "\r\n", 2, 100);
	}

	if (CoreDebug->DHCSR & CoreDebug_DHCSR_C_DEBUGEN_Msk) {	//debugger podłączony -> stop dokładnie tutaj (bez debuggera BKPT = HardFault, więc pominięty)
		__BKPT(0);
	}
	for (;;) {	//stop: PC zawsze w stackOverflowHandler (stm32_diag: "PROGRAM STOI")
	}
}
