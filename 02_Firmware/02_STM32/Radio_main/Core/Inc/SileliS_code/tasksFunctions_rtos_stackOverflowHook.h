/*
 * tasksFunctions_rtos_stackOverflowHook.h
 *
 *  Created on: Dec 21, 2026
 *      Author: dbank
 *
 * Obsługa przepełnienia stosu taska FreeRTOS: zatrzymuje program (jak configASSERT),
 * zapisuje, KTÓRY task przepełnił stos, przerywa wysyłanie printfTask i wypisuje
 * komunikat bezpośrednio na UART logów.
 *
 * ---------------------------------------------------------------------------
 * MINI TUTORIAL - UŻYCIE (także w innym projekcie CubeMX + FreeRTOS)
 * ---------------------------------------------------------------------------
 * 1. Pliki: tasksFunctions_rtos_stackOverflowHook.h -> Core/Inc/SileliS_code/,
 *           tasksFunctions_rtos_stackOverflowHook.c -> Core/Src/SileliS_code/ (katalog kompilowany przez projekt).
 * 2. CubeMX: Middleware -> FREERTOS -> Config parameters -> CHECK_FOR_STACK_OVERFLOW = Option2
 *    (FreeRTOSConfig.h: #define configCHECK_FOR_STACK_OVERFLOW 2). Przy 0 hook nie jest wołany.
 *    Option2 = sprawdzenie wzorca 0xA5 na dnie stosu (+ stosy wypełniane wzorcem - z tego korzysta
 *    też pomiar zapasu: uxTaskGetStackHighWaterMark, debugger_tools/stm32_diag).
 *    Po Generate CubeMX tworzy w Core/Src/freertos.c pusty hook vApplicationStackOverflowHook.
 * 3. Core/Src/freertos.c - DOPISAĆ 3 linie (wszystkie w sekcjach USER CODE - przetrwają regenerację CubeMX):
 *      a) sekcja USER CODE BEGIN Includes:
 *            #include "SileliS_code/tasksFunctions_rtos_stackOverflowHook.h"
 *            #include "usart.h"		//huart1 - UART logów (gdy komunikat ma iść na UART)
 *      b) sekcja USER CODE BEGIN 4, w ciele funkcji vApplicationStackOverflowHook(xTask, pcTaskName):
 *            stackOverflowHandler(xTask, (char*) pcTaskName, &huart1);
 *    NIE definiować vApplicationStackOverflowHook drugi raz w innym pliku (ta funkcja z freertos.c
 *    nie jest __weak - druga definicja = błąd linkera "multiple definition").
 * 4. Trzeci parametr - UART logów na komunikat (dowolny: &huart1, &huart3, ...). Projekt bez UART
 *    logów: NULL - tylko stop + stackOverflowInfo (odczyt debuggerem), bez komunikatu.
 *    UART jeszcze niezainicjalizowany (przepełnienie przed MX_USARTx_UART_Init) - komunikat pomijany.
 * 5. Nowe taski - nic nie trzeba robić: FreeRTOS sprawdza stos KAŻDEGO taska (xTaskCreate,
 *    xTaskCreateStatic, osThreadNew) przy przełączaniu tasków.
 *
 * ---------------------------------------------------------------------------
 * OGRANICZENIA
 * ---------------------------------------------------------------------------
 * - Sprawdzenie przy PRZEŁĄCZENIU taska (blokada, delay, wywłaszczenie), nie w chwili przepełnienia -
 *   wcześniej task może uszkodzić pamięć sąsiada (np. TCB innego taska -> configASSERT gdzie indziej).
 * - Wykrywa nadpisanie ostatnich 16 B stosu; duża tablica lokalna, która "przeskoczy" dno stosu
 *   bez zapisu tych 16 B, nie zostanie wykryta.
 * - Nie obejmuje stosu przerwań (MSP) ani przepełnień buforów (tablice, memcpy).
 * - Komunikaty czekające w kolejce printfTask przepadają (widać tylko komunikat hooka).
 *
 * ---------------------------------------------------------------------------
 * JAK SPRAWDZIĆ, KTÓRY TASK
 * ---------------------------------------------------------------------------
 * - UART logów: "!!! STACK OVERFLOW: task <nazwa>".
 * - sesja debug w CubeIDE: program zatrzymuje się sam (breakpoint __BKPT) w stackOverflowHandler.
 * - debugger_tools/stm32_diag.bat: "PROGRAM STOI", PC w stackOverflowHandler; tabela tasków (WolneB = 0).
 * - debugger (Expressions): stackOverflowInfo.taskName, stackOverflowInfo.task.
 * - Naprawa: większy stos taska (xTaskCreate: usStackDepth w słowach; CubeMX: Stack Size (Words)),
 *   po zmianie zmierzyć zapas (stm32_diag, kolumna WolneB).
 */

#ifndef __TASKS_FUNCTIONS_RTOS_STACK_OVERFLOW_HOOK__
#define __TASKS_FUNCTIONS_RTOS_STACK_OVERFLOW_HOOK__

#ifdef __cplusplus
extern "C" {
#endif

#include "FreeRTOS.h"
#include "task.h"
#include "main.h"										//HAL: UART_HandleTypeDef (każdy projekt CubeMX, dowolna rodzina STM32)

typedef struct {
	TaskHandle_t task;									//uchwyt (adres TCB) taska z przepełnionym stosem; NULL = brak przepełnienia
	char taskName[configMAX_TASK_NAME_LEN];				//kopia nazwy taska (zawsze zakończona '\0')
} stackOverflowInfo_t;

extern volatile stackOverflowInfo_t stackOverflowInfo;	//wypełniane przez stackOverflowHandler - odczyt debuggerem

void stackOverflowHandler(TaskHandle_t xTask, char *pcTaskName, UART_HandleTypeDef *pStackOverflowUart);

#ifdef __cplusplus
}
#endif

#endif /* __TASKS_FUNCTIONS_RTOS_STACK_OVERFLOW_HOOK__ */
