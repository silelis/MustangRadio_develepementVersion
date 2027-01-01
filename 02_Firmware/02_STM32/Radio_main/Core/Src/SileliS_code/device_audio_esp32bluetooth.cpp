/*
 * device_audio_esp32bluetooth.cpp
 *
 *  Created on: Dec 15, 2026
 *      Author: dbank
 */

#include <SileliS_code/device_audio_esp32bluetooth.h>
#include "myPrintfTask/myPrintfTask.h"
#include "comunication_calculate_checksum.h"
#include <SileliS_code/comunication_esp32i2cComunicationDriver.h>	//parserFunction::led3RefreshToRadioMenu()
#include <SileliS_code/device_fatfs.h>	//fatfsMedia::wakePlayer()
#include <new>	//std::nothrow

extern myPrintfTask *pPrintf;
extern i2cMaster *pi2cMaster;	//tasksFunctions.cpp - i2cErrorHandler (nieznana podkomenda BT)

/********************************************************************
 * @brief  Konstruktor klasy esp32BtControl
 *
 * Obiekt sterowania Bluetooth audio w ESP32 - tworzony w
 * radioMenuAudioBluetooth_Init (new), niszczony w
 * radioMenuAudioBluetooth_DestroyInit (delete). Zapamiętuje wskaźnik
 * do struktury stanu BT i kolejkę TX do ESP32; nic nie wysyła.
 *
 * @param  [btAudioStateData] [btAudioState*] stan BT -
 * 			radioStruct.audioDevices.bluetooth
 * @param  [MasterTransmitToSlave_DataQueue] [i2cQueue4DynamicData*]
 * 			kolejka TX do ESP32 - pi2cMaster->getTransmitQueue()
 *
 * @return NONE
 *
 * @note   Stan NIE jest tu zerowany - jest aktualny: parser zapisuje
 * 			ramki BT także wtedy, gdy obiekt nie istnieje.
 *******************************************************************/
esp32BtControl::esp32BtControl(btAudioState *btAudioStateData, i2cQueue4DynamicData *MasterTransmitToSlave_DataQueue) {
	assert(btAudioStateData);
	assert(MasterTransmitToSlave_DataQueue);
	this->pBtAudioState = btAudioStateData;
	this->pI2C_MasterTransmitToSlave_DataQueue = MasterTransmitToSlave_DataQueue;
}

/********************************************************************
 * @brief  Destruktor klasy esp32BtControl
 *
 * @note   Pusty - struktura stanu należy do radioStruct, kolejka TX do
 * 			pi2cMaster.
 *******************************************************************/
esp32BtControl::~esp32BtControl() {
}

/********************************************************************
 * @brief  Zapisuje do struktury stanu BT dane z ramki otrzymanej z
 * 			ESP32 (statyczna - działa także bez obiektu)
 *
 * Na podstawie btAudioSubcommand zapisuje pole unii btAudioUnion do
 * struktury i loguje zmianę:
 * - BT_SUBCOMMAND_STATE_DEVICE_ON_OFF		-> btAudioDeviceOn_Off; przy
 *   zmianie wyłączony -> włączony - parserFunction::led3RefreshToRadioMenu()
 *   (ramkę stanu ON ESP32 wysyła PO zakończeniu BT On - ramki LED z
 *   ReturnInit wysłane w trakcie On/Off potrafią przepaść w odbiorze ESP32,
 *   test 2026-12-15: start na BT -> led3 ciemny),
 * - BT_SUBCOMMAND_STATE_CONNECTION			-> onConnCallbackStates; przy
 *   zmianie połączony <-> niepołączony (COLOR_MEDIA_CONNECTED <->
 *   COLOR_MEDIA_NOT_CONNECTED) - parserFunction::led3RefreshToRadioMenu()
 *   (task menu wykona funkcję led3 BIEŻĄCEGO urządzenia),
 * - BT_SUBCOMMAND_STATE_AVRC_PLAY_STATUS	-> onAVRCPlayStatusCallbackStates,
 * - BT_SUBCOMMAND_STATE_I2S_PINS			-> highZstateState.
 *
 * @param  [btAudioFrame] [i2cFrame_btAudio*] ramka BT z ESP32 (pData
 * 			ramki z kolejki parsowania)
 * @param  [btAudioStateData] [btAudioState*] stan BT -
 * 			radioStruct.audioDevices.bluetooth
 *
 * @return NONE
 *
 * @note   Wywoływana w locie przez parser (parserFunction::
 * 			btAudioToBtAudioDevice, task i2cMasterParseReceivedData) -
 * 			tylko zapis stanu, log i (przy włączeniu BT / zmianie
 * 			połączenia) klawisz wirtualny; nic blokującego.
 * @warning NIE zwalnia pamięci ramki - pData zwalnia task parsera.
 * 			Nieznany subcommand -> i2cMaster::i2cErrorHandler
 * 			(I2C_ERR_UNKNOWN_SUBCOMMAND, akcja DROP_FRAME; dawniej assert).
 *******************************************************************/
