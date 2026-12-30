/*
 * device_audioFilesPlayer_ogg.h
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_OGG_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_OGG_H_

#include <SileliS_code/device_audioFilesPlayer_decoderStream.h>

#if __has_include("../../../Middlewares/Third_Party/tremor/ivorbiscodec.h")		//brak biblioteki na dysku = plik pusty
#include "../../../Middlewares/Third_Party/tremor/ivorbiscodec.h"

//Dekoder OGG Vorbis - biblioteki Tremor i libogg. Opis: device_audioFilesPlayer_ogg.cpp.
class audioFilesPlayerDecoderOgg : public audioFilesPlayerDecoderStream {
public:
	audioFilesPlayerDecoderOgg(void);
	~audioFilesPlayerDecoderOgg(void) override;
	bool isReady(void) const override { return isVorbisReady && (headerSize > 0); }
	size_t getMaxPcmSamples(void) const override { return PCM_SAMPLES; }

private:
	static constexpr size_t PCM_SAMPLES = 4096;						//[int16_t], oba kanały; blok Vorbis dzielony na kilka wywołań
	static constexpr size_t INPUT_SIZE = 1024;						//[B]; mały, bo skok (FF / FR) gubi zawartość bufora
	static constexpr size_t READ_SIZE = 1024;						//[B] porcja dla libogg
	static constexpr size_t MAX_SETUP_SIZE = 65536;					//[B] tabele dekodera; zwykle 3 - 8 KB
	static constexpr size_t MIN_FREE_MEMORY = 200 * 1024;			//[B] biblioteka nie sprawdza, czy dostała pamięć
	static constexpr size_t MAX_IGNORED_STREAMS = 4;

	void decodeStream(int16_t *pPcm, frame_t *pFrame) override;
	void restartStream(void) override;
	bool openStream(bool isAnySerial, uint32_t serial);
	bool startVorbis(uint8_t *pId, size_t idSize, uint8_t *pSetup, size_t setupSize);
	void closeVorbis(void);
	void usePage(ogg_page *pPage);

	vorbis_info info;
	vorbis_dsp_state dsp;
	vorbis_block block;
	bool isVorbisReady;												//true = tabele wczytane, można dekodować
	ogg_sync_state sync;											//bajty -> strony OGG
	ogg_stream_state stream;										//strony -> pakiety Vorbis
	uint32_t streamSerial;											//numer strumienia, który teraz gra
	uint32_t ignoredSerials[MAX_IGNORED_STREAMS];					//strumienie bez Vorbis (np. obraz) - nie szukać ich nagłówków drugi raz
	size_t ignoredCount;
};

#endif /* __has_include */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_OGG_H_ */
