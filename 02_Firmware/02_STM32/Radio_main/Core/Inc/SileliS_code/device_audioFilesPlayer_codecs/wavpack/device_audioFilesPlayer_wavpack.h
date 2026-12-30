/*
 * device_audioFilesPlayer_wavpack.h
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_WAVPACK_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_WAVPACK_H_

#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderTimeline.h>

#ifdef AUDIO_CODEC_WAVPACK		//brak biblioteki na dysku = plik pusty

//Dekoder WavPack - biblioteka libwavpack. Opis: device_audioFilesPlayer_wavpack.cpp.
class audioFilesPlayerDecoderWavpack : public audioFilesPlayerDecoderTimeline {
public:
	audioFilesPlayerDecoderWavpack(void);
	~audioFilesPlayerDecoderWavpack(void) override;

private:
	static constexpr size_t PART_SAMPLES = 256;						//próbek na kanał w jednym odczycie z biblioteki (32 bity, na stosie)

	bool seekTo(uint64_t sample) override;
	size_t decodePart(int16_t *pPcm, size_t maxSamples) override;
	static int32_t readBytes(void *pId, void *pBuffer, int32_t size);
	static int64_t getPosition(void *pId);
	static int setPosition(void *pId, int64_t position);
	static int movePosition(void *pId, int64_t delta, int mode);
	static int pushBackByte(void *pId, int value);
	static int64_t getLength(void *pId);
	static int canSeek(void *pId);

	void *pWavpack;													//WavpackContext
	uint64_t position;												//w pliku, od getAudioStart() [B]
	int pushedByte;													//bajt oddany przez bibliotekę; -1 = nie ma
	bool isFloat;
	int shift;														//o ile bitów zmniejszyć próbkę do 16 bitów; ujemne = zwiększyć
};

#endif /* AUDIO_CODEC_WAVPACK */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_WAVPACK_H_ */
