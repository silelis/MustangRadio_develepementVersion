/*
 * device_audioFilesPlayer_flac.h
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_FLAC_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_FLAC_H_

#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderTimeline.h>

#ifdef dr_flac_h													//brak biblioteki dr_flac na dysku = plik pusty

//Dekoder FLAC - biblioteka dr_flac. Opis: device_audioFilesPlayer_flac.cpp.
class audioFilesPlayerDecoderFlac : public audioFilesPlayerDecoderTimeline {
public:
	audioFilesPlayerDecoderFlac(void);
	~audioFilesPlayerDecoderFlac(void) override;

private:
	static constexpr uint32_t MAX_BAD_FRAMES = 1000;				//uszkodzone ramki pod rząd, potem koniec utworu

	bool seekTo(uint64_t sample) override;
	size_t decodePart(int16_t *pPcm, size_t maxSamples) override;
	uint64_t findTotalSamples(void);
	static size_t readCallback(void *pUserData, void *pBufferOut, size_t bytesToRead);
	static drflac_bool32 seekCallback(void *pUserData, int offset, drflac_seek_origin origin);
	static drflac_bool32 tellCallback(void *pUserData, drflac_int64 *pCursor);

	drflac *pFlac;
	uint64_t position;												//miejsce czytania [B od początku pliku]
};

#endif /* dr_flac_h */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_FLAC_H_ */