void esp32BtControl::processReceivedData(i2cFrame_btAudio *btAudioFrame, btAudioState *btAudioStateData) {
	assert(btAudioStateData);
	switch (btAudioFrame->btAudioData.btAudioSubcommand) {
	case BT_SUBCOMMAND_STATE_DEVICE_ON_OFF: {
		bool wasOn = btAudioStateData->btAudioDeviceOn_Off;
		btAudioStateData->btAudioDeviceOn_Off = btAudioFrame->btAudioData.btAudioUnion.btAudioDeviceOn_Off;
		pPrintf->feedPrintf("%s device on/off: %d", TAG, (int) btAudioStateData->btAudioDeviceOn_Off);
		if ((wasOn == false) && btAudioStateData->btAudioDeviceOn_Off) {	//BT włączony (ESP32 skończył On) - led3 wg stanu; ramki LED z ReturnInit mogły przepaść w trakcie On/Off (KONTEKST_BLUETOOTH.md)
			parserFunction::led3RefreshToRadioMenu(radioDeviceEnumToName::getDeviceEnumAndName(radioDeviceEnumToName::RADIO_DEVICE_BLUETOOTH));	//tylko gdy BT jest bieżącym węzłem menu
		}
		break;
	}
	case BT_SUBCOMMAND_STATE_CONNECTION: {
		bool wasConnected = (btAudioStateData->onConnCallbackStates == BT_ESP_A2D_CONNECTION_STATE_CONNECTED);
		btAudioStateData->onConnCallbackStates = btAudioFrame->btAudioData.btAudioUnion.onConnCallbackStates;
		bool isConnected = (btAudioStateData->onConnCallbackStates == BT_ESP_A2D_CONNECTION_STATE_CONNECTED);
		pPrintf->feedPrintf("%s connection state: %d", TAG, (int) btAudioStateData->onConnCallbackStates);
		if (wasConnected != isConnected) {				//COLOR_MEDIA_CONNECTED <-> COLOR_MEDIA_NOT_CONNECTED - przejścia CONNECTING / DISCONNECTING w tej samej kategorii bez klawisza
			parserFunction::led3RefreshToRadioMenu(radioDeviceEnumToName::getDeviceEnumAndName(radioDeviceEnumToName::RADIO_DEVICE_BLUETOOTH));	//tylko gdy BT jest bieżącym węzłem menu (kolor połączenia)
		}
		break;
	}
	case BT_SUBCOMMAND_STATE_AVRC_PLAY_STATUS:
		btAudioStateData->onAVRCPlayStatusCallbackStates = btAudioFrame->btAudioData.btAudioUnion.onAVRCPlayStatusCallbackStates;
		pPrintf->feedPrintf("%s play status: %d", TAG, (int) btAudioStateData->onAVRCPlayStatusCallbackStates);
		break;
	case BT_SUBCOMMAND_STATE_I2S_PINS:
		btAudioStateData->highZstateState = btAudioFrame->btAudioData.btAudioUnion.highZstateState;
		pPrintf->feedPrintf("%s i2s pins state: %d", TAG, (int) btAudioStateData->highZstateState);
		for (uint8_t i = 0; i < fatfsMedia::MEDIA_COUNT; i++) {	//odtwarzacz SD / USB może czekać na high-Z ESP32
			fatfsMedia *pDevice = fatfsMedia::getDevice(static_cast<fatfsMedia::mediaSource_t>(i));
			if (pDevice != nullptr) {
				pDevice->wakePlayer();
			}
		}
		break;
	default:
		pPrintf->feedPrintf("%s unknown btAudioSubcommand value: 0x%x", TAG, btAudioFrame->btAudioData.btAudioSubcommand);
		pi2cMaster->i2cErrorHandler(I2C_SLAVE_ADDRESS_ESP32, I2C_ERR_UNKNOWN_SUBCOMMAND, (I2C_COMMAND_GROUP_BTAUDIO << 8) | btAudioFrame->btAudioData.btAudioSubcommand);	//akcja DROP_FRAME - ramka odrzucona (dawniej assert)
		break;
	}
}

