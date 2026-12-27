/*
 * device_audioFilesPlayer.h
 *
 *  Created on: Dec 27, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_H_

#include <SileliS_code/device_fatfs.h>	//fatfsMedia::storageMedia - dane nośników USB / SD

//Odtwarzacz plików audio z USB / SD (KONTEKST_MP3.md 9.2 B). Obiekt istnieje tylko w menu USB / SD (Init -> DestroyInit);
//dane audioFilesMedia leżą w radioStruct.audioDevices.mp3Player - istnieją zawsze.
class audioFilesPlayer {
public:
	enum stm32I2sPinsState_t : uint8_t {	//stan pinów I2S STM32 (PA4 / PA5 / PA7); stan pinów ESP32: radioStruct.audioDevices.bluetooth.highZstateState
		STM32_I2S_PINS_HIGH_Z = 0,			//szyna wolna (tak jest też po resecie)
		STM32_I2S_PINS_ACTIVE				//STM32 nadaje na I2S
	};

	struct audioFilesMedia {
		const fatfsMedia::storageMedia *pStorage[fatfsMedia::MEDIA_COUNT] = { nullptr, nullptr };	//dane nośników (tylko odczyt) - ustawiane w konstruktorze fatfsMedia; indeks fatfsMedia::MEDIA_USB / MEDIA_SD
		stm32I2sPinsState_t stm32I2sPinsState = STM32_I2S_PINS_HIGH_Z;	//po starcie high-Z; zmieniają tylko metody i2sOn() / i2sOff()
		bool audioPlayRandom = false;									//false - po kolei, true - losowo; przetrwa wyjście z menu
	};

	audioFilesPlayer(audioFilesMedia *pMedia);	//pMedia - radioStruct.audioDevices.mp3Player
	~audioFilesPlayer();						//i2sOff() - piny I2S zawsze wracają do high-Z

	bool i2sOn(void);	//piny -> I2S1; tylko przy łączu UP i pinach I2S ESP32 w high-Z (inaczej log, false)
	void i2sOff(void);	//stop DMA i I2S1, piny -> high-Z

private:
	audioFilesMedia *pMedia;
	static constexpr const char *TAG = "Audio files player log:";
};

#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_H_ */
