/*
 * device_audioFilesPlayer_aac.cpp
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Dekoder AAC odtwarzacza plików audio: część wspólna (audioFilesPlayerAacCore,
 * także dla M4A) i pliki .aac (ADTS). Biblioteka PacketVideo - patrz
 * device_audioFilesPlayer_aacLibrary.cpp.
 *
 * GRA: AAC LC, HE-AAC (SBR), HE-AAC v2 (PS), mono i stereo. Dźwięk wychodzi
 * zawsze jako stereo (mono = to samo w obu kanałach), bo przy HE-AAC v2 dopiero
 * pierwsza ramka mówi, że z mono robi się stereo.
 * NIE GRA: więcej niż 2 kanały, AAC Main / SSR, kilka bloków w ramce ADTS.
 */

#include <SileliS_code/device_audioFilesPlayer_codecs/aac/device_audioFilesPlayer_aac.h>

#if __has_include("../../../../../Middlewares/Third_Party/pvaac/pvmp4audiodecoder_api.h")	//brak biblioteki na dysku = plik pusty

#include <assert.h>
#include <stdlib.h>
#include <string.h>

audioFilesPlayerAacCore::audioFilesPlayerAacCore(void) :
		external { }, pMemory(nullptr), config { }, configSize(0) {
}

audioFilesPlayerAacCore::~audioFilesPlayerAacCore(void) {
	free(pMemory);
}

/********************************************************************
 * @brief  Ustawia dekoder według AudioSpecificConfig (nagłówek AAC z pliku
 * 			M4A albo złożony z nagłówka ADTS)
 *
 * @return [bool] false - nieobsługiwany rodzaj AAC albo brak pamięci
 *******************************************************************/
bool audioFilesPlayerAacCore::configure(const uint8_t *pNewConfig, size_t newConfigSize) {
	assert(pNewConfig);
	configSize = 0;
	if ((newConfigSize == 0) || (newConfigSize > MAX_CONFIG_SIZE)) {
		return false;
	}
	if (pMemory == nullptr) {
		pMemory = malloc(PVMP4AudioDecoderGetMemRequirements());
		if (pMemory == nullptr) {
			return false;
		}
	}
	memmove(config, pNewConfig, newConfigSize);
	configSize = newConfigSize;
	return restart();
}

/********************************************************************
 * @brief  Uruchamia dekoder od nowa z tą samą konfiguracją
 *******************************************************************/
bool audioFilesPlayerAacCore::restart(void) {
	if (configSize == 0) {
		return false;
	}
	memset(&external, 0, sizeof(external));
	external.outputFormat = OUTPUTFORMAT_16PCM_INTERLEAVED;
	external.desiredChannels = 2;
	external.aacPlusEnabled = true;
	(void) PVMP4AudioDecoderInitLibrary(&external, pMemory);
	external.pInputBuffer = config;
	external.inputBufferCurrentLength = (Int) configSize;
	if (PVMP4AudioDecoderConfig(&external, pMemory) != MP4AUDEC_SUCCESS) {
		configSize = 0;
		return false;
	}
	return true;
}

/********************************************************************
 * @brief  Dekoduje jedną ramkę (bez nagłówka ADTS)
 *
 * @return [bool] false - ramka uszkodzona; samples = 0
 *******************************************************************/
bool audioFilesPlayerAacCore::decode(const uint8_t *pData, size_t size, int16_t *pPcm, audioFilesPlayerDecoderSwitch::frame_t *pFrame) {
	if ((configSize == 0) || (size == 0)) {
		return false;
	}
	external.pInputBuffer = const_cast<uint8_t*>(pData);	//biblioteka tylko czyta
	external.inputBufferCurrentLength = (Int) size;
	external.inputBufferUsedLength = 0;
	external.remainderBits = 0;
	external.pOutputBuffer = pPcm;
	external.pOutputBuffer_plus = &pPcm[PCM_SAMPLES / 2];
	if (PVMP4AudioDecodeFrame(&external, pMemory) != MP4AUDEC_SUCCESS) {
		return false;
	}
	pFrame->samples = (uint16_t) (external.frameLength * external.aacPlusUpsamplingFactor);
	pFrame->channels = 2;
	pFrame->sampleRate = (uint32_t) external.samplingRate;
	return true;
}

