/*
 * device_audioFilesPlayer_tta.h
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_TTA_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_TTA_H_

#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderTimeline.h>

#ifdef AUDIO_CODEC_TTA		//brak biblioteki na dysku = plik pusty

//Dekoder TTA (True Audio, TTA1) - biblioteka libtta. Opis: device_audioFilesPlayer_tta.cpp.
class audioFilesPlayerDecoderTta : public audioFilesPlayerDecoderTimeline {
public:
	audioFilesPlayerDecoderTta(void);
	~audioFilesPlayerDecoderTta(void) override;
	//Czytanie pliku dla biblioteki
	size_t readBytes(void *pBuffer, size_t size);
	void setPosition(uint32_t newPosition) { position = newPosition; }
	uint32_t getLength(void) const { return (uint32_t) (file.getSize() - file.getAudioStart()); }

private:
	static constexpr size_t PART_SAMPLES = 1024;					//próbek na kanał z jednego get_samples() (PCM_BUFFER_LENGTH)
	static constexpr uint8_t OUTPUT_SHIFT = 13;						//biblioteka oddaje 29 bitów (TTA_OUTPUT_DEPTH), I2S bierze 16

	bool seekTo(uint64_t sample) override;
	size_t decodePart(int16_t *pPcm, size_t maxSamples) override;
	bool readPart(void);

	int32_t *pPart;													//jeden kawałek z biblioteki, kanały na przemian
	size_t partSamples;												//próbek na kanał w pPart
	size_t partUsed;												//ile z nich już oddano
	uint32_t frameSamples;											//próbek w ramce pliku; skok trafia tylko w początek ramki
	uint64_t nextSample;											//próbka, którą odda następny decodePart()
	uint32_t position;												//w pliku, od getAudioStart() [B]
};

#endif /* AUDIO_CODEC_TTA */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_TTA_H_ */
