/*
 * device_audioFilesPlayer_ape.h
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_APE_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_APE_H_

#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderTimeline.h>

#ifdef AUDIO_CODEC_APE		//brak biblioteki na dysku = plik pusty

#include "../../../../../Middlewares/Third_Party/monkeysaudio/apeDecoder.h"

//Dekoder APE (Monkey's Audio 3.95 i nowsze). Opis: device_audioFilesPlayer_ape.cpp.
class audioFilesPlayerDecoderApe : public audioFilesPlayerDecoderTimeline {
public:
	audioFilesPlayerDecoderApe(void);
	~audioFilesPlayerDecoderApe(void) override;
	bool isCpuTooSlow(void) const override { return info.compressionLevel >= TOO_SLOW_LEVEL; }

private:
	bool seekTo(uint64_t sample) override;
	size_t decodePart(int16_t *pPcm, size_t maxSamples) override;
	bool startFrame(uint32_t newFrame);
	void saveState(void);
	bool loadState(uint64_t sample);
	static size_t readCallback(void *pContext, uint64_t offset, void *pBuffer, size_t size);

	static constexpr size_t MAX_HISTORY_SIZE = 65536;				//[B]
	static constexpr uint32_t MAX_HISTORY_COUNT = 160;				//zapisów; co 0,1 s, gdy tyle się zmieści
	static constexpr uint32_t HISTORY_TIME_S = 16;					//z ilu ostatnich sekund
	static constexpr uint32_t TOO_SLOW_LEVEL = 5000;				//Insane: ok. 211 % procesora

	apeDecoder_t *pApe;
	apeInfo_t info;
	uint32_t frame;													//dekodowana ramka pliku
	uint64_t nextSample;											//próbka, którą odda następny apeDecode()
	bool isFrameStarted;											//false = najpierw startFrame()
	//Zapisane stany dekodera z ostatnich sekund: szybkie cofanie
	uint8_t *pHistory;												//nullptr = brak pamięci, cofanie od początku ramki
	size_t stateSize;												//[B], jeden zapis
	uint32_t historyCount;
	uint32_t historyStep;											//[próbki] co ile zapis
	uint64_t historySample[MAX_HISTORY_COUNT];						//próbka, od której gra zapis; 0 = pusty
};

#endif /* AUDIO_CODEC_APE */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_APE_H_ */
