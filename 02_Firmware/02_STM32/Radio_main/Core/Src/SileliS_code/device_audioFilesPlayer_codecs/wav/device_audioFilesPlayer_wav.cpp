/*
 * device_audioFilesPlayer_wav.cpp
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Dekoder WAV / AIFF / W64 odtwarzacza plików audio. Biblioteka dr_wav
 * v0.14.7 (domena publiczna albo MIT-0): Middlewares/Third_Party/dr_libs -
 * pliki autora bez zmian, https://github.com/mackron/dr_libs, commit
 * dfbebc36e7a17a0f9511798c1bd77d96f0e74413.
 *
 * Kod biblioteki kompiluje się TYLKO w tym pliku (DR_WAV_IMPLEMENTATION).
 */

#include <SileliS_code/device_audioFilesPlayer_decoderSwitch.h>	//dr_wav.h, jeśli jest

#ifdef dr_wav_h	//brak biblioteki dr_wav na dysku = plik pusty

#pragma GCC optimize ("O2")	//także w Debug (-O0)

#define DR_WAV_IMPLEMENTATION	//drugie dołączenie dr_wav.h: teraz z kodem dekodera
#include "../../../../../Middlewares/Third_Party/dr_libs/dr_wav.h"
#include <SileliS_code/device_audioFilesPlayer_codecs/wav/device_audioFilesPlayer_wav.h>
#include <assert.h>
#include <string.h>

/********************************************************************
 * @brief  Konstruktor: czyta nagłówek pliku
 *
 * ADPCM: blok ma w nagłówku stan początkowy, więc dekoduje się go tylko w
 * całości. PCM: porcją jest jedna próbka wszystkich kanałów.
 *
 * @note   Plik uszkodzony albo o nieobsługiwanym zapisie (np. MP3 w WAV):
 * 			isReady() = false.
 *******************************************************************/
audioFilesPlayerDecoderWav::audioFilesPlayerDecoderWav(void) :
		input { &file, file.getAudioStart(), nullptr, 0 }, isHeaderOk(false), isPositionKnown(false), blockSize(0), blockSamples(1), pcmSamples(PCM_SAMPLES), positionError(0), searchBlocks(16), skipBytes(0), dataLeft(0) {
	if (!file.isOpen() || !drwav_init(&wav, readCallback, seekCallback, tellCallback, &input, NULL)) {
		return;
	}
	const uint32_t channels = wav.channels;
	blockSize = wav.fmt.blockAlign;
	switch (wav.translatedFormatTag) {
	case DR_WAVE_FORMAT_PCM:
	case DR_WAVE_FORMAT_IEEE_FLOAT:
	case DR_WAVE_FORMAT_ALAW:
	case DR_WAVE_FORMAT_MULAW:
		blockSize = drwav_get_bytes_per_pcm_frame(&wav);
		break;
	case DR_WAVE_FORMAT_ADPCM:
		if ((channels > 2) || (blockSize < 7 * channels)) {
			return;
		}
		blockSamples = (blockSize - 7 * channels) * 2 / channels + 2;
		break;
	case DR_WAVE_FORMAT_DVI_ADPCM:
		if ((channels > 2) || (blockSize < 4 * channels)) {
			return;
		}
		blockSamples = (blockSize - 4 * channels) * 2 / channels + 1;
		break;
	default:
		return;
	}
	if ((channels == 0) || (blockSize == 0) || (blockSize > MAX_BLOCK_SIZE) || (channels * blockSamples > 2 * MAX_BLOCK_SIZE)) {
		return;
	}
	if (2 * blockSamples > pcmSamples) {
		pcmSamples = 2 * blockSamples;	//razy 2 także dla mono: odtwarzacz robi z niego stereo w tym samym buforze
	}
	wav.totalPCMFrameCount = UINT32_MAX;	//ile zostało, pilnuje dataLeft
	wav.bytesRemaining = UINT32_MAX;
	input.pFile = nullptr;	//nagłówek przeczytany - dalej dane z odtwarzacza
	isHeaderOk = true;
}

