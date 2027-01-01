#include "tasksFunctions/tasksFunctionsStepperMotor.h"
#include "tasksFunctions/tasksFunctionsStorage.h"
#include "common/myPrintfTask/myPrintfTask.h"	// pPrintf
#include "tasksFunctions/tasksFunctions.h"		//tutaj jest extern NVS* pSTORAGE; //obiekt zapisuj�cy i czytaj�cy dane z NCS ESP32

StepperOptoPowerOFF * pMotor; //obiekt steruj�cy prac� silnika krokowego, jego kra�c�wej i power off radia

static TaskHandle_t handlerTask_stepperMotorCalibration = NULL;
static TaskHandle_t handlerTask_stepperMotorMove = NULL;

static void stepperMotorCalibration(void* nothing)
{
	uint16_t beginOffest;
	uint16_t endOffset;

	if (pSTORAGE->get_u16(NVS_KEY_MOTOR_BEGIN_OFFSET, &beginOffest) != ESP_OK) {
		beginOffest = 0;
	}
	if (pSTORAGE->get_u16(NVS_KEY_MOTOR_END_OFFSET, &endOffset) != ESP_OK)
	{
		endOffset = UINT16_MAX;
	}
	vTaskSuspend(handlerTask_stepperMotorCalibration);
	for (;;)
	{
		if (pMotor->isCalibrated() == pdFALSE)
		{
			pMotor->measureSliderRange(beginOffest, endOffset);
		}
		else
		{
			vTaskSuspend(NULL);	// skalibrowany: task zawiesza się SAM - poza transakcją I2C (zawieszenie z zewnątrz w trakcie transakcji zostawiało zajętą blokadę szyny MCP23008 na zawsze); wznawia stepperMotorDataParser
		}
	}
}

static void stepperMotorMove(void* nothing)
{
	vTaskSuspend(handlerTask_stepperMotorMove);
	for (;;)
	{
		if (pMotor->isPositionReached() != pdTRUE)
		{
			pMotor->moveToVolatileDestinationPosition();
		}
		else
		{
			vTaskSuspend(NULL);	// pozycja osiągnięta: task zawiesza się SAM - poza transakcją I2C (jak wyżej); wznawia stepperMotorDataParser
		}
	}
}


void stepperMotorDataParser(void *TaskParameters)
{
	BaseType_t taskCreated;	//jak w app_main
	taskCreated = xTaskCreatePinnedToCore(stepperMotorCalibration, "StepMotCalib", 26 * 128, NULL, tskIDLE_PRIORITY + 1, &handlerTask_stepperMotorCalibration, TASK_TO_CORE1);
	configASSERT(taskCreated == pdPASS);
	taskCreated = xTaskCreatePinnedToCore(stepperMotorMove, "StepMotMov", 26 * 128, NULL, tskIDLE_PRIORITY + 1, &handlerTask_stepperMotorMove, TASK_TO_CORE1);
	configASSERT(taskCreated == pdPASS);

	i2cFrame_transmitQueue tempBuffer;
	i2cFrame_stepper loclaStepperMotorFrame;
	for (;;)
	{
		if (pMotor->QueueReceiveFormI2cParsingTask(&tempBuffer, pdMS_TO_TICKS(10)) == pdTRUE)
		{
			memcpy(&loclaStepperMotorFrame, tempBuffer.pData, sizeof(i2cFrame_stepper));
			pMotor->QueueDeleteDataFormI2cParsingTask(tempBuffer);
			
			switch (loclaStepperMotorFrame.stepperData.stepperSubcommand)
			{
			case MOTOR_SUBCOMMAND_CALIBRATION:			//0x00
				pMotor->calibrationReset();	
				break;
			case MOTOR_SUBCOMMAND_GOTO_ABSOLUT:		//0x01
				pMotor->volatileDestinationBy_GotoAbsolutRange(loclaStepperMotorFrame.stepperData.stepperUnion.gotoPosition);
				break;
			case MOTOR_SUBCOMMAND_GOTO_IN_BOARDERS:	//0x02
				pMotor->volatileDestinationBy_GotoBoardertRange(loclaStepperMotorFrame.stepperData.stepperUnion.gotoPosition);
				break;
			case MOTOR_SUBCOMMAND_MOVE_BY_ABSOLUT:		//0x03
				pMotor->volatileDestinationBy_MoveByAbsoluteRange(loclaStepperMotorFrame.stepperData.stepperUnion.moveBy);	
				break;
			case MOTOR_SUBCOMMAND_MOVE_BY_BOARDER:		//0x04
				pMotor->volatileDestinationBy_MoveByBoarderRange(loclaStepperMotorFrame.stepperData.stepperUnion.moveBy);	
				break;
			case MOTOR_SUBCOMMAND_PERCENTS_ABSOLUT:	//0x05
				pMotor->volatileDestinationBy_PercentageAbsoluteRange(loclaStepperMotorFrame.stepperData.stepperUnion.percents);	
				break;
			case MOTOR_SUBCOMMAND_PERCENTS_BOARDER:	//0x06
				pMotor->volatileDestinationBy_PercentageBoarderRange(loclaStepperMotorFrame.stepperData.stepperUnion.percents);
				break;
			case MOTOR_SUBCOMMAND_POWER_OFF:		//0x07
				pMotor->radioPowerOffInSecond(loclaStepperMotorFrame.stepperData.stepperUnion.radioRestartCountdown);
				break;
			default:	//Y4 (restart ESP32 przy nieznanej komendzie silnika, np. nowszy program STM32): log, komenda pominieta
				pPrintf->feedPrintf("Stepper: unknown subcommand 0x%02x", (unsigned int)loclaStepperMotorFrame.stepperData.stepperSubcommand);
				break;
			}	
		}

		
		
		//sprawdza czy slider jest skalibrowany (je�li NIE TO:)
		// Taski kalibracji i ruchu zawieszają się SAME (vTaskSuspend(NULL) w swojej pętli, poza transakcją I2C);
		// tutaj tylko je wznawiamy. Dawniej ten task zawieszał je z zewnątrz - trafienie w trwającą transakcję
		// I2C do MCP23008 zostawiało zajętą blokadę szyny na zawsze (silnik i power off ESP32 stawały).
		// Task, który zawiesił się tuż po ustawieniu nowego celu, zostanie wznowiony w kolejnym obiegu (co 10 ms).
		if (pMotor->isCalibrated() == pdFALSE)
		{
			if (eTaskGetState(handlerTask_stepperMotorCalibration) == eSuspended)
			{
				vTaskResume(handlerTask_stepperMotorCalibration);
			}
		}
		else if ((eTaskGetState(handlerTask_stepperMotorCalibration) == eSuspended)	// kalibracja zakończona (task już się zawiesił)
				&& (pMotor->isPositionReached() != pdTRUE)
				&& (eTaskGetState(handlerTask_stepperMotorMove) == eSuspended))
		{
			vTaskResume(handlerTask_stepperMotorMove);
		}
	}
}