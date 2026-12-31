/*
 * device_audioFilesPlayer_wma.h
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_WMA_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_WMA_H_

#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderTimeline.h>

#ifdef AUDIO_CODEC_WMA		//brak biblioteki na dysku = plik pusty

#include <SileliS_code/device_audioFilesPlayer_codecs/wma/device_audioFilesPlayer_asfFile.h>
#include "../../../../../Middlewares/Third_Party/ffmpeg_wma/wmaDecoder.h"

//Dekoder WMA Standard (wersje 1 i 2). Opis: device_audioFilesPlayer_wma.cpp.
class audioFilesPlayerDecoderWma : public audioFilesPlayerDecoderTimeline {
public:
	audioFilesPlayerDecoderWma(void);
	~audioFilesPlayerDecoderWma(void) override;

private:
	bool seekTo(uint64_t sample) override;
	size_t decodePart(int16_t *pPcm, size_t maxSamples) override;
	size_t decodeFrame(int16_t *pPcm);
	using audioFilesPlayerDecoderTimeline::decodeFrame;

	audioFilesPlayerAsfFile asf;
	wmaDecoder_t *pWma;
	int64_t nextSample;												//miejsce w utworze następnej ramki; na początku ujemne (opóźnienie dekodera)
	int64_t firstSample;											//wcześniejsze próbki pominąć (po skoku)
	bool isPositionKnown;											//false = nextSample ustawi czas następnego bloku
};

#endif /* AUDIO_CODEC_WMA */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_WMA_H_ */
