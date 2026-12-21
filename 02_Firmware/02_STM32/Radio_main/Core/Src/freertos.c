/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * File Name          : freertos.c
  * Description        : Code for freertos applications
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2024 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "FreeRTOS.h"
#include "task.h"
#include "main.h"
#include "cmsis_os.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "SileliS_code/tasksFunctions_rtos_stackOverflowHook.h"	//stackOverflowHandler - obsluga przepelnienia stosu taska
#include "usart.h"	//huart1 - UART logow (komunikat o przepelnieniu stosu)
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN Variables */

/* USER CODE END Variables */
/* Definitions for defaultTask */
osThreadId_t defaultTaskHandle;
const osThreadAttr_t defaultTask_attributes = {
  .name = "defaultTask",
  .stack_size = 256 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */

/* USER CODE END FunctionPrototypes */

void StartDefaultTask(void *argument);

extern void MX_USB_HOST_Init(void);
void MX_FREERTOS_Init(void); /* (MISRA C 2004 rule 8.1) */

/* Hook prototypes */
void vApplicationStackOverflowHook(xTaskHandle xTask, signed char *pcTaskName);
void vApplicationMallocFailedHook(void);

/* USER CODE BEGIN 4 */
/********************************************************************
 * @brief  Hook FreeRTOS - przepelnienie stosu taska (szkielet CubeMX
 * 			ZAMIENIONY na wywolanie stackOverflowHandler)
 *
 * CO: FreeRTOS wola te funkcje przy przelaczaniu taskow, gdy dno stosu
 * odchodzacego taska nie ma wzorca 0xA5 (configCHECK_FOR_STACK_OVERFLOW 2,
 * makro taskCHECK_FOR_STACK_OVERFLOW w tasks.c). Dotyczy KAZDEGO taska,
 * takze dodanego w przyszlosci - nic nie trzeba rejestrowac.
 *
 * ZAMIANA (2026-12-21): CubeMX wygenerowal pusty szkielet (cialo = sam
 * komentarz "Run time stack overflow checking is performed if ...").
 * Cialo zastapione wywolaniem stackOverflowHandler() z
 * SileliS_code/tasksFunctions_rtos_stackOverflowHook.c.
 *
 * DLACZEGO: pusty hook wracal - wykryte przepelnienie nic nie robilo,
 * program dzialal dalej na uszkodzonej pamieci. 2026-12-21: stos
 * defaultTask (128 slow, MX_USB_HOST_Init potrzebuje 164) nadpisal TCB
 * taska initTasks -> configASSERT w xTaskRemoveFromEventList daleko od
 * przyczyny (firmware wisial po "BOR level: 3").
 *
 * TERAZ: stackOverflowHandler wylacza przerwania, zapisuje nazwe taska
 * w stackOverflowInfo, przerywa printfTask i pisze na UART logow
 * "!!! STACK OVERFLOW: task <nazwa>", z debuggerem staje na __BKPT,
 * bez debuggera w petli for(;;) - zawsze widac, ktory task i gdzie.
 *
 * @param  [xTask] [xTaskHandle] task z przepelnionym stosem
 * @param  [pcTaskName] [signed char*] nazwa taska (z jego TCB)
 *
 * @return NONE (nie wraca)
 *
 * @note   Funkcja NIE jest __weak - nie definiowac jej drugi raz w innym
 * 			pliku ("multiple definition"); zmiany tylko w USER CODE 4.
 * @note   &huart1 - UART logow (ten sam co printfTask); NULL = bez
 * 			komunikatu, tylko stop.
 * @note   Opis, uzycie, ograniczenia: tasksFunctions_rtos_stackOverflowHook.h.
 *******************************************************************/
void vApplicationStackOverflowHook(xTaskHandle xTask, signed char *pcTaskName)
{
	stackOverflowHandler(xTask, (char*) pcTaskName, &huart1);	//stop + nazwa taska na UART logow (opis: tasksFunctions_rtos_stackOverflowHook.h)
}
/* USER CODE END 4 */

/* USER CODE BEGIN 5 */
void vApplicationMallocFailedHook(void)
{
   /* vApplicationMallocFailedHook() will only be called if
   configUSE_MALLOC_FAILED_HOOK is set to 1 in FreeRTOSConfig.h. It is a hook
   function that will get called if a call to pvPortMalloc() fails.
   pvPortMalloc() is called internally by the kernel whenever a task, queue,
   timer or semaphore is created. It is also called by various parts of the
   demo application. If heap_1.c or heap_2.c are used, then the size of the
   heap available to pvPortMalloc() is defined by configTOTAL_HEAP_SIZE in
   FreeRTOSConfig.h, and the xPortGetFreeHeapSize() API function can be used
   to query the size of free heap space that remains (although it does not
   provide information on how the remaining heap might be fragmented). */
}
/* USER CODE END 5 */

/* USER CODE BEGIN PREPOSTSLEEP */
__weak void PreSleepProcessing(uint32_t ulExpectedIdleTime)
{
/* place for user code */
}

__weak void PostSleepProcessing(uint32_t ulExpectedIdleTime)
{
/* place for user code */
}
/* USER CODE END PREPOSTSLEEP */

/**
  * @brief  FreeRTOS initialization
  * @param  None
  * @retval None
  */
void MX_FREERTOS_Init(void) {
  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* USER CODE BEGIN RTOS_MUTEX */
  /* add mutexes, ... */
  /* USER CODE END RTOS_MUTEX */

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* USER CODE BEGIN RTOS_QUEUES */
  /* add queues, ... */
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* creation of defaultTask */
  defaultTaskHandle = osThreadNew(StartDefaultTask, NULL, &defaultTask_attributes);

  /* USER CODE BEGIN RTOS_THREADS */
  /* add threads, ... */
  /* USER CODE END RTOS_THREADS */

  /* USER CODE BEGIN RTOS_EVENTS */
  /* add events, ... */
  /* USER CODE END RTOS_EVENTS */

}

/* USER CODE BEGIN Header_StartDefaultTask */
/**
  * @brief  Function implementing the defaultTask thread.
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_StartDefaultTask */
void StartDefaultTask(void *argument)
{
  /* init code for USB_HOST */
  MX_USB_HOST_Init();
  /* USER CODE BEGIN StartDefaultTask */
  /* Infinite loop */
  for(;;)
  {
    osDelay(1);
  }
  /* USER CODE END StartDefaultTask */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */

/* USER CODE END Application */

