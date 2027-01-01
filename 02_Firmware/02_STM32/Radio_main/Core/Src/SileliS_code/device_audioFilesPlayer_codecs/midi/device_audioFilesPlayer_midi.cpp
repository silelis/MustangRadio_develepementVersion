/*
 * device_audioFilesPlayer_midi.cpp
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Syntezator plików MIDI odtwarzacza plików audio. Biblioteka Sonivox EAS,
 * licencja Apache 2.0 - patrz device_audioFilesPlayer_midiLibrary.c.
 *
 * Plik MIDI to nuty, nie dźwięk: biblioteka gra je wbudowanymi brzmieniami.
 * Czyta plik sama (audioFilesPlayerDecoderFile), a odtwarzaczowi oddaje bajty
 * proporcjonalnie do czasu utworu - z nich liczy on skoki (FF / FR).
 * Pliki mają po kilka KB na kilka minut, dlatego porcja dźwięku na jedno
 * wywołanie jest tym większa, im mniej bajtów przypada na sekundę.
 */

#include <SileliS_code/device_audioFilesPlayer_codecs/midi/device_audioFilesPlayer_midi.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderMemory.h>	//decoderMemoryFreeAll()

#ifdef AUDIO_CODEC_MIDI

#pragma GCC optimize ("O2")	//także w Debug (-O0)

#include <assert.h>
#include <string.h>

extern "C" {
#include "../../../../../Middlewares/Third_Party/sonivox/arm-wt-22k/host_src/eas.h"
}

audioFilesPlayerDecoderMidi::audioFilesPlayerDecoderMidi(void) :
		cache { }, cachePosition(0), cacheFill(0), midiStart(0), midiSize(0), pSynth(nullptr), pStream(nullptr), sampleRate(0), blockSamples(0), pcmSamples(MIN_PCM_SAMPLES), totalSamples(0), playedSamples(0),
		startSamples(0), acknowledgedBytes(0), isStarted(false) {
	if (file.isOpen() && !openFile()) {
		totalSamples = 0;
	}
}

audioFilesPlayerDecoderMidi::~audioFilesPlayerDecoderMidi(void) {
	if (pStream != nullptr) {
		(void) EAS_CloseFile((EAS_DATA_HANDLE) pSynth, (EAS_HANDLE) pStream);
	}
	if (pSynth != nullptr) {
		(void) EAS_Shutdown((EAS_DATA_HANDLE) pSynth);
	}
	decoderMemoryFreeAll();	//A2: to, czego biblioteka nie oddała po nieudanym EAS_Init()
}

int audioFilesPlayerDecoderMidi::getFileSize(void *pHandle) {
	const audioFilesPlayerDecoderMidi *pThis = (const audioFilesPlayerDecoderMidi*) pHandle;
	return (int) pThis->midiSize;
}

/********************************************************************
 * @brief  Odczyt pliku dla biblioteki, przez mały bufor
 *
 * @return [int] ile przeczytano; mniej niż size - koniec pliku
 *******************************************************************/
int audioFilesPlayerDecoderMidi::readAt(void *pHandle, void *pBuffer, int offset, int size) {
	audioFilesPlayerDecoderMidi *pThis = (audioFilesPlayerDecoderMidi*) pHandle;
	int done = 0;
	while (done < size) {
		const uint64_t position = (uint64_t) (offset + done);
		if (position >= pThis->midiSize) {
			break;
		}
		if ((position < pThis->cachePosition) || (position >= pThis->cachePosition + pThis->cacheFill)) {
			pThis->cachePosition = position;
			pThis->cacheFill = pThis->file.read(pThis->midiStart + position, pThis->cache, CACHE_SIZE);
			if (pThis->cacheFill == 0) {
				break;
			}
		}
		const size_t cacheOffset = (size_t) (position - pThis->cachePosition);
		const size_t available = pThis->cacheFill - cacheOffset;
		const size_t count = (available < (size_t) (size - done)) ? available : (size_t) (size - done);
		memcpy((uint8_t*) pBuffer + done, &pThis->cache[cacheOffset], count);
		done += (int) count;
	}
	return done;
}

/********************************************************************
 * @brief  Uruchamia syntezator i mierzy długość utworu
 *
 * @return [bool] false - uszkodzony plik albo mało pamięci
 *******************************************************************/
bool audioFilesPlayerDecoderMidi::findMidi(void) {
	uint8_t header[12];
	midiStart = file.getAudioStart();
	midiSize = file.getSize() - midiStart;
	if ((file.read(midiStart, header, sizeof(header)) != sizeof(header)) || (memcmp(header, "RIFF", 4) != 0)) {
		return true;	//zwykły plik MIDI
	}
	uint64_t offset = midiStart + sizeof(header);
	while (file.read(offset, header, 8) == 8) {	//części RIFF: nazwa, długość (od najmłodszego bajtu), dane
		const uint32_t size = header[4] | ((uint32_t) header[5] << 8) | ((uint32_t) header[6] << 16) | ((uint32_t) header[7] << 24);
		offset += 8;
		if (memcmp(header, "data", 4) == 0) {
			midiStart = offset;
			midiSize = (size < file.getSize() - offset) ? size : (file.getSize() - offset);
			return midiSize > 0;
		}
		offset += (uint64_t) size + (size & 1);	//dopełnienie do parzystej długości
	}
	return false;
}

