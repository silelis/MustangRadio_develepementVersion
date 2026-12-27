/*
 * device_audio_esp32bluetooth.h
 *
 *  Created on: Dec 15, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIO_ESP32BLUETOOTH_H_
#define INC_SILELIS_CODE_DEVICE_AUDIO_ESP32BLUETOOTH_H_

#include "comunicationProtocol.h"
#include "i2c_slave_master_queueClass.h"

//Sterowanie Bluetooth audio (fizycznie w ESP32) po I2C (ramki I2C_COMMAND_GROUP_BTAUDIO).
// - część STATYCZNA: odbiór stanu z ESP32 (parser, processReceivedData) - działa także bez obiektu
//   (np. migawka OFF po wyjściu z BT);
// - OBIEKT: tworzony w radioMenuAudioBluetooth_Init (new), niszczony w radioMenuAudioBluetooth_DestroyInit
//   (delete) - komendy do ESP32, gettery stanu; wskaźnik pEsp32BtControl (menu_radioMenu_audio_bluetooth.cpp).
//KONWENCJA NAZW:
// - is...()  - zwraca OD RAZU stan ze struktury (radioStruct.audioDevices.bluetooth) = ostatni stan przysłany
//              przez ESP32, bez komunikacji I2C;
// - get...() - TYLKO wysyła żądanie do ESP32 (BaseType_t - czy ramka trafiła do kolejki TX); odpowiedź przychodzi
//              asynchronicznie: parser -> processReceivedData() -> struktura -> is...().
class esp32BtControl {
public:
	struct btAudioState {	//stan BT odebrany z ESP32 (ramki I2C_COMMAND_GROUP_BTAUDIO); piszą WYŁĄCZNIE esp32BtControl::processReceivedData (parser) i setDeviceOnOff(OFF) (highZdisabled); czytać przez gettery esp32BtControl
		bool btAudioDeviceOn_Off;									//BT_SUBCOMMAND_STATE_DEVICE_ON_OFF -BT_AUDIO_DEVICE_ON / BT_AUDIO_DEVICE_OFF
		i2sPinStates highZstateState = highZenabled;				//BT_SUBCOMMAND_STATE_I2S_PINS -przełączenie DAC na inne źródło dopiero przy highZenabled; domyślnie high-Z jak w ESP32 (bt_audio.h), potem stan przysyła ESP32
		bt_onConnCallbackStats onConnCallbackStates;				//BT_SUBCOMMAND_STATE_CONNECTION -stan połączenia z telefonem
		bt_onAVRCPlayStatusCallback onAVRCPlayStatusCallbackStates;	//BT_SUBCOMMAND_STATE_AVRC_PLAY_STATUS -stan odtwarzania
	};

	esp32BtControl(btAudioState *btAudioStateData, i2cQueue4DynamicData *MasterTransmitToSlave_DataQueue);	//btAudioStateData - radioStruct.audioDevices.bluetooth; kolejka TX do ESP32 - pi2cMaster->getTransmitQueue()
	virtual ~esp32BtControl();

	static void processReceivedData(i2cFrame_btAudio *btAudioFrame, btAudioState *btAudioStateData);	//parser (w locie): zapis stanu z ramki ESP32 + log; zmiana połączony <-> niepołączony -> klawisz wirtualny led3

	BaseType_t setDeviceOnOff(bool onOff);	//komenda BT_SUBCOMMAND_CMD_DEVICE_ON_OFF (BT_AUDIO_DEVICE_ON / _OFF); OFF: highZstateState = highZdisabled do potwierdzenia przez ESP32
	BaseType_t getAllStates(void);			//komenda BT_SUBCOMMAND_CMD_STATE_REQUEST - ESP32 odsyła 4 ramki stanu
	BaseType_t setAudioCommand(bt_AudioCommand audioCommand);	//komenda BT_SUBCOMMAND_CMD_AUDIO (Play, Pause, Next, ...) - TYLKO przy połączonym telefonie (inaczej log, pdFALSE)

	bool isDeviceOn(void);
	bt_onConnCallbackStats isConnectionState(void);
	bt_onAVRCPlayStatusCallback isPlayStatus(void);
	i2sPinStates isI2sPinsState_HIGH_Z(void);	//stan pinów I2S ESP32 (szyna wolna dla innego źródła przy highZenabled)

private:
	btAudioState *pBtAudioState;	//radioStruct.audioDevices.bluetooth - piszą processReceivedData (parser) i setDeviceOnOff(OFF) (highZdisabled)
	i2cQueue4DynamicData *pI2C_MasterTransmitToSlave_DataQueue;	//kolejka TX do ESP32
	BaseType_t sendDataToI2cTransmitQueue(btAudioStruct *btAudioData);	//ramka BT do kolejki TX (wzorzec StepperOptoPowerOFF; pełna kolejka - pData zwalnia QueueSend)
	static constexpr const char *TAG = "BT audio device log:";
};

#endif /* INC_SILELIS_CODE_DEVICE_AUDIO_ESP32BLUETOOTH_H_ */