void audioFilesPlayerDecoderAac::reset(void) {
	(void) core.restart();
}

/********************************************************************
 * @brief  Sprawdza nagłówek ADTS
 *
 * @param  [pData] [const uint8_t*] co najmniej HEADER_SIZE bajtów
 *
 * @return [size_t] długość ramki z nagłówkiem [B]; 0 - to nie nagłówek
 *******************************************************************/
size_t audioFilesPlayerDecoderAac::getFrameSize(const uint8_t *pData) {
	if ((pData[0] != 0xFF) || ((pData[1] & 0xF6) != 0xF0) || (((pData[2] >> 2) & 0x0F) > 12)) {
		return 0;
	}
	const size_t size = ((size_t) (pData[3] & 0x03) << 11) | ((size_t) pData[4] << 3) | (pData[5] >> 5);
	return (size > HEADER_SIZE + 2) ? size : 0;
}

/********************************************************************
 * @brief  Znajduje i dekoduje jedną ramkę ADTS
 *
 * Za ramką musi stać następny nagłówek tego samego rodzaju - sam znacznik
 * (12 bitów) trafia się też w środku danych.
 *
 * @param  jak audioFilesPlayerDecoderSwitch::decodeFrame()
 *******************************************************************/
void audioFilesPlayerDecoderAac::decodeFrame(const uint8_t *pData, size_t size, int16_t *pPcm, frame_t *pFrame) {
	assert(pData);
	assert(pPcm);
	assert(pFrame);
	for (size_t i = 0; i + HEADER_SIZE <= size; i++) {
		const uint8_t *pHeader = &pData[i];
		const size_t frameSize = getFrameSize(pHeader);
		if ((frameSize == 0) || (i + frameSize > size)) {
			continue;
		}
		const uint8_t *pNext = &pHeader[frameSize];
		if ((i + frameSize + HEADER_SIZE <= size) && ((getFrameSize(pNext) == 0) || (pNext[1] != pHeader[1]) || (((pNext[2] ^ pHeader[2]) & 0xFD) != 0))) {
			continue;
		}
		if (i > 0) {
			pFrame->bytesUsed = i;	//najpierw pominąć śmieci: ramka na początku ma pewny zapas danych
			return;
		}
		pFrame->bytesUsed = frameSize;
		//AudioSpecificConfig: 5 bitów rodzaj, 4 częstotliwość, 4 kanały
		const uint8_t objectType = (uint8_t) ((pHeader[2] >> 6) + 1);
		const uint8_t rateIndex = (pHeader[2] >> 2) & 0x0F;
		const uint8_t channels = (uint8_t) (((pHeader[2] & 0x01) << 2) | (pHeader[3] >> 6));
		const uint8_t newConfig[2] = { (uint8_t) ((objectType << 3) | (rateIndex >> 1)), (uint8_t) ((rateIndex << 7) | (channels << 3)) };
		if ((memcmp(newConfig, config, sizeof(config)) != 0)) {	//pierwsza ramka albo zmiana w środku pliku
			memcpy(config, newConfig, sizeof(config));
			if ((channels == 0) || (channels > 2) || !core.configure(config, sizeof(config))) {
				(void) core.configure(config, 0);	//nieobsługiwane: bez dźwięku aż do zmiany
			}
		}
		const size_t headerSize = ((pHeader[1] & 0x01) != 0) ? HEADER_SIZE : (HEADER_SIZE + 2);	//+2 = suma kontrolna
		if (core.decode(&pHeader[headerSize], frameSize - headerSize, pPcm, pFrame) && (pFrame->samples > 0)) {
			pFrame->bitrate = (uint16_t) ((uint64_t) frameSize * 8 * pFrame->sampleRate / pFrame->samples / 1000);
		}
		return;
	}
	pFrame->bytesUsed = (size >= MIN_INPUT_SIZE) ? (size - HEADER_SIZE + 1) : size;	//nic tu nie ma; początek nagłówka może być na samym końcu
}

#endif /* __has_include */
