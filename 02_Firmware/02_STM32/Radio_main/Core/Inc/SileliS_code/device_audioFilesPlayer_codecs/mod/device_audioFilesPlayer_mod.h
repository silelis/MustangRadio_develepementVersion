/*
 * device_audioFilesPlayer_mod.h
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_MOD_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_MOD_H_

#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderTimeline.h>

#ifdef AUDIO_CODEC_MOD		//brak biblioteki na dysku = plik pusty

#define LIBXMP_STATIC
#include "../../../../../Middlewares/Third_Party/libxmp-lite/xmp.h"

//Dekoder modułów muzycznych MOD, XM, S3M, IT (Amiga, PC) - biblioteka libxmp-lite. Opis: device_audioFilesPlayer_mod.cpp.
class audioFilesPlayerDecoderMod : public audioFilesPlayerDecoderTimeline {
public:
	audioFilesPlayerDecoderMod(void);
	~audioFilesPlayerDecoderMod(void) override;

private:
	//Czytanie pliku dla biblioteki; pUser = ten obiekt
	static unsigned long readFile(void *pOut, unsigned long size, unsigned long count, void *pUser);
	static int seekInFile(void *pUser, long offset, int origin);
	static long tellFile(void *pUser);

	bool seekTo(uint64_t sample) override;
	size_t decodePart(int16_t *pPcm, size_t maxSamples) override;
	bool playTick(void);

	xmp_context context;											//biblioteka; nullptr = brak pamięci
	uint64_t position;												//w pliku, od getAudioStart() [B]
	uint64_t nextSample;											//próbka, którą odda następny decodePart()
	size_t tickSamples;												//próbek na kanał w ostatnim takcie
	size_t tickUsed;												//ile z nich już oddano
	xmp_frame_info tick;											//ostatni takt; tick.buffer należy do biblioteki. Duże (ok. 2 KB), dlatego nie na stosie
};

#endif /* AUDIO_CODEC_MOD */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_MOD_H_ */
