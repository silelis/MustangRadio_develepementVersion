/*
 * device_audioFilesPlayer_wma.cpp
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank
 *
 * Dekoder WMA Standard (wersje 1 i 2, pliki .wma) odtwarzacza plików audio.
 * Dekoder z FFmpeg, licencja LGPL 2.1 - patrz
 * device_audioFilesPlayer_wmaLibrary.c. Plik ASF czyta nasza klasa
 * audioFilesPlayerAsfFile.
 *
 * NIE GRA (plik pomijany): WMA Pro, Lossless, Voice, plików z DRM.
 *
 * SKOKI: pakiet szuka po czasie zapisanym w pliku (dokładność ok. 1 ms, z rezerwuarem
 * bitów ok. 25 ms), a dekoder
 * zaczyna trochę wcześniej, bo pierwsza ramka po skoku jest niepełna.
 */

#include <SileliS_code/device_audioFilesPlayer_codecs/wma/device_audioFilesPlayer_wma.h>

#ifdef AUDIO_CODEC_WMA

#include <assert.h>
#include <string.h>

#pragma GCC optimize ("O2")	//także w Debug (-O0)

audioFilesPlayerDecoderWma::audioFilesPlayerDecoderWma(void) :
		asf(file), pWma(nullptr), nextSample(0), firstSample(0), isPositionKnown(false) {
	static constexpr uint16_t FORMAT_WMA_V1 = 0x160;
	static constexpr uint16_t FORMAT_WMA_V2 = 0x161;
	static constexpr uint32_t MAX_WMA_SAMPLE_RATE = 48000;	//tablice dekodera nie są sprawdzone dla większych
	static_assert(WMA_MAX_FRAME_SAMPLES * 2 <= PCM_SAMPLES, "WMA: cała ramka stereo musi się zmieścić w buforze PCM");
	if (!asf.open()) {
		return;
	}
	const audioFilesPlayerAsfFile::format_t &format = asf.getFormat();
	if (((format.formatTag != FORMAT_WMA_V1) && (format.formatTag != FORMAT_WMA_V2)) || (format.sampleRate < MIN_SAMPLE_RATE) || (format.sampleRate > MAX_WMA_SAMPLE_RATE)
			|| (format.channels < 1) || (format.channels > 2) || (format.byteRate > MAX_WMA_SAMPLE_RATE * 4)) {
		return;
	}
	wmaConfig_t config = { };
	config.version = (format.formatTag == FORMAT_WMA_V1) ? 1 : 2;
	config.sampleRate = (int) format.sampleRate;
	config.channels = format.channels;
	config.byteRate = (int) format.byteRate;
	config.blockAlign = format.blockAlign;
	config.extraData = format.extra;
	config.extraDataSize = format.extraSize;
	pWma = wmaOpen(&config);
	if (pWma == nullptr) {
		return;
	}
	sampleRate = format.sampleRate;
	channels = (uint8_t) format.channels;
	totalSamples = (uint64_t) asf.getDuration() * sampleRate / 1000;
}

audioFilesPlayerDecoderWma::~audioFilesPlayerDecoderWma(void) {
	wmaClose(pWma);
}

/********************************************************************
 * @brief  Dekoduje następną ramkę
 *
 * @return [size_t] próbek na kanał; 0 - koniec utworu
 *******************************************************************/
size_t audioFilesPlayerDecoderWma::decodeFrame(int16_t *pPcm) {
	while (true) {
		const int count = wmaDecodeFrame(pWma, pPcm);
		if (count > 0) {
			return (size_t) count;
		}
		//0 = koniec bloku, < 0 = uszkodzony: następny
		uint32_t time;
		const uint8_t *pBlock = asf.readBlock(time);
		if (pBlock == nullptr) {
			return (size_t) wmaDecodeTail(pWma, pPcm);
		}
		if (!isPositionKnown && (time != audioFilesPlayerAsfFile::NO_TIME)) {
			isPositionKnown = true;
			nextSample = (int64_t) (((uint64_t) time * sampleRate + 500) / 1000);
			if ((time == 0) || !wmaUsesBitReservoir(pWma)) {
				nextSample -= 2 * wmaGetFrameSamples(pWma);	//opóźnienie dekodera
			}	//inaczej czas dotyczy ramki z poprzedniego bloku, a gra dopiero druga po niej (zmierzone: skoki zgodne z ffmpeg)
		}
		(void) wmaSetBlock(pWma, pBlock);
	}
}

bool audioFilesPlayerDecoderWma::seekTo(uint64_t sample) {
	static constexpr uint32_t PREROLL_FRAMES = 4;	//ramek przed wskazanym miejscem
	const audioFilesPlayerAsfFile::format_t &format = asf.getFormat();
	const uint32_t time = (uint32_t) (sample * 1000 / sampleRate);
	const uint32_t preroll = PREROLL_FRAMES * wmaGetFrameSamples(pWma) * 1000 / sampleRate + 2000 * format.blockAlign / format.byteRate;
	asf.seek((time > preroll) ? (time - preroll) : 0);
	wmaFlush(pWma);
	isPositionKnown = false;
	firstSample = (int64_t) sample;
	return true;
}

size_t audioFilesPlayerDecoderWma::decodePart(int16_t *pPcm, size_t maxSamples) {
	assert(maxSamples >= (size_t) wmaGetFrameSamples(pWma));
	(void) maxSamples;	//z NDEBUG nieużywane
	while (true) {
		const size_t count = decodeFrame(pPcm);
		if (count == 0) {
			return 0;
		}
		const int64_t start = nextSample;
		nextSample += count;
		if (nextSample <= firstSample) {
			continue;
		}
		if (start >= firstSample) {
			return count;
		}
		const size_t skipped = (size_t) (firstSample - start);
		memmove(pPcm, &pPcm[skipped * channels], (count - skipped) * channels * sizeof(int16_t));
		return count - skipped;
	}
}

#endif /* AUDIO_CODEC_WMA */
