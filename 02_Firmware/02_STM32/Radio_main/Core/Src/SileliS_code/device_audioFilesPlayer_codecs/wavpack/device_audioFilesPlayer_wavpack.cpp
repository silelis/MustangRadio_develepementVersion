/*
 * device_audioFilesPlayer_wavpack.cpp
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Dekoder WavPack odtwarzacza plików audio (.wv). Biblioteka libwavpack,
 * licencja BSD - patrz device_audioFilesPlayer_wavpackLibrary.c.
 *
 * Więcej niż 2 kanały: grają dwa pierwsze. Pliki DSD i bardzo stare (przed
 * wersją 4) są pomijane - ta część biblioteki nie jest dołączona.
 */

#include <SileliS_code/device_audioFilesPlayer_codecs/wavpack/device_audioFilesPlayer_wavpack.h>

#ifdef AUDIO_CODEC_WAVPACK

#pragma GCC optimize ("O2")	//także w Debug (-O0)

#include <stdio.h>	//SEEK_SET, SEEK_CUR, SEEK_END
extern "C" {
#include "../../../../../Middlewares/Third_Party/wavpack/include/wavpack.h"
}

audioFilesPlayerDecoderWavpack::audioFilesPlayerDecoderWavpack(void) :
		pWavpack(nullptr), position(0), pushedByte(-1), isFloat(false), shift(0) {
	static WavpackStreamReader64 reader = { readBytes, nullptr, getPosition, setPosition, movePosition, pushBackByte, getLength, canSeek, nullptr, nullptr };
	char error[128];	//tyle wymaga biblioteka (80)
	if (!file.isOpen()) {
		return;
	}
	WavpackContext *pContext = WavpackOpenFileInputEx64(&reader, this, nullptr, error, OPEN_2CH_MAX | OPEN_NORMALIZE, 0);
	pWavpack = pContext;
	if (pContext == nullptr) {
		return;
	}
	sampleRate = WavpackGetSampleRate(pContext);
	channels = (uint8_t) WavpackGetReducedChannels(pContext);
	isFloat = (WavpackGetMode(pContext) & MODE_FLOAT) != 0;
	shift = WavpackGetBytesPerSample(pContext) * 8 - 16;
	const int64_t length = WavpackGetNumSamples64(pContext);
	if ((length > 0) && (sampleRate >= MIN_SAMPLE_RATE) && (sampleRate <= MAX_SAMPLE_RATE) && (channels >= 1) && (channels <= 2)) {
		totalSamples = (uint64_t) length;
	}
}

audioFilesPlayerDecoderWavpack::~audioFilesPlayerDecoderWavpack(void) {
	if (pWavpack != nullptr) {
		(void) WavpackCloseFile((WavpackContext*) pWavpack);
	}
}

int32_t audioFilesPlayerDecoderWavpack::readBytes(void *pId, void *pBuffer, int32_t size) {
	audioFilesPlayerDecoderWavpack *pThis = (audioFilesPlayerDecoderWavpack*) pId;
	uint8_t *pOut = (uint8_t*) pBuffer;
	int32_t done = 0;
	if ((size > 0) && (pThis->pushedByte >= 0)) {
		pOut[done++] = (uint8_t) pThis->pushedByte;
		pThis->pushedByte = -1;
		pThis->position++;
	}
	if (size > done) {
		const size_t count = pThis->file.read(pThis->file.getAudioStart() + pThis->position, &pOut[done], (size_t) (size - done));
		pThis->position += count;
		done += (int32_t) count;
	}
	return done;
}

int64_t audioFilesPlayerDecoderWavpack::getPosition(void *pId) {
	return (int64_t) ((const audioFilesPlayerDecoderWavpack*) pId)->position;
}

int64_t audioFilesPlayerDecoderWavpack::getLength(void *pId) {
	const audioFilesPlayerDecoderWavpack *pThis = (const audioFilesPlayerDecoderWavpack*) pId;
	return (int64_t) (pThis->file.getSize() - pThis->file.getAudioStart());
}

int audioFilesPlayerDecoderWavpack::setPosition(void *pId, int64_t position) {
	audioFilesPlayerDecoderWavpack *pThis = (audioFilesPlayerDecoderWavpack*) pId;
	if ((position < 0) || (position > getLength(pId))) {
		return -1;
	}
	pThis->pushedByte = -1;
	pThis->position = (uint64_t) position;
	return 0;
}

int audioFilesPlayerDecoderWavpack::movePosition(void *pId, int64_t delta, int mode) {
	const int64_t base = (mode == SEEK_SET) ? 0 : ((mode == SEEK_CUR) ? getPosition(pId) : getLength(pId));
	return setPosition(pId, base + delta);
}

int audioFilesPlayerDecoderWavpack::pushBackByte(void *pId, int value) {
	audioFilesPlayerDecoderWavpack *pThis = (audioFilesPlayerDecoderWavpack*) pId;
	if (pThis->position == 0) {
		return EOF;
	}
	pThis->pushedByte = value & 0xFF;
	pThis->position--;
	return value;
}

int audioFilesPlayerDecoderWavpack::canSeek(void *pId) {
	(void) pId;
	return 1;
}

bool audioFilesPlayerDecoderWavpack::seekTo(uint64_t sample) {
	return ((int64_t) sample == WavpackGetSampleIndex64((WavpackContext*) pWavpack)) || (WavpackSeekSample64((WavpackContext*) pWavpack, (int64_t) sample) != 0);
}

size_t audioFilesPlayerDecoderWavpack::decodePart(int16_t *pPcm, size_t maxSamples) {
	int32_t part[PART_SAMPLES * 2];
	size_t done = 0;
	while (done < maxSamples) {
		const size_t wanted = ((maxSamples - done) < PART_SAMPLES) ? (maxSamples - done) : PART_SAMPLES;
		const size_t count = WavpackUnpackSamples((WavpackContext*) pWavpack, part, (uint32_t) wanted);
		for (size_t i = 0; i < count * channels; i++) {
			int32_t value;
			if (isFloat) {
				float sample;
				static_assert(sizeof(sample) == sizeof(part[i]));
				__builtin_memcpy(&sample, &part[i], sizeof(sample));
				sample *= 32768.0f;
				value = (sample >= 32767.0f) ? 32767 : ((sample > -32768.0f) ? (int32_t) sample : -32768);	//także NaN -> -32768
			} else {
				value = (shift > 0) ? (part[i] >> shift) : (int32_t) ((uint32_t) part[i] << -shift);
				value = (value > 32767) ? 32767 : ((value < -32768) ? -32768 : value);
			}
			pPcm[done * channels + i] = (int16_t) value;
		}
		done += count;
		if (count < wanted) {
			break;
		}
	}
	return done;
}

#endif /* AUDIO_CODEC_WAVPACK */
