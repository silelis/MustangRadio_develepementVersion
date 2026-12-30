/*
 * device_audioFilesPlayer_opus.h
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_OPUS_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_OPUS_H_

#include <SileliS_code/device_audioFilesPlayer_oggContainer.h>

#if __has_include("../../../Middlewares/Third_Party/opus/include/opus.h") && __has_include("../../../Middlewares/Third_Party/libogg/include/ogg/ogg.h")		//brak biblioteki na dysku = plik pusty
#include "../../../Middlewares/Third_Party/opus/include/opus.h"

//Dekoder Opus w pojemniku OGG - biblioteka libopus. Opis: device_audioFilesPlayer_opus.cpp.
class audioFilesPlayerDecoderOpus : public audioFilesPlayerDecoderOggContainer {
public:
	audioFilesPlayerDecoderOpus(void);
	~audioFilesPlayerDecoderOpus(void) override;
	bool isReady(void) const override { return (pOpus != nullptr) && (headerSize > 0); }
	size_t getMaxPcmSamples(void) const override { return PCM_SAMPLES; }

private:
	static constexpr size_t PCM_SAMPLES = 4096;						//[int16_t], oba kanały
	static constexpr uint32_t HEADER_COUNT = 2;						//pakiety nagłówka: opis, komentarze
	static constexpr uint32_t SAMPLE_RATE = 48000;					//[Hz]; Opus zawsze gra z taką
	static constexpr int MAX_PACKET_SAMPLES = 5760;					//na kanał: najdłuższy pakiet, 120 ms

	void decodeStream(int16_t *pPcm, frame_t *pFrame) override;
	void restartStream(void) override;
	bool isIdPacket(const uint8_t *pId, size_t idSize) const override;
	bool startCodec(uint8_t *pId, size_t idSize, uint8_t *pSetup, size_t setupSize) override;

	OpusDecoder *pOpus;
	char *pScratch;													//pamięć robocza biblioteki
	int16_t *pPacketPcm;											//zdekodowany pakiet, oddawany kawałkami
	int packetSamples;												//ile próbek na kanał jest w pPacketPcm
	int packetUsed;													//ile z nich już oddano
	int channels;
	bool isMultistream;												//true = więcej niż 2 kanały, gra tylko lewy i prawy przód
	int startSkip;													//tyle próbek z początku utworu pominąć (rozbieg kodera)
	int skipSamples;												//ile jeszcze zostało do pominięcia
};

#endif /* __has_include */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_OPUS_H_ */
