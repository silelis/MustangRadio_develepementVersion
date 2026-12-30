/*
 * device_audioFilesPlayer_m4a.cpp
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Dekoder plików M4A / MP4: AAC (LC, HE-AAC) i ALAC. Z filmu gra sam dźwięk.
 *
 * CZYTANIE: ramki w MP4 nie mają znaczników, a ich miejsca są w tabelach, więc
 * dekoder czyta je sam (audioFilesPlayerM4aFile). Danych z odtwarzacza nie
 * używa - tylko oddaje ich tyle, żeby miejsce w pliku szło równo z czasem
 * utworu. Od tego zależy długość skoku FF / FR, koniec pliku i wznowienie.
 *
 * SKOK I WZNOWIENIE: według czasu utworu, z dokładnością do jednej ramki.
 */

#include <SileliS_code/device_audioFilesPlayer_codecs/m4a/device_audioFilesPlayer_m4a.h>

#ifdef AUDIO_CODEC_M4A	//brak biblioteki AAC albo ALAC na dysku = plik pusty

#include <assert.h>
#include <stdlib.h>

audioFilesPlayerDecoderM4a::audioFilesPlayerDecoderM4a(void) :
		m4a(file), pAacFrame(nullptr), sampleRate(0), frameSize(0), alacSamples(0), alacUsed(0), isStarted(false), firstFrame(0), acknowledgedBytes(0) {
	if (!m4a.open()) {
		return;
	}
	if (m4a.getCodec() == audioFilesPlayerM4aFile::CODEC_ALAC) {
		if (alac.configure(m4a.getConfig(), m4a.getConfigSize())) {
			sampleRate = alac.getSampleRate();
		}
	} else if (!openAac()) {
		sampleRate = 0;
	}
}

audioFilesPlayerDecoderM4a::~audioFilesPlayerDecoderM4a(void) {
	free(pAacFrame);
}

/********************************************************************
 * @brief  Uruchamia dekoder AAC i dekoduje na próbę początek utworu
 *
 * Przy HE-AAC dopiero ramka mówi, jaka jest częstotliwość dźwięku, a bez niej
 * nie da się przeliczyć czasu na numer ramki.
 *******************************************************************/
bool audioFilesPlayerDecoderM4a::openAac(void) {
	static constexpr uint32_t TEST_FRAMES = 4;
	pAacFrame = (uint8_t*) malloc(AAC_BUFFER_SIZE);
	int16_t *pPcm = (int16_t*) malloc(audioFilesPlayerAacCore::PCM_SAMPLES * sizeof(int16_t));
	if ((pAacFrame != nullptr) && (pPcm != nullptr) && aac.configure(m4a.getConfig(), m4a.getConfigSize())) {
		for (uint32_t i = 0; (i < TEST_FRAMES) && (sampleRate == 0); i++) {
			frame_t frame = { };
			if (aac.decode(pAacFrame, m4a.readFrame(pAacFrame, AAC_BUFFER_SIZE), pPcm, &frame)) {
				sampleRate = frame.sampleRate;
			}
		}
	}
	free(pPcm);
	return sampleRate > 0;
}

/********************************************************************
 * @brief  Ustawia ramkę według czasu utworu i zapomina poprzedni dźwięk
 *******************************************************************/
void audioFilesPlayerDecoderM4a::start(void) {
	isStarted = true;
	if (m4a.getCodec() == audioFilesPlayerM4aFile::CODEC_AAC) {
		(void) aac.restart();
	}
	alacSamples = 0;
	alacUsed = 0;
	acknowledgedBytes = 0;
	frameSize = m4a.seek(audioFilesPlayerDecoderFile::getPlayedSamples(), sampleRate) ? 1 : 0;
	firstFrame = m4a.getFrame();
}

void audioFilesPlayerDecoderM4a::decodeAac(int16_t *pPcm, frame_t *pFrame) {
	frameSize = m4a.readFrame(pAacFrame, AAC_BUFFER_SIZE);
	if (frameSize > 0) {
		(void) aac.decode(pAacFrame, frameSize, pPcm, pFrame);	//uszkodzona ramka: samples = 0, gra od następnej
	}
}

void audioFilesPlayerDecoderM4a::decodeAlac(int16_t *pPcm, frame_t *pFrame) {
	if (alacUsed >= alacSamples) {
		frameSize = m4a.readFrame(alac.getInputBuffer(), alac.getMaxFrameSize());
		alacSamples = (frameSize > 0) ? alac.decode(frameSize) : 0;
		alacUsed = 0;
	}
	const uint32_t left = alacSamples - alacUsed;
	const uint32_t count = (left < ALAC_PART_SAMPLES) ? left : ALAC_PART_SAMPLES;
	alac.getPcm(alacUsed, count, pPcm);
	alacUsed += count;
	pFrame->samples = (uint16_t) count;
	pFrame->channels = (uint8_t) alac.getChannels();
	pFrame->sampleRate = sampleRate;
}

/********************************************************************
 * @brief  Dekoduje następny kawałek utworu
 *
 * @param  jak audioFilesPlayerDecoderSwitch::decodeFrame()
 *******************************************************************/
void audioFilesPlayerDecoderM4a::decodeFrame(const uint8_t *pData, size_t size, int16_t *pPcm, frame_t *pFrame) {
	assert(pData);
	assert(pPcm);
	assert(pFrame);
	if (!isStarted) {
		start();
	}
	const bool isAlac = m4a.getCodec() == audioFilesPlayerM4aFile::CODEC_ALAC;
	if (frameSize > 0) {
		if (isAlac) {
			decodeAlac(pPcm, pFrame);
		} else {
			decodeAac(pPcm, pFrame);
		}
	}
	if (frameSize == 0) {	//koniec utworu
		pFrame->bytesUsed = size;
		return;
	}
	const uint32_t frameSamples = isAlac ? alacSamples : pFrame->samples;
	if (frameSamples > 0) {
		pFrame->bitrate = (uint16_t) ((uint64_t) frameSize * 8 * sampleRate / frameSamples / 1000);
	}
	//miejsce w pliku proporcjonalne do numeru ramki
	const uint64_t target = (file.getSize() - file.getAudioStart()) * (m4a.getFrame() - firstFrame) / m4a.getFrameCount();
	const uint64_t debt = (target > acknowledgedBytes) ? (target - acknowledgedBytes) : 0;
	//ostatni bajt pliku = koniec grania, więc na każde następne wywołanie musi zostać choć jeden
	const uint64_t callsLeft = (uint64_t) (m4a.getFrameCount() - m4a.getFrame()) * (isAlac ? 8 : 1) + (alacSamples - alacUsed + ALAC_PART_SAMPLES - 1) / ALAC_PART_SAMPLES + 1;	//8 = najdłuższa ramka ALAC
	const size_t reserve = (callsLeft < MAX_RESERVE) ? (size_t) callsLeft : MAX_RESERVE;
	const size_t limit = (size > reserve) ? (size - reserve) : ((size > 0) ? 1 : 0);
	pFrame->bytesUsed = (debt > limit) ? limit : ((debt > 0) ? (size_t) debt : ((size > 0) ? 1 : 0));
	acknowledgedBytes += pFrame->bytesUsed;
}

#endif /* AUDIO_CODEC_M4A */
