/*
 * device_audioFilesPlayer_speex.cpp
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Dekoder Speex odtwarzacza plików audio (.spx - nagrania mowy). Biblioteka
 * libspeex, licencja BSD - patrz device_audioFilesPlayer_speexLibrary.c.
 */

#include <SileliS_code/device_audioFilesPlayer_speex.h>

#ifdef AUDIO_CODEC_SPEEX

#pragma GCC optimize ("O2")	//także w Debug (-O0)

#include <stdlib.h>
#include <string.h>

extern "C" {
#include "../../../Middlewares/Third_Party/speex/include/speex/speex_callbacks.h"
}

static uint32_t readLe32(const uint8_t *p) {
	return (uint32_t) p[0] | ((uint32_t) p[1] << 8) | ((uint32_t) p[2] << 16) | ((uint32_t) p[3] << 24);
}

audioFilesPlayerDecoderSpeex::audioFilesPlayerDecoderSpeex(void) :
		audioFilesPlayerDecoderOggContainer(HEADER_COUNT), pSpeex(nullptr), bits { }, stereo(SPEEX_STEREO_STATE_INIT), sampleRate(0), channels(0), framesPerPacket(0), framesLeft(0),
		frameSamples(0) {
	void *pProbe = malloc(NEEDED_MEMORY);
	free(pProbe);
	if (pProbe != nullptr) {
		speex_bits_init(&bits);
		(void) openFile();
	}
}

audioFilesPlayerDecoderSpeex::~audioFilesPlayerDecoderSpeex(void) {
	if (pSpeex != nullptr) {
		speex_decoder_destroy(pSpeex);
	}
	speex_bits_destroy(&bits);
}

bool audioFilesPlayerDecoderSpeex::isIdPacket(const uint8_t *pId, size_t idSize) const {
	return (idSize >= 80) && (memcmp(pId, "Speex   ", 8) == 0);
}

/********************************************************************
 * @brief  Uruchamia bibliotekę według nagłówka (SpeexHeader)
 *
 * @return [bool] false - nieznany rodzaj pliku
 *******************************************************************/
bool audioFilesPlayerDecoderSpeex::startCodec(uint8_t *pId, size_t idSize, uint8_t *pSetup, size_t setupSize) {
	(void) idSize;
	(void) pSetup;
	(void) setupSize;
	const uint32_t fileRate = readLe32(&pId[36]);
	const uint32_t mode = readLe32(&pId[40]);	//0 = 8 kHz, 1 = 16 kHz, 2 = 32 kHz
	const uint32_t bitstreamVersion = readLe32(&pId[44]);
	const uint32_t fileChannels = readLe32(&pId[48]);
	const uint32_t fileFrames = readLe32(&pId[64]);
	if ((mode >= SPEEX_NB_MODES) || (bitstreamVersion != 4) || (fileChannels < 1) || (fileChannels > 2) || (fileRate < MIN_SAMPLE_RATE) || (fileRate > MAX_SAMPLE_RATE)
			|| (fileFrames > MAX_FRAMES_PER_PACKET)) {
		return false;
	}
	void *pNew = speex_decoder_init(speex_lib_get_mode((int) mode));
	if (pNew == nullptr) {
		return false;
	}
	if (pSpeex != nullptr) {
		speex_decoder_destroy(pSpeex);
	}
	pSpeex = pNew;
	sampleRate = fileRate;
	channels = (uint8_t) fileChannels;
	framesPerPacket = (fileFrames == 0) ? 1 : fileFrames;
	framesLeft = 0;
	spx_int32_t rate = (spx_int32_t) sampleRate;
	(void) speex_decoder_ctl(pSpeex, SPEEX_SET_SAMPLING_RATE, &rate);
	(void) speex_decoder_ctl(pSpeex, SPEEX_GET_FRAME_SIZE, &frameSamples);
	stereo = SPEEX_STEREO_STATE_INIT;
	SpeexCallback callback = { };
	callback.callback_id = SPEEX_INBAND_STEREO;
	callback.func = speex_std_stereo_request_handler;
	callback.data = &stereo;
	(void) speex_decoder_ctl(pSpeex, SPEEX_SET_HANDLER, &callback);
	return true;
}

void audioFilesPlayerDecoderSpeex::restartStream(void) {
	audioFilesPlayerDecoderOggContainer::restartStream();
	framesLeft = 0;
	if (pSpeex != nullptr) {
		(void) speex_decoder_ctl(pSpeex, SPEEX_RESET_STATE, nullptr);
	}
}

/********************************************************************
 * @brief  Dekoduje jedną ramkę (20 ms): z bieżącego pakietu albo następnego
 *******************************************************************/
void audioFilesPlayerDecoderSpeex::decodeStream(int16_t *pPcm, frame_t *pFrame) {
	while (true) {
		if (framesLeft > 0) {
			framesLeft--;
			if ((speex_decode_int(pSpeex, &bits, pPcm) != 0) || (speex_bits_remaining(&bits) < 0)) {	//koniec albo uszkodzony pakiet - grać od następnego
				framesLeft = 0;
				continue;
			}
			if (channels == 2) {
				speex_decode_stereo_int(pPcm, frameSamples, &stereo);
			}
			pFrame->samples = (uint16_t) frameSamples;
			pFrame->channels = channels;
			pFrame->sampleRate = sampleRate;
			return;
		}
		ogg_packet packet;
		if (!nextPacket(&packet)) {
			return;
		}
		if ((packet.bytes <= 0) || (packet.packetno < (ogg_int64_t) HEADER_COUNT && packet.granulepos == 0) || ((packet.bytes >= 8) && (memcmp(packet.packet, "Speex   ", 8) == 0))) {	//nagłówki, nie dźwięk
			continue;
		}
		speex_bits_read_from(&bits, (const char*) packet.packet, (int) packet.bytes);
		framesLeft = framesPerPacket;
	}
}

#endif /* AUDIO_CODEC_SPEEX */
