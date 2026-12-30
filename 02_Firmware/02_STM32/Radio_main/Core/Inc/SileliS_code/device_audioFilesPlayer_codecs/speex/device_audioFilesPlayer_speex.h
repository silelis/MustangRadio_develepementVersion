/*
 * device_audioFilesPlayer_speex.h
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_SPEEX_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_SPEEX_H_

#include <SileliS_code/device_audioFilesPlayer_codecs/ogg/device_audioFilesPlayer_oggContainer.h>

#ifdef AUDIO_CODEC_SPEEX		//brak biblioteki na dysku = plik pusty
extern "C" {
#include "../../../../../Middlewares/Third_Party/speex/include/speex/speex.h"
#include "../../../../../Middlewares/Third_Party/speex/include/speex/speex_stereo.h"
}

//Dekoder Speex w pojemniku OGG - biblioteka libspeex. Opis: device_audioFilesPlayer_speex.cpp.
class audioFilesPlayerDecoderSpeex : public audioFilesPlayerDecoderOggContainer {
public:
	audioFilesPlayerDecoderSpeex(void);
	~audioFilesPlayerDecoderSpeex(void) override;

private:
	static constexpr uint32_t HEADER_COUNT = 2;						//pakiety nagłówka: opis, komentarze
	static constexpr uint32_t MAX_FRAMES_PER_PACKET = 64;
	static constexpr size_t NEEDED_MEMORY = 65536;					//[B] zapas sterty; biblioteka nie sprawdza, czy pamięć dostała

	void restartCodec(void) override;
	uint32_t getPacketSamples(ogg_packet *pPacket, bool isFirst) override;
	void usePacket(ogg_packet *pPacket) override;
	size_t takePcm(int16_t *pPcm, size_t maxSamples) override;
	size_t getMinPcmSpace(void) const override { return (size_t) frameSamples; }
	uint32_t getPreroll(void) const override { return 2 * framesPerPacket * (uint32_t) frameSamples; }
	bool isIdPacket(const uint8_t *pId, size_t idSize) const override;
	bool startCodec(uint8_t *pId, size_t idSize, uint8_t *pSetup, size_t setupSize) override;

	void *pSpeex;													//stan dekodera
	SpeexBits bits;													//pakiet, z którego czyta biblioteka
	SpeexStereoState stereo;
	uint32_t framesPerPacket;
	uint32_t framesLeft;											//ile ramek zostało w bieżącym pakiecie
	int frameSamples;												//próbek na kanał w ramce
};

#endif /* AUDIO_CODEC_SPEEX */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_SPEEX_H_ */
