/*
 * device_audioFilesPlayer_wav.h
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_WAV_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_WAV_H_

#include <SileliS_code/device_audioFilesPlayer_decoderSwitch.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderFile.h>

#ifdef dr_wav_h														//brak biblioteki dr_wav na dysku = plik pusty

//Dekoder WAV, AIFF i W64 (PCM, float, A-law, u-law, ADPCM) - biblioteka dr_wav. Opis: device_audioFilesPlayer_wav.cpp.
class audioFilesPlayerDecoderWav : public audioFilesPlayerDecoderSwitch {
public:
	audioFilesPlayerDecoderWav(void);
	bool isReady(void) const override { return isHeaderOk; }
	void reset(void) override;
	void decodeFrame(const uint8_t *pData, size_t size, int16_t *pPcm, frame_t *pFrame) override;
	size_t getMinInputSize(void) const override { return MAX_BLOCK_SIZE; }
	size_t getMaxPcmSamples(void) const override { return pcmSamples; }

private:
	static constexpr size_t MAX_BLOCK_SIZE = 4096;					//[B]; tyle odtwarzacz może podać w jednym kawałku (FILE_BUFFER_RESERVE)
	static constexpr size_t PCM_SAMPLES = 2048;						//najmniejszy bufor wyniku [int16_t]
	struct input_t {												//skąd biblioteka czyta: nagłówek - z pliku, dźwięk - z danych odtwarzacza
		audioFilesPlayerDecoderFile *pFile;							//nullptr = czytaj z pData
		uint64_t position;
		const uint8_t *pData;
		size_t size;
	};
	static size_t readCallback(void *pUserData, void *pBufferOut, size_t bytesToRead);
	static drwav_bool32 seekCallback(void *pUserData, int offset, drwav_seek_origin origin);
	static drwav_bool32 tellCallback(void *pUserData, drwav_int64 *pCursor);
	void findPosition(const uint8_t *pData, size_t size);

	audioFilesPlayerDecoderFile file;
	input_t input;
	drwav wav;														//stan po odczytaniu nagłówka; każda ramka zaczyna od jego kopii
	bool isHeaderOk;
	bool isPositionKnown;											//false = po reset(): miejsce w pliku ustali następne decodeFrame()
	uint32_t blockSize;												//[B] najmniejsza porcja pliku, którą można zdekodować osobno
	uint32_t blockSamples;											//próbek na kanał w takiej porcji: PCM 1, ADPCM setki
	size_t pcmSamples;
	int64_t positionError;											//ADPCM: o ile bajtów prawdziwe miejsce różni się od wyliczonego z czasu utworu
	uint8_t searchBlocks;											//ADPCM: o ile bloków w obie strony szukać miejsca w pliku
	uint64_t skipBytes;												//tyle bajtów nagłówka jeszcze pominąć
	uint64_t dataLeft;												//tyle bajtów dźwięku zostało; za nimi bywają teksty i okładka
};

#endif /* dr_wav_h */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_WAV_H_ */
