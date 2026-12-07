/*
 * tasksFunctions.h
 *
 *  Created on: Jul 13, 2024
 *      Author: dbank
 */

#ifndef INC_TASKSFUNCTIONS_H_
#define INC_TASKSFUNCTIONS_H_

#include <stdint.h>
#include "stm32h7xx_hal.h"
#include "hwConfigFile.h"
#include "printfRedirect.h"
#include "main.h"
#include <stdio.h>
#include <stdbool.h>
#include <SileliS_code/comunication_esp32i2cComunicationDriver.h>
#include <SileliS_code/comunication_i2cEngine.h>
#include "comunicationProtocol.h"
#include "comunicationStructures.h"
#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"
#include "i2c.h"
//#include <cstring>
#include "semphr.h"
#include "SileliS_code/myPrintfTask.h"
//#include "SileliS_code/keyboardToFunction.h"

//void initTaskFunctions(void);

//static void esp32IntrrruptRequestCallback(void *pNothing);
//static void i2cMaster_pReceiveQueueObjectParser(void *pNothing);
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin);
void startUpTask(void *noThing);
bool isEsp32LinkUp(void);	//stan łącza z ESP32 dla innych modułów (np. radioPowerOff) - pESP32Link zostaje prywatny w tasksFunctions.cpp
//#ifdef __cplusplus
//}
//#endif

#endif /* INC_TASKSFUNCTIONS_H_ */
