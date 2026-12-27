/*
 * device_audioFilesPlayer.cpp
 *
 *  Created on: Dec 27, 2026
 *      Author: dbank
 */

#include <SileliS_code/device_audioFilesPlayer.h>
#include <SileliS_code/menu_radioMegaStruct.h>	//radioStruct - stan pinów I2S ESP32
#include "SileliS_code/tasksFunctions.h"	//isEsp32LinkUp()
#include "myPrintfTask/myPrintfTask.h"
#include "i2s.h"	//MX_I2S1_Init(), hi2s1
#include <assert.h>

extern myPrintfTask *pPrintf;
extern radioMegaStruct radioStruct;	//tasksFunctions.cpp

/********************************************************************
 * @brief  Konstruktor: zapamiętuje dane odtwarzacza; I2S nie włącza
 *
 * @param  [pMedia] [audioFilesMedia*] radioStruct.audioDevices.mp3Player
 *******************************************************************/
audioFilesPlayer::audioFilesPlayer(audioFilesMedia *pMedia) {
	assert(pMedia);
	this->pMedia = pMedia;
}

/********************************************************************
 * @brief  Destruktor: piny I2S STM32 wracają do high-Z
 *******************************************************************/
audioFilesPlayer::~audioFilesPlayer() {
	this->i2sOff();
}

/********************************************************************
 * @brief  Włącza I2S1: piny PA4 / PA5 / PA7 z high-Z na I2S
 *
 * PO CO warunki: szyna I2S -> DAC jest wspólna z ESP32 - dwa układy
 * nadające naraz mogą się uszkodzić. Łącze UP gwarantuje, że ESP32 po
 * restarcie STM32 ustawił już high-Z (stm32Link::handleSync).
 *
 * @return [bool]
 * @retval [true] I2S włączone (także gdy było włączone wcześniej)
 * @retval [false] łącze DOWN albo ESP32 nie jest w high-Z - piny bez zmian
 *
 * @note   Kontekst: task menu (ReturnInit).
 *******************************************************************/
bool audioFilesPlayer::i2sOn(void) {
	if (this->pMedia->stm32I2sPinsState == STM32_I2S_PINS_ACTIVE) {
		return true;
	}
	if ((isEsp32LinkUp() == false) || (radioStruct.audioDevices.bluetooth.highZstateState != highZenabled)) {
		pPrintf->feedPrintf("%s I2S NOT on - ESP32 link up: %d, ESP32 i2s pins state: %d", TAG, (int) isEsp32LinkUp(), (int) radioStruct.audioDevices.bluetooth.highZstateState);
		return false;
	}
	MX_I2S1_Init();
	this->pMedia->stm32I2sPinsState = STM32_I2S_PINS_ACTIVE;
	pPrintf->feedPrintf("%s STM32 I2S pins: high-Z -> I2S", TAG);
	return true;
}

/********************************************************************
 * @brief  Wyłącza I2S1: stop DMA, piny PA4 / PA5 / PA7 -> high-Z
 *
 * @note   Kolejność obowiązkowa: najpierw DMA, potem I2S. Wynik
 * 			HAL_I2S_DMAStop() celowo pominięty (błąd także wtedy, gdy DMA
 * 			nie działało) - high-Z musi być ustawione zawsze.
 *******************************************************************/
void audioFilesPlayer::i2sOff(void) {
	if (this->pMedia->stm32I2sPinsState == STM32_I2S_PINS_HIGH_Z) {
		return;
	}
	(void) HAL_I2S_DMAStop(&hi2s1);
	HAL_I2S_DeInit(&hi2s1);	//HAL_I2S_MspDeInit() -> HAL_GPIO_DeInit() = high-Z
	this->pMedia->stm32I2sPinsState = STM32_I2S_PINS_HIGH_Z;
	pPrintf->feedPrintf("%s STM32 I2S pins: I2S -> high-Z", TAG);
}
