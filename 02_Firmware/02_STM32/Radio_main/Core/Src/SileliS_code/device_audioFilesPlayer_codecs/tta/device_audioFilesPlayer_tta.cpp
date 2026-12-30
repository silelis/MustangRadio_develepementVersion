/*
 * device_audioFilesPlayer_tta.cpp
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Dekoder TTA (True Audio) odtwarzacza plików audio (.tta). Licencja BSD -
 * patrz device_audioFilesPlayer_ttaLibrary.c.
 *
 * Biblioteka ma jeden zestaw zmiennych statycznych, więc naraz może istnieć
 * tylko jeden dekoder TTA (i tak gra jeden plik).
 */

#include <SileliS_code/device_audioFilesPlayer_codecs/tta/device_audioFilesPlayer_tta.h>

#ifdef AUDIO_CODEC_TTA

#pragma GCC optimize ("O2")	//także w Debug (-O0)

#include <new>

#define ICODE_ATTR		//makro Rockboxa używane w ttalib.h
extern "C" {
#include "../../../../../Middlewares/Third_Party/libtta/ttalib.h"

size_t tta_read(void *ptr, size_t size);
void tta_seek(unsigned int offset);
unsigned int tta_file_size(void);
}

static audioFilesPlayerDecoderTta *pActiveDecoder = nullptr;	//biblioteka woła zwykłe funkcje C bez wskaźnika na obiekt
static tta_info ttaFileInfo;

size_t tta_read(void *ptr, size_t size) {
	return (pActiveDecoder != nullptr) ? pActiveDecoder->readBytes(ptr, size) : 0;
}

void tta_seek(unsigned int offset) {
	if (pActiveDecoder != nullptr) {
		pActiveDecoder->setPosition(offset);
	}
}

unsigned int tta_file_size(void) {
	return (pActiveDecoder != nullptr) ? pActiveDecoder->getLength() : 0;
}

audioFilesPlayerDecoderTta::audioFilesPlayerDecoderTta(void) :
		pPart(nullptr), partSamples(0), partUsed(0), frameSamples(0), nextSample(0), position(0) {
	static_assert(PART_SAMPLES == PCM_BUFFER_LENGTH);
	static_assert(OUTPUT_SHIFT == TTA_OUTPUT_DEPTH - 16);
	if (!file.isOpen()) {
		return;
	}
	pPart = new (std::nothrow) int32_t[PART_SAMPLES * MAX_NCH];
	pActiveDecoder = this;
	if ((pPart == nullptr) || (set_tta_info(&ttaFileInfo) != 0) || (player_init(&ttaFileInfo) != 0)) {
		return;
	}
	sampleRate = ttaFileInfo.SAMPLERATE;
	channels = (uint8_t) ttaFileInfo.NCH;
	frameSamples = ttaFileInfo.FRAMELEN;
	totalSamples = ttaFileInfo.DATALENGTH;
}

audioFilesPlayerDecoderTta::~audioFilesPlayerDecoderTta(void) {
	if (pActiveDecoder == this) {
		player_stop();
		pActiveDecoder = nullptr;
	}
	delete[] pPart;
}

size_t audioFilesPlayerDecoderTta::readBytes(void *pBuffer, size_t size) {
	const size_t count = file.read(file.getAudioStart() + position, pBuffer, size);
	position += (uint32_t) count;
	return count;
}

/********************************************************************
 * @brief  Dekoduje z biblioteki następny kawałek do pPart
 *
 * @return [bool] false - koniec utworu albo błąd
 *******************************************************************/
bool audioFilesPlayerDecoderTta::readPart(void) {
	const int count = get_samples(pPart);
	partUsed = 0;
	partSamples = (count > 0) ? (size_t) count : 0;
	return partSamples > 0;
}

bool audioFilesPlayerDecoderTta::seekTo(uint64_t sample) {
	if (sample == nextSample) {
		return true;
	}
	partSamples = 0;
	partUsed = 0;
	if (set_position((unsigned int) (sample / frameSamples), TTA_SEEK_TIME) < 0) {
		return false;	//tabela miejsc w pliku jest uszkodzona
	}
	uint32_t skip = (uint32_t) (sample % frameSamples);
	while (skip > 0) {
		if (!readPart()) {
			return false;
		}
		partUsed = (skip < partSamples) ? skip : partSamples;
		skip -= (uint32_t) partUsed;
	}
	nextSample = sample;
	return true;
}

size_t audioFilesPlayerDecoderTta::decodePart(int16_t *pPcm, size_t maxSamples) {
	size_t done = 0;
	while (done < maxSamples) {
		if ((partUsed >= partSamples) && !readPart()) {
			break;
		}
		const size_t left = partSamples - partUsed;
		const size_t count = ((maxSamples - done) < left) ? (maxSamples - done) : left;
		for (size_t i = 0; i < count * channels; i++) {
			const int32_t value = pPart[partUsed * channels + i] >> OUTPUT_SHIFT;
			pPcm[done * channels + i] = (int16_t) ((value > 32767) ? 32767 : ((value < -32768) ? -32768 : value));
		}
		partUsed += count;
		done += count;
	}
	nextSample += done;
	return done;
}

#endif /* AUDIO_CODEC_TTA */