/********************************************************************
 * @brief  Nowe miejsce w pliku
 *
 * @note   Samo miejsce ustali następne decodeFrame(): odtwarzacz zapisuje
 * 			czas utworu dopiero po reset().
 *******************************************************************/
void audioFilesPlayerDecoderWav::reset(void) {
	isPositionKnown = false;
}

/********************************************************************
 * @brief  Dekoduje następne próbki
 *
 * Najpierw pomija nagłówek, na końcu - teksty i okładkę za dźwiękiem.
 * Więcej niż 2 kanały: gra dwa pierwsze (lewy i prawy przód).
 *
 * @param  jak audioFilesPlayerDecoderSwitch::decodeFrame()
 *
 * @return NONE
 *******************************************************************/
void audioFilesPlayerDecoderWav::decodeFrame(const uint8_t *pData, size_t size, int16_t *pPcm, frame_t *pFrame) {
	assert(pData);
	assert(pPcm);
	assert(pFrame);
	if (!isPositionKnown) {
		findPosition(pData, size);
	}
	if ((skipBytes > 0) || (dataLeft < blockSize)) {
		const uint64_t skip = (skipBytes > 0) ? skipBytes : size;	//za dźwiękiem: do końca pliku
		pFrame->bytesUsed = (skip < size) ? (size_t) skip : size;
		skipBytes -= (skipBytes > 0) ? pFrame->bytesUsed : 0;
		return;
	}
	size_t blocks = pcmSamples / (blockSamples * ((wav.channels > 2) ? wav.channels : 2));
	if (blocks > size / blockSize) {
		blocks = size / blockSize;
	}
	if (blocks > dataLeft / blockSize) {
		blocks = (size_t) (dataLeft / blockSize);
	}
	if (blocks == 0) {	//reszta krótsza niż jedna porcja - tylko na końcu uciętego pliku
		pFrame->bytesUsed = size;
		return;
	}
	input.pData = pData;
	input.size = blocks * blockSize;
	input.position = 0;
	drwav block = wav;	//kopia: stan ADPCM i liczniki zawsze od początku bloku
	const uint32_t samples = (uint32_t) drwav_read_pcm_frames_s16(&block, blocks * blockSamples, pPcm);
	if (wav.channels > 2) {
		for (uint32_t i = 0; i < samples; i++) {
			pPcm[2 * i] = pPcm[i * wav.channels];
			pPcm[2 * i + 1] = pPcm[i * wav.channels + 1];
		}
	}
	dataLeft -= blocks * blockSize;
	pFrame->bytesUsed = blocks * blockSize;
	pFrame->samples = (uint16_t) samples;
	pFrame->channels = (wav.channels > 2) ? 2 : (uint8_t) wav.channels;
	pFrame->sampleRate = wav.sampleRate;
	pFrame->bitrate = (uint16_t) ((uint64_t) wav.sampleRate * blockSize * 8 / blockSamples / 1000);
}

/********************************************************************
 * @brief  Ustala, od którego bajtu dźwięku są podane dane
 *
 * PO CO: przesunięcie o kawałek próbki to szum zamiast muzyki, a za
 * dźwiękiem mogą być teksty, których nie wolno zagrać.
 *
 * PCM: miejsce wynika dokładnie z czasu utworu. ADPCM: odtwarzacz może
 * trafić w środek bloku, więc funkcja porównuje dane z plikiem w pobliżu
 * miejsca wyliczonego z czasu i pomija resztę niepełnego bloku. Każdy skok
 * dokłada błąd do jednego bloku - positionError go pamięta. Po wznowieniu
 * błąd nie jest znany, dlatego pierwsze szukanie jest szersze.
 *
 * @param  [pData] [const uint8_t*] dane podane przez odtwarzacz
 * @param  [size] [size_t] liczba bajtów
 *
 * @return NONE
 *******************************************************************/
