/*
 * device_audioFilesPlayer_ape.cpp
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Dekoder APE (Monkey's Audio) odtwarzacza plików audio (.ape). Licencja BSD -
 * patrz device_audioFilesPlayer_apeLibrary.c.
 *
 * SKOKI: dekodować można tylko od początku ramki, a ramka APE jest długa (przy
 * 44,1 kHz od 1,7 s do 27 s). Po skoku dekoder liczy więc po cichu wszystko od
 * początku ramki do wskazanego miejsca - w tym czasie jest cisza. Żeby cofanie
 * było szybsze, co 0,1-0,3 s (zależnie od poziomu kompresji)
 * zapamiętuje swój stan i wraca do najbliższego zapisu.
 */

#include <SileliS_code/device_audioFilesPlayer_codecs/ape/device_audioFilesPlayer_ape.h>

#ifdef AUDIO_CODEC_APE

#include <stdlib.h>
#include <string.h>

#pragma GCC optimize ("O2")	//także w Debug (-O0)

audioFilesPlayerDecoderApe::audioFilesPlayerDecoderApe(void) :
		pApe(nullptr), info { }, frame(0), nextSample(0), isFrameStarted(false), pHistory(nullptr), stateSize(0), historyCount(0), historyStep(0), historySample { } {
	if (!file.isOpen()) {
		return;
	}
	pApe = apeOpen(readCallback, this, file.getSize() - file.getAudioStart(), &info);
	if ((pApe == nullptr) || (info.sampleRate < MIN_SAMPLE_RATE) || (info.sampleRate > MAX_SAMPLE_RATE)) {
		return;
	}
	sampleRate = info.sampleRate;
	channels = (uint8_t) info.channels;
	totalSamples = info.totalBlocks;
	stateSize = apeGetStateSize(pApe);
	historyCount = ((MAX_HISTORY_SIZE / stateSize) < MAX_HISTORY_COUNT) ? (uint32_t) (MAX_HISTORY_SIZE / stateSize) : MAX_HISTORY_COUNT;
	historyStep = (historyCount > 0) ? (sampleRate * HISTORY_TIME_S / historyCount) : sampleRate;
	pHistory = (historyCount > 0) ? (uint8_t*) malloc(historyCount * stateSize) : nullptr;
}

audioFilesPlayerDecoderApe::~audioFilesPlayerDecoderApe(void) {
	free(pHistory);
	apeClose(pApe);
}

size_t audioFilesPlayerDecoderApe::readCallback(void *pContext, uint64_t offset, void *pBuffer, size_t size) {
	audioFilesPlayerDecoderApe *pThis = static_cast<audioFilesPlayerDecoderApe*>(pContext);
	return pThis->file.read(pThis->file.getAudioStart() + offset, pBuffer, size);
}

/********************************************************************
 * @brief  Ustawia dekoder na początek ramki; uszkodzone ramki pomija
 *
 * @return [bool] false - nie ma już żadnej dobrej ramki
 *******************************************************************/
bool audioFilesPlayerDecoderApe::startFrame(uint32_t newFrame) {
	for (frame = newFrame; frame < info.totalFrames; frame++) {
		if (apeStartFrame(pApe, frame) == 0) {
			nextSample = (uint64_t) frame * info.blocksPerFrame;
			isFrameStarted = true;
			return true;
		}
	}
	isFrameStarted = false;
	return false;
}

/********************************************************************
 * @brief  Zapamiętuje stan dekodera, jeśli dla tego czasu utworu nie ma jeszcze zapisu
 *
 * Miejsce zapisu zależy tylko od czasu utworu, więc powtórne granie tego samego
 * kawałka nie kasuje starszych zapisów.
 *******************************************************************/
void audioFilesPlayerDecoderApe::saveState(void) {
	const uint64_t step = nextSample / historyStep;
	const uint32_t index = (pHistory != nullptr) ? (uint32_t) (step % historyCount) : 0;
	if ((pHistory == nullptr) || ((historySample[index] != 0) && (historySample[index] / historyStep == step)) || (nextSample % info.blocksPerFrame == 0)) {
		return;	//już jest; koniec ramki: następna i tak zaczyna się od nowa
	}
	apeSaveState(pApe, &pHistory[index * stateSize]);
	historySample[index] = nextSample;
}

/********************************************************************
 * @brief  Wraca do najbliższego zapisu przed podaną próbką, w tej samej ramce
 *
 * @return [bool] false - nie ma takiego
 *******************************************************************/
bool audioFilesPlayerDecoderApe::loadState(uint64_t sample) {
	const uint64_t frameStart = sample - sample % info.blocksPerFrame;
	if (pHistory == nullptr) {
		return false;
	}
	uint32_t best = historyCount;
	for (uint32_t i = 0; i < historyCount; i++) {
		if ((historySample[i] > frameStart) && (historySample[i] <= sample) && ((best == historyCount) || (historySample[i] > historySample[best]))) {
			best = i;
		}
	}
	if (best == historyCount) {
		return false;
	}
	apeLoadState(pApe, &pHistory[best * stateSize]);
	nextSample = historySample[best];
	frame = (uint32_t) (nextSample / info.blocksPerFrame);
	isFrameStarted = true;
	return true;
}

bool audioFilesPlayerDecoderApe::seekTo(uint64_t sample) {
	const uint32_t newFrame = (uint32_t) (sample / info.blocksPerFrame);
	if (!isFrameStarted || (newFrame != frame) || (sample < nextSample)) {
		if (!loadState(sample) && !startFrame(newFrame)) {
			return false;
		}
	}
	int16_t skipped[256];	//próbki przed wskazanym miejscem są niepotrzebne
	while (nextSample < sample) {
		const uint64_t left = sample - nextSample;
		const int maxCount = (int) ((sizeof(skipped) / sizeof(skipped[0])) / channels);
		const int count = apeDecode(pApe, skipped, (left < (uint64_t) maxCount) ? (int) left : maxCount);
		if (count <= 0) {
			return startFrame(frame + 1);	//uszkodzona ramka: gra od następnej
		}
		nextSample += (uint32_t) count;
		saveState();
	}
	return true;
}

size_t audioFilesPlayerDecoderApe::decodePart(int16_t *pPcm, size_t maxSamples) {
	while (isFrameStarted) {
		const int count = apeDecode(pApe, pPcm, (int) maxSamples);
		if (count > 0) {
			nextSample += (uint32_t) count;
			saveState();
			return (size_t) count;
		}
		startFrame(frame + 1);	//koniec ramki albo uszkodzone dane
	}
	return 0;
}

#endif /* AUDIO_CODEC_APE */
