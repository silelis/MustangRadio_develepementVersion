/*
 * StepperOptoPowerOFF.cpp
 *
 *  Created on: Jul 5, 2025
 *      Author: dbank
 */

#include <SileliS_code/device_StepperOptoPowerOFF.h>
#include <new>
#include "myPrintfTask/myPrintfTask.h"	//pPrintf

StepperOptoPowerOFF::StepperOptoPowerOFF(i2cQueue4DynamicData *MasterTransmitToSlave_DataQueue) {

	this->pI2C_MasterTransmitToSlave_DataQueue =
			MasterTransmitToSlave_DataQueue;

	//this->pStepperMotorData = stepperMotorData;

}

StepperOptoPowerOFF::~StepperOptoPowerOFF() {
	// TODO Auto-generated destructor stub
}

BaseType_t StepperOptoPowerOFF::sendDataToI2cTransmitQueue() {

	//tworzy ramke do przesłania
	i2cFrame_stepper stepperToSend;
	stepperToSend.i2cframeCommandHeader.commandGroup =
	I2C_COMMAND_GROUP_STEPPER;
	stepperToSend.i2cframeCommandHeader.dataSize = sizeof(i2cFrame_stepper);
	//kopiuje dane z radioMegaStruct do ramki
	memcpy(&stepperToSend.stepperData, &this->StepperMotorData,
			sizeof(stepperMotorStruct));
	stepperToSend.i2cframeCommandHeader.crcSum = (uint8_t) calculate_checksum(
			&stepperToSend, stepperToSend.i2cframeCommandHeader.dataSize);
	//tworzy ramkę komunikacujną do przesłania
	i2cFrame_transmitQueue dataToTransmitQueue;
	dataToTransmitQueue.pData = new (std::nothrow) char[sizeof(i2cFrame_stepper)]; //alokacja jako char[] - zgodnie z delete[] (char*) w i2cQueue4DynamicData::QueueDeleteDataFromPointer()
	if (dataToTransmitQueue.pData != nullptr) {
		dataToTransmitQueue.slaveDevice7bitAddress = I2C_SLAVE_ADDRESS_ESP32;
		dataToTransmitQueue.dataSize =
				stepperToSend.i2cframeCommandHeader.dataSize;
		memcpy(dataToTransmitQueue.pData, &stepperToSend,
				dataToTransmitQueue.dataSize);
		return this->pI2C_MasterTransmitToSlave_DataQueue->QueueSend(
				&dataToTransmitQueue);
	} else {	//C6 (brak RAM zatrzymywał radio): bez assert - ramka pominięta
		pPrintf->feedPrintf("Stepper frame not sent - no memory.");
		return pdFALSE;
	}
}

void StepperOptoPowerOFF::setMotorCalibration(void) {
	this->StepperMotorData.stepperSubcommand = MOTOR_SUBCOMMAND_CALIBRATION;
	this->StepperMotorData.stepperUnion.stepperCalibration = 1;
	this->sendDataToI2cTransmitQueue();
}

