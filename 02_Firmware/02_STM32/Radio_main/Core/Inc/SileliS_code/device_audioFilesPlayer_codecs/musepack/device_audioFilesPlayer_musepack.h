/*
 * device_audioFilesPlayer_musepack.h
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_MUSEPACK_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_MUSEPACK_H_

#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderTimeline.h>

#ifdef AUDIO_CODEC_MUSEPACK		//brak biblioteki na dysku = plik pusty

extern "C" {
#include "../../../../../Middlewares/Third_Party/musepack/include/mpc/mpcdec.h"
}

//Dekoder Musepack (SV7 i SV8) - biblioteka libmpcdec. Opis: device_audioFilesPlayer_musepack.cpp.
class audioFilesPlayerDecoderMusepack : public audioFilesPlayerDecoderTimeline {
public:
	audioFilesPlayerDecoderMusepack(void);
	~audioFilesPlayerDecoderMusepack(void) override;

private:
	bool seekTo(uint64_t sample) override;
	size_t decodePart(int16_t *pPcm, size_t maxSamples) override;
	static mpc_int32_t readBytes(mpc_reader *pReader, void *pBuffer, mpc_int32_t size);
	static mpc_bool_t setPosition(mpc_reader *pReader, mpc_int32_t position);
	static mpc_int32_t getPosition(mpc_reader *pReader);
	static mpc_int32_t getLength(mpc_reader *pReader);
	static mpc_bool_t canSeek(mpc_reader *pReader);

	mpc_reader reader;
	mpc_demux *pMusepack;
	uint64_t position;												//w pliku, od getAudioStart() [B]
	float *pFrame;													//jedna zdekodowana ramka, kanały na przemian
	size_t frameSamples;											//próbek na kanał w pFrame
	size_t frameUsed;												//ile z nich już oddano
};

#endif /* AUDIO_CODEC_MUSEPACK */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_MUSEPACK_H_ */