bool audioFilesPlayerDecoderMidi::openFile(void) {
	const S_EAS_LIB_CONFIG *pConfig = EAS_Config();
	EAS_DATA_HANDLE pNewSynth = nullptr;
	if (!findMidi() || (midiSize > INT32_MAX) || (EAS_Init(&pNewSynth) != EAS_SUCCESS)) {
		return false;
	}
	pSynth = pNewSynth;
	if (EAS_SetSoundLibrary(pNewSynth, nullptr, EAS_GetSoundLibrary(pNewSynth, EAS_GetDefaultSoundLibrary(EAS_SNDLIB_WT))) != EAS_SUCCESS) {
		return false;
	}
	EAS_FILE locator = { this, readAt, getFileSize };
	EAS_HANDLE pNewStream = nullptr;
	if ((EAS_OpenFile(pNewSynth, &locator, &pNewStream) != EAS_SUCCESS) || (pNewStream == nullptr)) {
		return false;
	}
	pStream = pNewStream;
	EAS_I32 lengthMs = 0;
	if ((EAS_Prepare(pNewSynth, pNewStream) != EAS_SUCCESS) || (EAS_ParseMetaData(pNewSynth, pNewStream, &lengthMs) != EAS_SUCCESS) || (lengthMs <= 0)) {	//w tej kolejności: przed Prepare biblioteka długości nie policzy
		return false;
	}
	sampleRate = (uint32_t) pConfig->sampleRate;
	blockSamples = (size_t) pConfig->mixBufferSize;
	totalSamples = ((uint64_t) lengthMs + TAIL_TIME_MS) * sampleRate / 1000;
	const uint64_t fileBytes = (uint64_t) getFileSize(this);
	while ((pcmSamples < MAX_PCM_SAMPLES) && (totalSamples / (pcmSamples / 2) > fileBytes / 2)) {	//na każde wywołanie musi wystarczyć bajtów pliku
		pcmSamples *= 2;
	}
	return true;
}

/********************************************************************
 * @brief  Ustawia miejsce w utworze według czasu odtwarzacza
 *******************************************************************/
void audioFilesPlayerDecoderMidi::start(void) {
	isStarted = true;
	startSamples = audioFilesPlayerDecoderFile::getPlayedSamples();
	playedSamples = startSamples;
	acknowledgedBytes = 0;
	(void) EAS_Locate((EAS_DATA_HANDLE) pSynth, (EAS_HANDLE) pStream, (EAS_I32) (startSamples * 1000 / sampleRate), EAS_FALSE);
}

/********************************************************************
 * @brief  Liczy następny kawałek dźwięku
 *
 * @param  jak audioFilesPlayerDecoderSwitch::decodeFrame()
 *******************************************************************/
void audioFilesPlayerDecoderMidi::decodeFrame(const uint8_t *pData, size_t size, int16_t *pPcm, frame_t *pFrame) {
	assert(pData);
	assert(pPcm);
	assert(pFrame);
	if (!isStarted) {
		start();
	}
	size_t samples = 0;
	uint32_t emptyCalls = 0;
	while ((playedSamples < totalSamples) && (samples + blockSamples <= pcmSamples / 2)) {
		EAS_I32 count = 0;
		if ((EAS_Render((EAS_DATA_HANDLE) pSynth, &pPcm[samples * 2], (EAS_I32) blockSamples, &count) != EAS_SUCCESS) || (emptyCalls > MAX_EMPTY_CALLS)) {
			playedSamples = totalSamples;	//błąd w pliku - koniec utworu
			break;
		}
		if (count <= 0) {	//nie błąd: dużo nut naraz (np. po skoku), biblioteka dokończy je w następnym wywołaniu
			emptyCalls++;
			continue;
		}
		emptyCalls = 0;
		samples += (size_t) count;
		playedSamples += (uint64_t) count;
	}
	if (samples == 0) {	//koniec utworu
		pFrame->bytesUsed = size;
		return;
	}
	pFrame->samples = (uint16_t) samples;
	pFrame->channels = 2;
	pFrame->sampleRate = sampleRate;
	//miejsce w pliku proporcjonalne do czasu
	const uint64_t fileBytes = (uint64_t) getFileSize(this);
	pFrame->bitrate = (uint16_t) (fileBytes * 8 * sampleRate / totalSamples / 1000);
	const uint64_t target = fileBytes * (playedSamples - startSamples) / totalSamples;
	const uint64_t debt = (target > acknowledgedBytes) ? (target - acknowledgedBytes) : 0;
	//ostatni bajt pliku = koniec grania, więc na każde następne wywołanie musi zostać choć jeden
	const uint64_t callsLeft = (totalSamples - ((playedSamples < totalSamples) ? playedSamples : totalSamples)) / (pcmSamples / 2) + 2;
	const size_t limit = (size > callsLeft) ? (size - (size_t) callsLeft) : ((size > 0) ? 1 : 0);
	pFrame->bytesUsed = (debt > limit) ? limit : ((debt > 0) ? (size_t) debt : ((size > 0) ? 1 : 0));
	acknowledgedBytes += pFrame->bytesUsed;
}

#endif /* AUDIO_CODEC_MIDI */
