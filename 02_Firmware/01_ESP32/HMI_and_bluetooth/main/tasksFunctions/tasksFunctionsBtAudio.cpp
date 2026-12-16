#include "tasksFunctionsBtAudio.h"
#include <algorithm>	//std::min
#include <string.h>
#include "i2c_engine/i2c_engine_slave.h"	// i2cErrorHandler - nieznana podkomenda BT
#include "common/myPrintfTask/myPrintfTask.h"	// logi przez task printujący (pPrintf->feedPrintf) - klasa wspólna z STM32

extern i2cEngin_slave *p_i2cSlave;	// tasksFunctions.cpp
bt_audio_sink *pBtAudio = nullptr;

/*---------------------------------------------------------------
 * Task wykonujący ramki BT od STM32 (I2C_COMMAND_GROUP_BTAUDIO):
 * kolejkę obiektu BT wypełnia parser I2C (i2cReceivedDataParser).
 * Długie operacje BT (On/Off A2DP) wykonywane tutaj, nie w tasku
 * parsera.
 * Parameters:
 * void *btAudioObject - bt_audio_sink* (obiekt BT)
 * Returns:
 * NONE
 * pData ramki: właściciel ten task - zwalniany zaraz po skopiowaniu.
 *---------------------------------------------------------------*/
void btAudioReceivedDataParser(void *btAudioObject)
{
	bt_audio_sink *btAudio = (bt_audio_sink *)btAudioObject;
	configASSERT(btAudio);
	i2cFrame_transmitQueue tempBuffer;
	i2cFrame_btAudio localBtAudioFrame;
	for (;;)
	{
		if (btAudio->QueueReceiveFormI2cParsingTask(&tempBuffer, portMAX_DELAY) == pdTRUE)
		{
			localBtAudioFrame = {};	//ramka krótsza niż i2cFrame_btAudio - reszta zerami
			memcpy(&localBtAudioFrame, tempBuffer.pData, std::min((size_t)tempBuffer.dataSize, sizeof(i2cFrame_btAudio)));	//dataSize sprawdził transport I2C (nagłówek..I2C_FRAME_MAX_LEN), CRC - parser
			btAudio->QueueDeleteDataFormI2cParsingTask(tempBuffer);	//pData zwalniany zaraz po skopiowaniu
			switch (localBtAudioFrame.btAudioData.btAudioSubcommand)
			{
				case BT_SUBCOMMAND_CMD_DEVICE_ON_OFF:
					pPrintf->feedPrintf("BT audio task: DEVICE_ON_OFF %u", (unsigned int)localBtAudioFrame.btAudioData.btAudioUnion.btAudioDeviceOn_Off);
					switch ((uint8_t)localBtAudioFrame.btAudioData.btAudioUnion.btAudioDeviceOn_Off)	//(uint8_t): switch na bool - ostrzeżenie -Wswitch-bool
					{
						case BT_AUDIO_DEVICE_ON:
							btAudio->btAudioDeviceOn();		//guard podwójnego On - w metodzie
							break;
						case BT_AUDIO_DEVICE_OFF:
							btAudio->btAudioDeviceOff();	//high-Z przed OFF i guard podwójnego Off - w metodzie
							break;
						default:	//bajt ramki spoza 0/1 - uszkodzona ramka, BT bez zmian
							pPrintf->feedPrintf("BT audio task: DEVICE_ON_OFF - invalid value");
							break;
					}
					break;
				case BT_SUBCOMMAND_CMD_AUDIO:
					switch (localBtAudioFrame.btAudioData.btAudioUnion.audioSinkCommand)	//guard BT wyłączony - w metodach btAudio*
					{
						case Play:			btAudio->btAudioPlay();			break;
						case Stop:			btAudio->btAudioStop();			break;
						case Pause:			btAudio->btAudioPause();		break;
						case Next:			btAudio->btAudioNext();			break;
						case Previous:		btAudio->btAudioPrevious();		break;
						case FastForward:	btAudio->btAudioFastForward();	break;
						case Rewind:		btAudio->btAudioRewind();		break;
						case PlayPauseToggle:		btAudio->btAudioPlayPauseToggle();	break;
						default:
							pPrintf->feedPrintf("BT audio task: unknown audio command 0x%02x", (unsigned int)localBtAudioFrame.btAudioData.btAudioUnion.audioSinkCommand);
							break;
					}
					break;
				case BT_SUBCOMMAND_CMD_STATE_REQUEST:
					btAudio->sendToMasterDeviceOnOffState();	//migawka: wszystkie ramki stanu po kolei (4 ramki - kolejka TX ma 20)
					btAudio->sendToMasterConnectionState();
					btAudio->sendToMasterAVRCPlayStatus();
					btAudio->sendToMasterI2sPinsState();
					break;
				default:
					pPrintf->feedPrintf("BT audio task: unknown subcommand 0x%02x", (unsigned int)localBtAudioFrame.btAudioData.btAudioSubcommand);
					p_i2cSlave->i2cErrorHandler(I2C_ERR_UNKNOWN_SUBCOMMAND, (I2C_COMMAND_GROUP_BTAUDIO << 8) | localBtAudioFrame.btAudioData.btAudioSubcommand);	// akcja DROP_FRAME (log + licznik), BT bez zmian
					break;
			}
		}
	}
}
