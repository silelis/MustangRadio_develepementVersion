/*
 * device_audioFilesPlayer_aac.h
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_AAC_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_AAC_H_

#include <SileliS_code/device_audioFilesPlayer_decoderSwitch.h>

#if __has_include("../../../../../Middlewares/Third_Party/pvaac/pvmp4audiodecoder_api.h")	//brak biblioteki na dysku = plik pusty
#ifndef OSCL_IMPORT_REF
#define OSCL_IMPORT_REF												//makro z Androida - tu zbędne
#endif
#include "../../../../../Middlewares/Third_Party/pvaac/pvmp4audiodecoder_api.h"

//Sam dekoder AAC (LC, HE-AAC, HE-AAC v2), bez formatu pliku. Opis: device_audioFilesPlayer_aac.cpp.
class audioFilesPlayerAacCore {
public:
	static constexpr size_t PCM_SAMPLES = 4096;						//[int16_t], najwięcej na ramkę: 2048 na kanał (HE-AAC)
	static constexpr size_t MAX_CONFIG_SIZE = 64;					//[B]

	audioFilesPlayerAacCore(void);
	~audioFilesPlayerAacCore(void);
	bool configure(const uint8_t *pNewConfig, size_t newConfigSize);	//AudioSpecificConfig; false = nieobsługiwany albo brak pamięci
	bool restart(void);												//zapomina poprzedni dźwięk (skok w pliku)
	bool decode(const uint8_t *pData, size_t size, int16_t *pPcm, audioFilesPlayerDecoderSwitch::frame_t *pFrame);

private:
	tPVMP4AudioDecoderExternal external;
	void *pMemory;													//ok. 108 KB
	uint8_t config[MAX_CONFIG_SIZE];
	size_t configSize;												//0 = nie skonfigurowany
};

//Dekoder plików .aac (ADTS).
class audioFilesPlayerDecoderAac : public audioFilesPlayerDecoderSwitch {
public:
	void reset(void) override;
	void decodeFrame(const uint8_t *pData, size_t size, int16_t *pPcm, frame_t *pFrame) override;
	size_t getMinInputSize(void) const override { return MIN_INPUT_SIZE; }
	size_t getMaxPcmSamples(void) const override { return audioFilesPlayerAacCore::PCM_SAMPLES; }

private:
	static constexpr size_t MIN_INPUT_SIZE = 4096;					//[B]; ramka stereo ma najwyżej 1536 B + nagłówek, reszta na sprawdzenie następnej
	static constexpr size_t HEADER_SIZE = 7;
	static size_t getFrameSize(const uint8_t *pData);
	audioFilesPlayerAacCore core;
	uint8_t config[2] = { 0, 0 };
};

#endif /* __has_include */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_AAC_H_ */
