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
 * początku ramki do wskazanego miejsca - w tym czasie jest cisza.
 */

#include <SileliS_code/device_audioFilesPlayer_codecs/ape/device_audioFilesPlayer_ape.h>

#ifdef AUDIO_CODEC_APE

#pragma GCC optimize ("O2")	//także w Debug (-O0)

audioFilesPlayerDecoderApe::audioFilesPlayerDecoderApe(void) :
		pApe(nullptr), info { }, frame(0), nextSample(0), isFrameStarted(false) {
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
}

audioFilesPlayerDecoderApe::~audioFilesPlayerDecoderApe(void) {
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

bool audioFilesPlayerDecoderApe::seekTo(uint64_t sample) {
	const uint32_t newFrame = (uint32_t) (sample / info.blocksPerFrame);
	if (!isFrameStarted || (newFrame != frame) || (sample < nextSample)) {
		if (!startFrame(newFrame)) {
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
	}
	return true;
}

size_t audioFilesPlayerDecoderApe::decodePart(int16_t *pPcm, size_t maxSamples) {
	while (isFrameStarted) {
		const int count = apeDecode(pApe, pPcm, (int) maxSamples);
		if (count > 0) {
			nextSample += (uint32_t) count;
			return (size_t) count;
		}
		startFrame(frame + 1);	//koniec ramki albo uszkodzone dane
	}
	return 0;
}

#endif /* AUDIO_CODEC_APE */
