/*
 * device_audioFilesPlayer_sid.h
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_SID_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_SID_H_

#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderTimeline.h>

#ifdef AUDIO_CODEC_SID		//brak biblioteki na dysku = plik pusty

#include <SileliS_code/device_audioFilesPlayer_codecs/sid/device_audioFilesPlayer_sidLibrary.h>

//Dekoder SID (muzyka z Commodore 64) - biblioteka cRSID. Opis: device_audioFilesPlayer_sid.cpp.
class audioFilesPlayerDecoderSid : public audioFilesPlayerDecoderTimeline {
public:
	audioFilesPlayerDecoderSid(void);
	~audioFilesPlayerDecoderSid(void) override;

private:
	static constexpr uint32_t PLAY_SECONDS = 180;					//[s]; pliki SID nie mają zapisanego końca (użytkownik 2026-12-31)
	static constexpr uint32_t SNAPSHOT_SAMPLES = 5 * SID_SAMPLE_RATE;	//co tyle dźwięku zapis stanu do przewijania
	static constexpr size_t SNAPSHOT_COUNT = PLAY_SECONDS * SID_SAMPLE_RATE / SNAPSHOT_SAMPLES;

	bool openFile(void);
	bool seekTo(uint64_t sample) override;
	size_t decodePart(int16_t *pPcm, size_t maxSamples) override;

	sidSnapshot_t *pSnapshots[SNAPSHOT_COUNT];						//[i] = stan po i * SNAPSHOT_SAMPLES próbkach; nullptr = tam jeszcze nie grało
	uint64_t nextSample;											//próbka, którą odda następny decodePart()
};

#endif /* AUDIO_CODEC_SID */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_SID_H_ */
