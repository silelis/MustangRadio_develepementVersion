/*
 * device_audioFilesPlayer_ogg.cpp
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Dekoder OGG Vorbis odtwarzacza plików audio. Biblioteki Tremor (liczy na
 * liczbach całkowitych) i libogg, licencja BSD - patrz
 * device_audioFilesPlayer_oggLibrary.c.
 *
 * Strony, pakiety i nagłówki: device_audioFilesPlayer_oggContainer.cpp. Biblioteka
 * dostaje puste komentarze zamiast prawdziwych (bywa w nich okładka).
 */

#include <SileliS_code/device_audioFilesPlayer_ogg.h>

#if __has_include("../../../Middlewares/Third_Party/tremor/ivorbiscodec.h")	//brak biblioteki na dysku = plik pusty

#pragma GCC optimize ("O2")	//także w Debug (-O0): bez optymalizacji dekodowanie może nie nadążyć za graniem

#include <assert.h>
#include <stdlib.h>
#include <string.h>

extern "C" void oggLibraryFreeTemp(void);

audioFilesPlayerDecoderOgg::audioFilesPlayerDecoderOgg(void) :
		audioFilesPlayerDecoderOggContainer(HEADER_COUNT), info { }, dsp { }, block { }, isVorbisReady(false) {
	(void) openFile();
}

audioFilesPlayerDecoderOgg::~audioFilesPlayerDecoderOgg(void) {
	closeVorbis();
}

bool audioFilesPlayerDecoderOgg::isIdPacket(const uint8_t *pId, size_t idSize) const {
	return (idSize >= 7) && (memcmp(pId, "\x01vorbis", 7) == 0);
}

void audioFilesPlayerDecoderOgg::closeVorbis(void) {
	if (isVorbisReady) {
		(void) vorbis_block_clear(&block);
		vorbis_dsp_clear(&dsp);
		isVorbisReady = false;
	}
	vorbis_info_clear(&info);
}

/********************************************************************
 * @brief  Uruchamia bibliotekę z podanymi nagłówkami
 *
 * @return [bool] false - nagłówek uszkodzony albo mało pamięci
 *******************************************************************/
bool audioFilesPlayerDecoderOgg::startCodec(uint8_t *pId, size_t idSize, uint8_t *pSetup, size_t setupSize) {
	static uint8_t emptyComment[] = { 3, 'v', 'o', 'r', 'b', 'i', 's', 0, 0, 0, 0, 0, 0, 0, 0, 1 };
	closeVorbis();
	void *pTest = malloc(MIN_FREE_MEMORY);
	free(pTest);
	if (pTest == nullptr) {
		return false;
	}
	vorbis_comment comment;
	vorbis_info_init(&info);
	vorbis_comment_init(&comment);
	ogg_packet packet = { };
	packet.packet = pId;
	packet.bytes = (long) idSize;
	packet.b_o_s = 1;
	bool isOk = vorbis_synthesis_headerin(&info, &comment, &packet) == 0;
	packet.b_o_s = 0;
	packet.packet = emptyComment;
	packet.bytes = sizeof(emptyComment);
	isOk = isOk && (vorbis_synthesis_headerin(&info, &comment, &packet) == 0);
	packet.packet = pSetup;
	packet.bytes = (long) setupSize;
	isOk = isOk && (vorbis_synthesis_headerin(&info, &comment, &packet) == 0);
	vorbis_comment_clear(&comment);
	isOk = isOk && (vorbis_synthesis_init(&dsp, &info) == 0);
	oggLibraryFreeTemp();
	if (isOk) {
		(void) vorbis_block_init(&dsp, &block);
		isVorbisReady = true;
	}
	return isOk;
}

/********************************************************************
 * @brief  Nowe miejsce w pliku: następna cała strona znajdzie się sama
 * 			(napis OggS i suma kontrolna)
 *******************************************************************/
void audioFilesPlayerDecoderOgg::restartStream(void) {
	audioFilesPlayerDecoderOggContainer::restartStream();
	if (isVorbisReady) {
		(void) vorbis_synthesis_restart(&dsp);
	}
}

/********************************************************************
 * @brief  Dekoduje następny kawałek
 *
 * Kolejność: gotowe próbki -> pakiet. Więcej niż 2
 * kanały: gra pierwszy i ostatni z przodu (w Vorbis: lewy, środek, prawy...).
 *******************************************************************/
void audioFilesPlayerDecoderOgg::decodeStream(int16_t *pPcm, frame_t *pFrame) {
	while (true) {
		ogg_int32_t **ppChannels = nullptr;
		int samples = isVorbisReady ? vorbis_synthesis_pcmout(&dsp, &ppChannels) : 0;
		if (samples > 0) {
			const int maxSamples = (int) (PCM_SAMPLES / 2);
			samples = (samples < maxSamples) ? samples : maxSamples;
			const int channels = (info.channels > 1) ? 2 : 1;
			const int right = ((info.channels == 3) || (info.channels > 4)) ? 2 : 1;
			for (int channel = 0; channel < channels; channel++) {
				const ogg_int32_t *pSource = ppChannels[(channel == 0) ? 0 : right];
				for (int i = 0; i < samples; i++) {
					const int32_t value = pSource[i] >> 9;
					pPcm[i * channels + channel] = (int16_t) ((value > 32767) ? 32767 : (value < -32768) ? -32768 : value);
				}
			}
			(void) vorbis_synthesis_read(&dsp, samples);
			pFrame->samples = (uint16_t) samples;
			pFrame->channels = (uint8_t) channels;
			pFrame->sampleRate = (uint32_t) info.rate;
			return;
		}
		ogg_packet packet;
		if (!nextPacket(&packet)) {
			return;
		}
		if (isVorbisReady && (vorbis_synthesis(&block, &packet) == 0)) {	//nagłówki odrzuca samo: to nie pakiety dźwięku
			(void) vorbis_synthesis_blockin(&dsp, &block);
		}
	}
}

#endif /* __has_include */
