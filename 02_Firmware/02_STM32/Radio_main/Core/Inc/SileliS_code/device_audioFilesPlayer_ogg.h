/*
 * device_audioFilesPlayer_ogg.h
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_OGG_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_OGG_H_

#include <SileliS_code/device_audioFilesPlayer_oggContainer.h>

#if __has_include("../../../Middlewares/Third_Party/tremor/ivorbiscodec.h")		//brak biblioteki na dysku = plik pusty
#include "../../../Middlewares/Third_Party/tremor/ivorbiscodec.h"

//Dekoder OGG Vorbis - biblioteki Tremor i libogg. Opis: device_audioFilesPlayer_ogg.cpp.
class audioFilesPlayerDecoderOgg : public audioFilesPlayerDecoderOggContainer {
public:
	audioFilesPlayerDecoderOgg(void);
	~audioFilesPlayerDecoderOgg(void) override;
	bool isReady(void) const override { return isVorbisReady && (headerSize > 0); }
	size_t getMaxPcmSamples(void) const override { return PCM_SAMPLES; }

private:
	static constexpr size_t PCM_SAMPLES = 4096;						//[int16_t], oba kanały; blok Vorbis dzielony na kilka wywołań
	static constexpr uint32_t HEADER_COUNT = 3;						//pakiety nagłówka: opis, komentarze, tabele
	static constexpr size_t MIN_FREE_MEMORY = 200 * 1024;			//[B] biblioteka nie sprawdza, czy dostała pamięć

	void decodeStream(int16_t *pPcm, frame_t *pFrame) override;
	void restartStream(void) override;
	bool isIdPacket(const uint8_t *pId, size_t idSize) const override;
	bool startCodec(uint8_t *pId, size_t idSize, uint8_t *pSetup, size_t setupSize) override;
	void closeVorbis(void);

	vorbis_info info;
	vorbis_dsp_state dsp;
	vorbis_block block;
	bool isVorbisReady;												//true = tabele wczytane, można dekodować
};

#endif /* __has_include */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_OGG_H_ */
