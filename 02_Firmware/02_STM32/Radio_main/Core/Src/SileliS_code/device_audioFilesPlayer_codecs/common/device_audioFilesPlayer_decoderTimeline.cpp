/*
 * device_audioFilesPlayer_decoderTimeline.cpp
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Wspólna część dekoderów, których biblioteka sama czyta plik.
 *
 * Dane z odtwarzacza są tu niepotrzebne. Dekoder oddaje je tylko
 * proporcjonalnie do czasu utworu, bo odtwarzacz liczy z nich skoki (FF / FR)
 * i poznaje po nich koniec pliku.
 */

#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderTimeline.h>
#include <assert.h>

audioFilesPlayerDecoderTimeline::audioFilesPlayerDecoderTimeline(void) :
		totalSamples(0), sampleRate(0), channels(0), pcmSamples(PCM_SAMPLES), playedSamples(0), startSamples(0), acknowledgedBytes(0), isStarted(false) {
}

/********************************************************************
 * @brief  Dobiera wielkość kawałka dźwięku do wielkości pliku
 *
 * Każde decodeFrame() musi oddać odtwarzaczowi choć 1 bajt pliku. Plik SID
 * ma czasem 1 KB, a gra 3 minuty - przy małych kawałkach skończyłby się za
 * wcześnie. Kawałek nie jest większy niż trzeba: liczony dłużej niż trwa
 * dźwięk w buforze I2S (93 ms) dałby przerwę. Zapas 1/16 pliku: skoki i koniec.
 *******************************************************************/
void audioFilesPlayerDecoderTimeline::setPcmSize(void) {
	const uint64_t fileBytes = file.getSize() - file.getAudioStart();
	const uint64_t needed = (fileBytes >= 16) ? (totalSamples / (fileBytes * 15 / 16) + 1) * 2 : MAX_PCM_SAMPLES;
	if (needed > pcmSamples) {
		pcmSamples = (needed < MAX_PCM_SAMPLES) ? (size_t) needed : MAX_PCM_SAMPLES;
	}
}

/********************************************************************
 * @brief  Dekoduje następny kawałek dźwięku
 *
 * @param  jak audioFilesPlayerDecoderSwitch::decodeFrame()
 *******************************************************************/
void audioFilesPlayerDecoderTimeline::decodeFrame(const uint8_t *pData, size_t size, int16_t *pPcm, frame_t *pFrame) {
	assert(pData);
	assert(pPcm);
	assert(pFrame);
	const size_t maxSamples = pcmSamples / 2;
	if (!isStarted) {
		isStarted = true;
		startSamples = audioFilesPlayerDecoderFile::getPlayedSamples();
		playedSamples = startSamples;
		acknowledgedBytes = 0;
		if ((startSamples >= totalSamples) || !seekTo(startSamples)) {
			playedSamples = totalSamples;
		}
	}
	const size_t samples = (playedSamples < totalSamples) ? decodePart(pPcm, maxSamples) : 0;
	if (samples == 0) {	//koniec utworu
		playedSamples = totalSamples;
		pFrame->bytesUsed = size;
		return;
	}
	playedSamples += samples;
	pFrame->samples = (uint16_t) samples;
	pFrame->channels = channels;
	pFrame->sampleRate = sampleRate;
	const uint64_t fileBytes = file.getSize() - file.getAudioStart();
	pFrame->bitrate = (uint16_t) (fileBytes * 8 * sampleRate / totalSamples / 1000);
	const uint64_t target = fileBytes * (playedSamples - startSamples) / totalSamples;
	const uint64_t debt = (target > acknowledgedBytes) ? (target - acknowledgedBytes) : 0;
	//ostatni bajt pliku = koniec grania, więc na każde następne wywołanie musi zostać choć jeden
	const uint64_t callsLeft = ((playedSamples < totalSamples) ? (totalSamples - playedSamples) : 0) / maxSamples + 2;
	const size_t reserve = (callsLeft < getMinInputSize() / 2) ? (size_t) callsLeft : (getMinInputSize() / 2);
	const size_t limit = (size > reserve) ? (size - reserve) : ((size > 0) ? 1 : 0);
	pFrame->bytesUsed = (debt > limit) ? limit : ((debt > 0) ? (size_t) debt : ((size > 0) ? 1 : 0));
	acknowledgedBytes += pFrame->bytesUsed;
}