/********************************************************************
 * @brief  Wkłada ramkę BT (komendę) do kolejki TX do ESP32
 *
 * Buduje i2cFrame_btAudio (zerowana - wypełnienie w CRC, nagłówek, CRC),
 * alokuje pData (char[], new nothrow) i wkłada do kolejki TX (wzorzec
 * StepperOptoPowerOFF::sendDataToI2cTransmitQueue).
 *
 * @param  [btAudioData] [btAudioStruct*] podkomenda + dane
 *
 * @return [BaseType_t]
 * @retval [pdTRUE] ramka w kolejce TX - właściciel pData: task TX I2C
 * 			(zwalnia po wysyłce; łącze DOWN - bramka)
 * @retval [pdFALSE] brak pamięci (log) albo kolejka TX pełna > 700 ms
 * 			- pData zwalnia QueueSend (i2cQueue4DynamicData przy błędzie)
 *******************************************************************/
BaseType_t esp32BtControl::sendDataToI2cTransmitQueue(btAudioStruct *btAudioData) {
	i2cFrame_btAudio btAudioToSend = {};	//zerowanie - wypełnienie w CRC
	btAudioToSend.i2cframeCommandHeader.commandGroup = I2C_COMMAND_GROUP_BTAUDIO;
	btAudioToSend.i2cframeCommandHeader.dataSize = sizeof(i2cFrame_btAudio);
	memcpy(&btAudioToSend.btAudioData, btAudioData, sizeof(btAudioStruct));
	btAudioToSend.i2cframeCommandHeader.crcSum = (uint8_t) calculate_checksum(&btAudioToSend, btAudioToSend.i2cframeCommandHeader.dataSize);
	i2cFrame_transmitQueue dataToTransmitQueue;
	dataToTransmitQueue.pData = new (std::nothrow) char[sizeof(i2cFrame_btAudio)];	//char[] - delete[] (char*) w QueueDeleteDataFromPointer()
	if (dataToTransmitQueue.pData == nullptr) {	//C6 (brak RAM zatrzymywał radio): bez assert - ramka pominięta
		pPrintf->feedPrintf("BT audio frame not sent - no memory.");
		return pdFALSE;
	}
	dataToTransmitQueue.slaveDevice7bitAddress = I2C_SLAVE_ADDRESS_ESP32;
	dataToTransmitQueue.dataSize = sizeof(i2cFrame_btAudio);
	memcpy(dataToTransmitQueue.pData, &btAudioToSend, sizeof(i2cFrame_btAudio));
	return this->pI2C_MasterTransmitToSlave_DataQueue->QueueSend(&dataToTransmitQueue);	//domyślnie 700 ms; pełna kolejka - pData zwalnia QueueSend (i2cQueue4DynamicData)
}

/********************************************************************
 * @brief  Komenda włączenia / wyłączenia BT w ESP32
 *
 * BT_SUBCOMMAND_CMD_DEVICE_ON_OFF. ESP32 wykonuje ją w tasku BT (guard
 * podwójnego On / Off) i odsyła ramki stanu.
 *
 * @param  [onOff] [bool] BT_AUDIO_DEVICE_ON / BT_AUDIO_DEVICE_OFF
 *
 * @return [BaseType_t] pdTRUE - komenda w kolejce TX
 *
 * @note   OFF: highZstateState = highZdisabled (lokalnie) - stan "czekam
 * 			na potwierdzenie": DestroyInit czeka na highZenabled przysłane
 * 			przez ESP32 PO tym Off (stary highZenabled w strukturze, np.
 * 			sprzed On, nie zakończy czekania).
 *******************************************************************/
