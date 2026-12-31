/*
 * device_audioFilesPlayer_sid.h
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_SID_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_SID_H_

#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderEmulator.h>

#ifdef AUDIO_CODEC_SID		//brak biblioteki na dysku = plik pusty

#include <SileliS_code/device_audioFilesPlayer_codecs/sid/device_audioFilesPlayer_sidLibrary.h>

//Dekoder SID (muzyka z Commodore 64) - biblioteka cRSID. Opis: device_audioFilesPlayer_sid.cpp.
class audioFilesPlayerDecoderSid : public audioFilesPlayerDecoderEmulator {
public:
	audioFilesPlayerDecoderSid(void);

private:
	bool openFile(void);
	void generate(int16_t *pPcm, size_t samples) override { sidLibraryGenerate(pPcm, samples); }
	void syncState(void) override { sidLibrarySync(); }
};

#endif /* AUDIO_CODEC_SID */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_SID_H_ */
