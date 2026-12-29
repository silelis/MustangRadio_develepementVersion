/*
 * device_audio_esp32bluetooth_enums_structs.h
 *
 *  Created on: Dec 29, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIO_ESP32BLUETOOTH_ENUMS_STRUCTS_H_
#define INC_SILELIS_CODE_DEVICE_AUDIO_ESP32BLUETOOTH_ENUMS_STRUCTS_H_

#include "comunicationProtocol.h"									//i2sPinStates, bt_onConnCallbackStats, bt_onAVRCPlayStatusCallback

//Enumy i struktury klasy esp32BtControl - osobno, żeby deklaracja klasy była krótka. esp32BtControl po nich dziedziczy,
//więc są jej częścią. Same definicje typów: nie zajmują pamięci, nie tworzyć obiektu tej klasy.
class esp32BtControlTypes {
public:
	struct btAudioState {											//stan BT odebrany z ESP32 (ramki I2C_COMMAND_GROUP_BTAUDIO); piszą WYŁĄCZNIE
																	//esp32BtControl::processReceivedData (parser) i setDeviceOnOff(OFF)
																	//(highZdisabled); czytać przez gettery esp32BtControl
		bool btAudioDeviceOn_Off;									//BT_SUBCOMMAND_STATE_DEVICE_ON_OFF -BT_AUDIO_DEVICE_ON / BT_AUDIO_DEVICE_OFF
		i2sPinStates highZstateState = highZenabled;				//BT_SUBCOMMAND_STATE_I2S_PINS -przełączenie DAC na inne źródło dopiero przy
																	//highZenabled; domyślnie high-Z jak w ESP32 (bt_audio.h), potem stan przysyła
																	//ESP32
		bt_onConnCallbackStats onConnCallbackStates;				//BT_SUBCOMMAND_STATE_CONNECTION -stan połączenia z telefonem
		bt_onAVRCPlayStatusCallback onAVRCPlayStatusCallbackStates;	//BT_SUBCOMMAND_STATE_AVRC_PLAY_STATUS -stan odtwarzania
	};
};

#endif /* INC_SILELIS_CODE_DEVICE_AUDIO_ESP32BLUETOOTH_ENUMS_STRUCTS_H_ */
