/*
 * device_audioFilesPlayer_flac.cpp
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Dekoder FLAC odtwarzacza plików audio. Biblioteka dr_flac v0.13.5 (domena
 * publiczna albo MIT-0): Middlewares/Third_Party/dr_libs - pliki autora bez
 * zmian, https://github.com/mackron/dr_libs, commit
 * dfbebc36e7a17a0f9511798c1bd77d96f0e74413.
 *
 * Kod biblioteki kompiluje się TYLKO w tym pliku (DR_FLAC_IMPLEMENTATION).
 */

#include <SileliS_code/device_audioFilesPlayer_decoderSwitch.h>	//dr_flac.h, jeśli jest

#ifdef dr_flac_h	//brak biblioteki dr_flac na dysku = plik pusty

#pragma GCC optimize ("O2")	//także w Debug (-O0): bez optymalizacji dekodowanie może nie nadążyć za graniem

#define DR_FLAC_IMPLEMENTATION	//drugie dołączenie dr_flac.h: teraz z kodem dekodera
#include "../../../../../Middlewares/Third_Party/dr_libs/dr_flac.h"
#include <SileliS_code/device_audioFilesPlayer_codecs/flac/device_audioFilesPlayer_flac.h>

/********************************************************************
 * @brief  Konstruktor: czyta nagłówek (STREAMINFO) i omija okładkę
 *
 * PAMIĘĆ: dekoder trzyma cały blok (zwykle 4096 próbek x kanały x 4 B).
 *
 * @note   Plik uszkodzony albo brak pamięci: isReady() = false.
 *******************************************************************/
audioFilesPlayerDecoderFlac::audioFilesPlayerDecoderFlac(void) :
		pFlac(nullptr), position(file.getAudioStart()) {
	if (!file.isOpen()) {
		return;
	}
	pFlac = drflac_open(readCallback, seekCallback, tellCallback, this, NULL);
	if (pFlac == nullptr) {
		return;
	}
	if (pFlac->totalPCMFrameCount == 0) {	//długości nie podano
		pFlac->totalPCMFrameCount = findTotalSamples();
	}
	sampleRate = pFlac->sampleRate;
	channels = (pFlac->channels > 1) ? 2 : 1;
	totalSamples = pFlac->totalPCMFrameCount;
}

audioFilesPlayerDecoderFlac::~audioFilesPlayerDecoderFlac(void) {
	drflac_close(pFlac);	//nullptr dozwolony
}

/********************************************************************
 * @brief  Długość utworu z numeru ostatniej ramki - gdy nie ma jej w nagłówku
 * 			(plik zapisany na żywo, np. ze strumienia)
 *
 * @return [uint64_t] próbki na kanał; 0 - nie ma żadnej dobrej ramki
 *******************************************************************/
uint64_t audioFilesPlayerDecoderFlac::findTotalSamples(void) {
	static constexpr uint64_t END_PART = 65536;	//[B]; mieści zwykle kilka ostatnich ramek
	const uint64_t first = pFlac->firstFLACFramePosInBytes;
	const uint64_t size = file.getSize() - file.getAudioStart();
	uint64_t offset = (size > first + END_PART) ? (size - END_PART) : first;
	uint64_t samples = 0;
	if (drflac__seek_to_approximate_flac_frame_to_byte(pFlac, offset, first, size, &offset)) {
		do {
			drflac_uint64 lastSample = 0;
			drflac__get_pcm_frame_range_of_current_flac_frame(pFlac, NULL, &lastSample);
			samples = lastSample + 1;
		} while (drflac__read_and_decode_next_flac_frame(pFlac));
	}
	(void) drflac__seek_to_first_frame(pFlac);
	return samples;
}

/********************************************************************
 * @brief  Skok co do próbki: tabela miejsc z pliku albo połowienie - wszystko
 * 			robi biblioteka
 *******************************************************************/
bool audioFilesPlayerDecoderFlac::seekTo(uint64_t sample) {
	return drflac_seek_to_pcm_frame(pFlac, sample) != DRFLAC_FALSE;
}

/********************************************************************
 * @brief  Dekoduje następny kawałek; 24 bity obcina do 16
 *
 * Więcej niż 2 kanały: gra dwa pierwsze (lewy i prawy przód).
 *******************************************************************/
size_t audioFilesPlayerDecoderFlac::decodePart(int16_t *pPcm, size_t maxSamples) {
	const size_t fileChannels = pFlac->channels;
	const size_t limit = PCM_SAMPLES / fileChannels;	//w pPcm muszą się na chwilę zmieścić wszystkie kanały
	size_t samples = 0;
	uint32_t endCount = 0;
	for (uint32_t i = 0; (samples == 0) && (i < MAX_BAD_FRAMES) && (endCount < 2); i++) {	//0 próbek = koniec pliku albo uszkodzona ramka; następne wywołanie szuka dalej
		samples = (size_t) drflac_read_pcm_frames_s16(pFlac, (maxSamples < limit) ? maxSamples : limit, pPcm);
		endCount += (position >= file.getSize()) ? 1 : 0;
	}
	if (fileChannels > 2) {
		for (size_t i = 0; i < samples; i++) {
			pPcm[2 * i] = pPcm[i * fileChannels];
			pPcm[2 * i + 1] = pPcm[i * fileChannels + 1];
		}
	}
	return samples;
}

size_t audioFilesPlayerDecoderFlac::readCallback(void *pUserData, void *pBufferOut, size_t bytesToRead) {
	audioFilesPlayerDecoderFlac &decoder = *static_cast<audioFilesPlayerDecoderFlac*>(pUserData);
	const size_t count = decoder.file.read(decoder.position, pBufferOut, bytesToRead);
	decoder.position += count;
	return count;
}

drflac_bool32 audioFilesPlayerDecoderFlac::seekCallback(void *pUserData, int offset, drflac_seek_origin origin) {
	audioFilesPlayerDecoderFlac &decoder = *static_cast<audioFilesPlayerDecoderFlac*>(pUserData);
	const int64_t fileStart = (int64_t) decoder.file.getAudioStart();
	const int64_t base = (origin == DRFLAC_SEEK_SET) ? fileStart : (origin == DRFLAC_SEEK_CUR) ? (int64_t) decoder.position : (int64_t) decoder.file.getSize();
	const int64_t newPosition = base + offset;
	if ((newPosition < fileStart) || (newPosition > (int64_t) decoder.file.getSize())) {
		return DRFLAC_FALSE;
	}
	decoder.position = (uint64_t) newPosition;
	return DRFLAC_TRUE;
}

drflac_bool32 audioFilesPlayerDecoderFlac::tellCallback(void *pUserData, drflac_int64 *pCursor) {
	const audioFilesPlayerDecoderFlac &decoder = *static_cast<audioFilesPlayerDecoderFlac*>(pUserData);
	*pCursor = (drflac_int64) (decoder.position - decoder.file.getAudioStart());
	return DRFLAC_TRUE;
}

#endif /* dr_flac_h */
