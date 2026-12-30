/*
 * device_audioFilesPlayer_opus.h
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_OPUS_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_OPUS_H_

#include <SileliS_code/device_audioFilesPlayer_codecs/ogg/device_audioFilesPlayer_oggContainer.h>

#if __has_include("../../../../../Middlewares/Third_Party/opus/include/opus.h") && __has_include("../../../../../Middlewares/Third_Party/libogg/include/ogg/ogg.h")		//brak biblioteki na dysku = plik pusty
#include "../../../../../Middlewares/Third_Party/opus/include/opus.h"

//Dekoder Opus w pojemniku OGG - biblioteka libopus. Opis: device_audioFilesPlayer_opus.cpp.
class audioFilesPlayerDecoderOpus : public audioFilesPlayerDecoderOggContainer {
public:
	audioFilesPlayerDecoderOpus(void);
	~audioFilesPlayerDecoderOpus(void) override;

private:
	static constexpr uint32_t HEADER_COUNT = 2;						//pakiety nagłówka: opis, komentarze
	static constexpr uint32_t SAMPLE_RATE = 48000;					//[Hz]; Opus zawsze gra z taką
	static constexpr int MAX_PACKET_SAMPLES = 5760;					//na kanał: najdłuższy pakiet, 120 ms
	static constexpr uint32_t PREROLL = 3840 + MAX_PACKET_SAMPLES;	//[próbki]: po skoku dekoder potrzebuje 80 ms, żeby dźwięk był poprawny

	void restartCodec(void) override;
	uint32_t getPacketSamples(ogg_packet *pPacket, bool isFirst) override;
	void usePacket(ogg_packet *pPacket) override;
	size_t takePcm(int16_t *pPcm, size_t maxSamples) override;
	uint32_t getStartSkip(void) const override { return startSkip; }
	uint32_t getPreroll(void) const override { return PREROLL; }
	bool isIdPacket(const uint8_t *pId, size_t idSize) const override;
	bool startCodec(uint8_t *pId, size_t idSize, uint8_t *pSetup, size_t setupSize) override;

	OpusDecoder *pOpus;
	char *pScratch;													//pamięć robocza biblioteki
	int16_t *pPacketPcm;											//zdekodowany pakiet, oddawany kawałkami
	int packetSamples;												//ile próbek na kanał jest w pPacketPcm
	int packetUsed;													//ile z nich już oddano
	bool isMultistream;												//true = więcej niż 2 kanały, gra tylko lewy i prawy przód
	uint32_t startSkip;												//tyle próbek z początku utworu pominąć (rozbieg kodera)
};

#endif /* __has_include */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_OPUS_H_ */
