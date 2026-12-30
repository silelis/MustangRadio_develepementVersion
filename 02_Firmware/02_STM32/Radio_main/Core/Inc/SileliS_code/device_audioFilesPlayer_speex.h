/*
 * device_audioFilesPlayer_speex.h
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_SPEEX_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_SPEEX_H_

#include <SileliS_code/device_audioFilesPlayer_oggContainer.h>

#ifdef AUDIO_CODEC_SPEEX		//brak biblioteki na dysku = plik pusty
extern "C" {
#include "../../../Middlewares/Third_Party/speex/include/speex/speex.h"
#include "../../../Middlewares/Third_Party/speex/include/speex/speex_stereo.h"
}

//Dekoder Speex w pojemniku OGG - biblioteka libspeex. Opis: device_audioFilesPlayer_speex.cpp.
class audioFilesPlayerDecoderSpeex : public audioFilesPlayerDecoderOggContainer {
public:
	audioFilesPlayerDecoderSpeex(void);
	~audioFilesPlayerDecoderSpeex(void) override;
	bool isReady(void) const override { return (pSpeex != nullptr) && (headerSize > 0); }
	size_t getMaxPcmSamples(void) const override { return PCM_SAMPLES; }

private:
	static constexpr size_t PCM_SAMPLES = 640 * 2;					//[int16_t]: najdłuższa ramka (32 kHz, 20 ms), oba kanały
	static constexpr uint32_t HEADER_COUNT = 2;						//pakiety nagłówka: opis, komentarze
	static constexpr uint32_t MIN_SAMPLE_RATE = 8000;				//[Hz]; tyle umie I2S
	static constexpr uint32_t MAX_SAMPLE_RATE = 48000;
	static constexpr uint32_t MAX_FRAMES_PER_PACKET = 64;
	static constexpr size_t NEEDED_MEMORY = 65536;					//[B] zapas sterty; biblioteka nie sprawdza, czy pamięć dostała

	void decodeStream(int16_t *pPcm, frame_t *pFrame) override;
	void restartStream(void) override;
	bool isIdPacket(const uint8_t *pId, size_t idSize) const override;
	bool startCodec(uint8_t *pId, size_t idSize, uint8_t *pSetup, size_t setupSize) override;

	void *pSpeex;													//stan dekodera
	SpeexBits bits;													//pakiet, z którego czyta biblioteka
	SpeexStereoState stereo;
	uint32_t sampleRate;											//[Hz]
	uint8_t channels;
	uint32_t framesPerPacket;
	uint32_t framesLeft;											//ile ramek zostało w bieżącym pakiecie
	int frameSamples;												//próbek na kanał w ramce
};

#endif /* AUDIO_CODEC_SPEEX */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_SPEEX_H_ */