BaseType_t esp32BtControl::setDeviceOnOff(bool onOff) {
	btAudioStruct command = {};
	command.btAudioSubcommand = BT_SUBCOMMAND_CMD_DEVICE_ON_OFF;
	command.btAudioUnion.btAudioDeviceOn_Off = onOff;
	if (onOff == BT_AUDIO_DEVICE_OFF) {
		this->pBtAudioState->highZstateState = highZdisabled;	//do potwierdzenia przez ESP32
	}
	BaseType_t queued = this->sendDataToI2cTransmitQueue(&command);
	pPrintf->feedPrintf("%s command device on/off: %d%s", TAG, (int) onOff, (queued == pdTRUE) ? "" : " - NOT queued");
	return queued;
}

/********************************************************************
 * @brief  Żądanie wszystkich stanów BT z ESP32
 *
 * BT_SUBCOMMAND_CMD_STATE_REQUEST - ESP32 odsyła 4 ramki stanu
 * (DEVICE_ON_OFF, CONNECTION, AVRC_PLAY_STATUS, I2S_PINS); odpowiedź
 * asynchronicznie: parser -> processReceivedData() -> struktura.
 *
 * @return [BaseType_t] pdTRUE - żądanie w kolejce TX
 *******************************************************************/
BaseType_t esp32BtControl::getAllStates(void) {
	btAudioStruct command = {};
	command.btAudioSubcommand = BT_SUBCOMMAND_CMD_STATE_REQUEST;
	BaseType_t queued = this->sendDataToI2cTransmitQueue(&command);
	if (queued != pdTRUE) {
		pPrintf->feedPrintf("%s state request NOT queued", TAG);
	}
	return queued;
}

/********************************************************************
 * @brief  Komenda audio do telefonu (ESP32 wysyła ją przez AVRC)
 *
 * BT_SUBCOMMAND_CMD_AUDIO z bt_AudioCommand (Play, Pause, Next,
 * Previous, FastForward, Rewind). Wysyłana TYLKO przy połączonym
 * telefonie - bez połączenia nie ma do kogo jej wysłać; wtedy tylko
 * log (brak połączenia pokazuje led3 - miga).
 *
 * @param  [audioCommand] [bt_AudioCommand]
 *
 * @return [BaseType_t] pdTRUE - komenda w kolejce TX; pdFALSE - telefon
 * 			niepołączony lub pełna kolejka TX
 *******************************************************************/
BaseType_t esp32BtControl::setAudioCommand(bt_AudioCommand audioCommand) {
	if (this->isConnectionState() != BT_ESP_A2D_CONNECTION_STATE_CONNECTED) {
		pPrintf->feedPrintf("%s audio command %u NOT sent - phone not connected", TAG, (unsigned int) audioCommand);
		return pdFALSE;
	}
	btAudioStruct command = {};
	command.btAudioSubcommand = BT_SUBCOMMAND_CMD_AUDIO;
	command.btAudioUnion.audioSinkCommand = audioCommand;
	BaseType_t queued = this->sendDataToI2cTransmitQueue(&command);
	pPrintf->feedPrintf("%s audio command %u%s", TAG, (unsigned int) audioCommand, (queued == pdTRUE) ? "" : " - NOT queued");
	return queued;
}

//is...() - OD RAZU ostatni stan ze struktury (przysłany przez ESP32), bez komunikacji I2C; może nie odpowiadać
//bieżącemu stanowi ESP32, jeśli zmiana jeszcze nie dotarła (komunikacja asynchroniczna)
bool esp32BtControl::isDeviceOn(void) {
	return this->pBtAudioState->btAudioDeviceOn_Off;
}

bt_onConnCallbackStats esp32BtControl::isConnectionState(void) {
	return this->pBtAudioState->onConnCallbackStates;
}

bt_onAVRCPlayStatusCallback esp32BtControl::isPlayStatus(void) {
	return this->pBtAudioState->onAVRCPlayStatusCallbackStates;
}

i2sPinStates esp32BtControl::isI2sPinsState_HIGH_Z(void) {	//przełączenie DAC na inne źródło dopiero przy highZenabled (wspólna szyna I2S)
	return this->pBtAudioState->highZstateState;
}
