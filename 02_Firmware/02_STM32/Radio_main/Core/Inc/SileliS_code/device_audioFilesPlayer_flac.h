/*
 * device_audioFilesPlayer_flac.h
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_FLAC_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_FLAC_H_

#include <SileliS_code/device_audioFilesPlayer_decoderStream.h>

#ifdef dr_flac_h													//brak biblioteki dr_flac na dysku = plik pusty

//Dekoder FLAC - biblioteka dr_flac. Opis: device_audioFilesPlayer_flac.cpp.
class audioFilesPlayerDecoderFlac : public audioFilesPlayerDecoderStream {
public:
	audioFilesPlayerDecoderFlac(void);
	~audioFilesPlayerDecoderFlac(void) override;
	bool isReady(void) const override { return isHeaderOk; }
	size_t getMaxPcmSamples(void) const override { return PCM_SAMPLES; }

private:
	static constexpr size_t PCM_SAMPLES = 4096;						//[int16_t], oba kanały; blok FLAC dzielony na kilka wywołań
	void decodeStream(int16_t *pPcm, frame_t *pFrame) override;
	void restartStream(void) override;
	static size_t readCallback(void *pUserData, void *pBufferOut, size_t bytesToRead);
	static drflac_bool32 seekCallback(void *pUserData, int offset, drflac_seek_origin origin);
	static drflac_bool32 tellCallback(void *pUserData, drflac_int64 *pCursor);
	static void metadataCallback(void *pUserData, drflac_metadata *pMetadata);

	drflac *pFlac;
	bool isHeaderOk;												//false = biblioteka czyta jeszcze nagłówek z pliku
	uint64_t headerPosition;										//miejsce czytania nagłówka [B od początku pliku]
	uint32_t maxBlockSamples;										//z nagłówka: największy blok [próbek na kanał]
	uint32_t maxFrameBytes;											//z nagłówka: największa ramka [B]; 0 = nie podano
};

#endif /* dr_flac_h */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_FLAC_H_ */
