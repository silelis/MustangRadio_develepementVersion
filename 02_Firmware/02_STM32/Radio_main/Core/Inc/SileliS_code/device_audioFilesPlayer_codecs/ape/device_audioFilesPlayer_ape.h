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

private:
	bool seekTo(uint64_t sample) override;
	size_t decodePart(int16_t *pPcm, size_t maxSamples) override;
	bool startFrame(uint32_t newFrame);
	static size_t readCallback(void *pContext, uint64_t offset, void *pBuffer, size_t size);

	apeDecoder_t *pApe;
	apeInfo_t info;
	uint32_t frame;													//dekodowana ramka pliku
	uint64_t nextSample;											//próbka, którą odda następny apeDecode()
	bool isFrameStarted;											//false = najpierw startFrame()
};

#endif /* AUDIO_CODEC_APE */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_APE_H_ */
