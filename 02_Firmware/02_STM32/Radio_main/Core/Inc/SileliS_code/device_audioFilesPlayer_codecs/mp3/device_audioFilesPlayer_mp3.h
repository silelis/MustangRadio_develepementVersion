/*
 * device_audioFilesPlayer_mp3.h
 *
 *  Created on: Dec 29, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_MP3_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_MP3_H_

#include <SileliS_code/device_audioFilesPlayer_decoderSwitch.h>

#ifdef MINIMP3_H													//brak biblioteki minimp3 na dysku = plik pusty

//Dekoder MP3 (także MP1 / MP2) - biblioteka minimp3. Opis: device_audioFilesPlayer_mp3.cpp.
class audioFilesPlayerDecoderMp3 : public audioFilesPlayerDecoderSwitch {
public:
	audioFilesPlayerDecoderMp3(void);
	void reset(void) override;
	void decodeFrame(const uint8_t *pData, size_t size, int16_t *pPcm, frame_t *pFrame) override;
	size_t getMinInputSize(void) const override { return 4096; }	//ramka MP3 ma najwyżej 1441 B, dekoder sprawdza też nagłówek następnej
	size_t getMaxPcmSamples(void) const override { return MINIMP3_MAX_SAMPLES_PER_FRAME; }

private:
	mp3dec_t decoder;												//stan dekodera, ok. 6,7 KB; zwykły RAM, Z CACHE (po włączeniu D-Cache): używa go
																	//tylko procesor
};

#endif /* MINIMP3_H */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_MP3_H_ */
