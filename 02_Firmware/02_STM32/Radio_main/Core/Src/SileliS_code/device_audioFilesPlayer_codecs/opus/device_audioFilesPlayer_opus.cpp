/*
 * device_audioFilesPlayer_opus.cpp
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Dekoder Opus odtwarzacza plików audio (pliki .opus i .ogg). Biblioteka
 * libopus, licencja BSD - patrz device_audioFilesPlayer_opusLibrary.c.
 * Strony, pakiety i nagłówki: device_audioFilesPlayer_oggContainer.cpp.
 *
 * Opus gra zawsze z częstotliwością 48 kHz, niezależnie od nagrania.
 * Więcej niż 2 kanały: pierwszy strumień w pakiecie to zawsze lewy i prawy
 * przód - gra tylko on.
 */

#include <SileliS_code/device_audioFilesPlayer_codecs/opus/device_audioFilesPlayer_opus.h>

#if __has_include("../../../../../Middlewares/Third_Party/opus/include/opus.h") && __has_include("../../../../../Middlewares/Third_Party/libogg/include/ogg/ogg.h")	//brak biblioteki na dysku = plik pusty

#pragma GCC optimize ("O2")	//także w Debug (-O0): bez optymalizacji dekodowanie może nie nadążyć za graniem

#include <stdlib.h>
#include <string.h>

extern "C" void opusLibrarySetScratch(char *pScratch);
extern "C" size_t opusLibraryGetScratchSize(void);
extern "C" int opusLibraryDecode(OpusDecoder *pOpus, const uint8_t *pData, int32_t size, int16_t *pPcm, int maxSamples, int isMultistream);

audioFilesPlayerDecoderOpus::audioFilesPlayerDecoderOpus(void) :
		audioFilesPlayerDecoderOggContainer(HEADER_COUNT), pOpus(nullptr), pScratch(nullptr), pPacketPcm(nullptr), packetSamples(0), packetUsed(0), isMultistream(false),
		startSkip(0) {
	pScratch = (char*) malloc(opusLibraryGetScratchSize());
	pPacketPcm = (int16_t*) malloc(MAX_PACKET_SAMPLES * 2 * sizeof(int16_t));
	if ((pScratch != nullptr) && (pPacketPcm != nullptr)) {
		opusLibrarySetScratch(pScratch);
		openFile();
	}
}

audioFilesPlayerDecoderOpus::~audioFilesPlayerDecoderOpus(void) {
	if (pOpus != nullptr) {
		opus_decoder_destroy(pOpus);
	}
	opusLibrarySetScratch(nullptr);
	free(pPacketPcm);
	free(pScratch);
}

bool audioFilesPlayerDecoderOpus::isIdPacket(const uint8_t *pId, size_t idSize) const {
	return (idSize >= 19) && (memcmp(pId, "OpusHead", 8) == 0);
}

/********************************************************************
 * @brief  Uruchamia bibliotekę według nagłówka OpusHead
 *
 * @return [bool] false - nieznany rodzaj pliku albo mało pamięci
 *******************************************************************/
bool audioFilesPlayerDecoderOpus::startCodec(uint8_t *pId, size_t idSize, uint8_t *pSetup, size_t setupSize) {
	(void) pSetup;
	(void) setupSize;
	const uint8_t fileChannels = pId[9];
	const uint8_t family = pId[18];	//0 = mono albo stereo, 1 = układ kanałów jak w Vorbis
	if ((pId[8] >= 16) || (fileChannels == 0) || (family > 1) || ((family == 0) && (fileChannels > 2)) || ((family == 1) && ((fileChannels > 8) || (idSize < 21u + fileChannels)))) {
		return false;
	}
	const uint8_t streams = (family == 1) ? pId[19] : 1;
	const uint8_t stereoStreams = (family == 1) ? pId[20] : (fileChannels - 1);
	if ((streams == 0) || (stereoStreams > streams)) {
		return false;
	}
	const int newChannels = (stereoStreams > 0) ? 2 : 1;	//strumienie stereo są pierwsze
	int error = OPUS_OK;
	OpusDecoder *pNew = opus_decoder_create(SAMPLE_RATE, newChannels, &error);
	if (pNew == nullptr) {
		return false;
	}
	(void) opus_decoder_ctl(pNew, OPUS_SET_GAIN((int16_t) (pId[16] | (pId[17] << 8))));	//głośność zapisana w pliku
	if (pOpus != nullptr) {
		opus_decoder_destroy(pOpus);
	}
	pOpus = pNew;
	channels = (uint8_t) newChannels;
	sampleRate = SAMPLE_RATE;
	isMultistream = streams > 1;
	startSkip = (uint32_t) (pId[10] | (pId[11] << 8));
	packetSamples = 0;
	packetUsed = 0;
	return true;
}

void audioFilesPlayerDecoderOpus::restartCodec(void) {
	packetSamples = 0;
	packetUsed = 0;
	if (pOpus != nullptr) {
		(void) opus_decoder_ctl(pOpus, OPUS_RESET_STATE);
	}
}

uint32_t audioFilesPlayerDecoderOpus::getPacketSamples(ogg_packet *pPacket, bool isFirst) {
	(void) isFirst;
	const int samples = (pPacket->bytes > 0) ? opus_packet_get_nb_samples(pPacket->packet, (opus_int32) pPacket->bytes, SAMPLE_RATE) : 0;
	return (samples > 0) ? (uint32_t) samples : 0;
}

void audioFilesPlayerDecoderOpus::usePacket(ogg_packet *pPacket) {
	packetUsed = 0;
	packetSamples = (pPacket->bytes > 0) ? opusLibraryDecode(pOpus, pPacket->packet, (int32_t) pPacket->bytes, pPacketPcm, MAX_PACKET_SAMPLES, isMultistream ? 1 : 0) : 0;
	if (packetSamples < 0) {	//uszkodzony pakiet - grać od następnego
		packetSamples = 0;
	}
}

size_t audioFilesPlayerDecoderOpus::takePcm(int16_t *pPcm, size_t maxSamples) {
	const size_t left = (size_t) (packetSamples - packetUsed);
	const size_t samples = (left < maxSamples) ? left : maxSamples;
	memcpy(pPcm, &pPacketPcm[packetUsed * channels], samples * channels * sizeof(int16_t));
	packetUsed += (int) samples;
	return samples;
}

#endif /* __has_include */