void audioFilesPlayerDecoderWav::findPosition(const uint8_t *pData, size_t size) {
	static constexpr size_t MATCH_SIZE = 32;
	const uint64_t dataSize = wav.dataChunkDataSize;
	const uint32_t playedSamples = audioFilesPlayerDecoderFile::getPlayedSamples();
	isPositionKnown = true;
	skipBytes = 0;
	dataLeft = dataSize;
	if (playedSamples == 0) {	//początek pliku
		skipBytes = wav.dataChunkDataPos;	//biblioteka liczy od getAudioStart()
		return;
	}
	const uint64_t playedBytes = (uint64_t) (playedSamples / blockSamples) * blockSize;
	uint64_t position = playedBytes;
	if ((blockSamples > 1) && (size >= MATCH_SIZE)) {
		position = ((int64_t) playedBytes + positionError > 0) ? (uint64_t) ((int64_t) playedBytes + positionError) : 0;
		const uint64_t from = (position > searchBlocks * blockSize) ? (position - searchBlocks * blockSize) : 0;
		uint8_t window[256 + MATCH_SIZE];
		uint64_t bestDistance = UINT64_MAX;
		const uint64_t expected = position;
		for (uint64_t offset = from; offset < from + 2 * searchBlocks * blockSize; offset += 256) {
			const size_t count = file.read(file.getAudioStart() + wav.dataChunkDataPos + offset, window, sizeof(window));
			for (size_t i = 0; (i < 256) && (i + MATCH_SIZE <= count); i++) {
				if (memcmp(&window[i], pData, MATCH_SIZE) == 0) {
					const uint64_t found = offset + i;
					const uint64_t distance = (found > expected) ? (found - expected) : (expected - found);
					if (distance < bestDistance) {
						bestDistance = distance;
						position = found;
					}
				}
			}
		}
		positionError = (int64_t) position - (int64_t) playedBytes;
		searchBlocks = 3;
		skipBytes = (blockSize - position % blockSize) % blockSize;
	}
	position += skipBytes;
	dataLeft = (position < dataSize) ? (dataSize - position) : 0;
}

/********************************************************************
 * @brief  Biblioteka prosi o dane: z pliku (nagłówek) albo z pData (dźwięk)
 *******************************************************************/
size_t audioFilesPlayerDecoderWav::readCallback(void *pUserData, void *pBufferOut, size_t bytesToRead) {
	input_t &in = *static_cast<input_t*>(pUserData);
	size_t count;
	if (in.pFile != nullptr) {
		count = in.pFile->read(in.position, pBufferOut, bytesToRead);
	} else {
		const size_t left = in.size - (size_t) in.position;
		count = (bytesToRead < left) ? bytesToRead : left;
		memcpy(pBufferOut, &in.pData[in.position], count);
	}
	in.position += count;
	return count;
}

/********************************************************************
 * @brief  Biblioteka zmienia miejsce czytania - tylko przy nagłówku
 *******************************************************************/
drwav_bool32 audioFilesPlayerDecoderWav::seekCallback(void *pUserData, int offset, drwav_seek_origin origin) {
	input_t &in = *static_cast<input_t*>(pUserData);
	if (in.pFile == nullptr) {
		return DRWAV_FALSE;
	}
	const int64_t fileStart = (int64_t) in.pFile->getAudioStart();
	const int64_t base = (origin == DRWAV_SEEK_SET) ? fileStart : (origin == DRWAV_SEEK_CUR) ? (int64_t) in.position : (int64_t) in.pFile->getSize();
	const int64_t position = base + offset;
	if ((position < fileStart) || (position > (int64_t) in.pFile->getSize())) {
		return DRWAV_FALSE;
	}
	in.position = (uint64_t) position;
	return DRWAV_TRUE;
}

/********************************************************************
 * @brief  Biblioteka pyta o miejsce czytania
 *******************************************************************/
drwav_bool32 audioFilesPlayerDecoderWav::tellCallback(void *pUserData, drwav_int64 *pCursor) {
	const input_t &in = *static_cast<input_t*>(pUserData);
	*pCursor = (drwav_int64) (in.position - ((in.pFile != nullptr) ? in.pFile->getAudioStart() : 0));
	return DRWAV_TRUE;
}

#endif /* dr_wav_h */
