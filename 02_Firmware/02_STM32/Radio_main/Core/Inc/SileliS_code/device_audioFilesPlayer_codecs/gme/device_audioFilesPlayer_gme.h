/*
 * device_audioFilesPlayer_gme.h
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_GME_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_GME_H_

#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderEmulator.h>

#ifdef AUDIO_CODEC_GME		//brak biblioteki na dysku = plik pusty

#include <SileliS_code/device_audioFilesPlayer_codecs/gme/device_audioFilesPlayer_gmeLibrary.h>

//Dekoder muzyki z gier: NSF, SPC, GBS, VGM, VGZ - biblioteka Game Music Emu. Opis: device_audioFilesPlayer_gme.cpp.
class audioFilesPlayerDecoderGme : public audioFilesPlayerDecoderEmulator {
public:
	audioFilesPlayerDecoderGme(void);

private:
	uint8_t *readFile(size_t *pSize);
	uint8_t *unpackFile(uint8_t *pPacked, size_t packedSize, size_t *pSize);
	void generate(int16_t *pPcm, size_t samples) override { gmeLibraryGenerate(pPcm, samples); }
	size_t getBufferedSamples(void) override { return gmeLibraryGetBufferedSamples(); }
};

#endif /* AUDIO_CODEC_GME */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_GME_H_ */
