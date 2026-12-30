/*
 * device_audioFilesPlayer_m4a.h
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_M4A_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_M4A_H_

#include <SileliS_code/device_audioFilesPlayer_codecs/aac/device_audioFilesPlayer_aac.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/m4a/device_audioFilesPlayer_alac.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/m4a/device_audioFilesPlayer_m4aFile.h>

#ifdef AUDIO_CODEC_M4A												//brak biblioteki AAC albo ALAC na dysku = plik pusty

//Dekoder plików M4A / MP4 z dźwiękiem AAC albo ALAC. Opis: device_audioFilesPlayer_m4a.cpp.
class audioFilesPlayerDecoderM4a : public audioFilesPlayerDecoderSwitch {
public:
	audioFilesPlayerDecoderM4a(void);
	~audioFilesPlayerDecoderM4a(void) override;
	void reset(void) override { isStarted = false; }
	void decodeFrame(const uint8_t *pData, size_t size, int16_t *pPcm, frame_t *pFrame) override;
	size_t getMinInputSize(void) const override { return 4096; }
	size_t getMaxPcmSamples(void) const override { return audioFilesPlayerAacCore::PCM_SAMPLES; }
	bool isReady(void) const override { return sampleRate > 0; }

private:
	static constexpr size_t AAC_BUFFER_SIZE = 8192;					//[B]; ramka stereo ma najwyżej 1536 B
	static constexpr uint32_t ALAC_PART_SAMPLES = 2048;				//na kanał; ramka ALAC (zwykle 4096) dzielona na kilka wywołań
	static constexpr size_t MAX_RESERVE = 1024;						//[B]
	bool openAac(void);
	void start(void);
	void decodeAac(int16_t *pPcm, frame_t *pFrame);
	void decodeAlac(int16_t *pPcm, frame_t *pFrame);

	audioFilesPlayerDecoderFile file;
	audioFilesPlayerM4aFile m4a;
	audioFilesPlayerAacCore aac;
	audioFilesPlayerAlacCore alac;
	uint8_t *pAacFrame;
	uint32_t sampleRate;											//0 = pliku nie da się grać
	size_t frameSize;												//ostatniej ramki [B]; 0 = koniec utworu
	uint32_t alacSamples;											//w ostatniej ramce, na kanał
	uint32_t alacUsed;												//ile z nich już oddano
	bool isStarted;													//false = po reset(): ustawić ramkę według czasu
	uint32_t firstFrame;											//od której ramki gra (start, skok, wznowienie)
	uint64_t acknowledgedBytes;										//ile bajtów oddano odtwarzaczowi od firstFrame
};

#endif /* AUDIO_CODEC_M4A */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_M4A_H_ */
