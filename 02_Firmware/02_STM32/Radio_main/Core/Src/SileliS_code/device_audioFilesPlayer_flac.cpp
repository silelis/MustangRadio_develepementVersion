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
#include "../../../Middlewares/Third_Party/dr_libs/dr_flac.h"
#include <SileliS_code/device_audioFilesPlayer_flac.h>
#include <assert.h>

/********************************************************************
 * @brief  Konstruktor: czyta nagłówek (STREAMINFO) i omija okładkę
 *
 * PAMIĘĆ: dekoder trzyma cały blok (zwykle 4096 próbek x kanały x 4 B), a
 * bufor wejściowy musi pomieścić największą ramkę: z nagłówka, a gdy go tam
 * nie ma - nieskompresowaną. Nie większy: skok (FF / FR) gubi zawartość bufora,
 * przy cichym albo prostym dźwięku 20 KB to ponad 1 s.
 *
 * @note   Plik uszkodzony albo brak pamięci: isReady() = false.
 *******************************************************************/
audioFilesPlayerDecoderFlac::audioFilesPlayerDecoderFlac(void) :
		pFlac(nullptr), isHeaderOk(false), headerPosition(file.getAudioStart()), maxBlockSamples(0), maxFrameBytes(0) {
	if (!file.isOpen()) {
		return;
	}
	pFlac = drflac_open_with_metadata(readCallback, seekCallback, tellCallback, metadataCallback, this, NULL);
	if (pFlac == nullptr) {
		return;
	}
	headerSize = pFlac->firstFLACFramePosInBytes;
	size_t maxFrameSize = (size_t) maxBlockSamples * pFlac->channels * ((pFlac->bitsPerSample + 7) / 8) + 64;
	if ((maxFrameBytes > 0) && (maxFrameBytes < maxFrameSize)) {
		maxFrameSize = maxFrameBytes;
	}
	isHeaderOk = (maxBlockSamples > 0) && allocateInput(maxFrameSize + DR_FLAC_BUFFER_SIZE);
}

audioFilesPlayerDecoderFlac::~audioFilesPlayerDecoderFlac(void) {
	drflac_close(pFlac);	//nullptr dozwolony
}

/********************************************************************
 * @brief  Nowe miejsce w pliku: biblioteka sama znajdzie następną ramkę
 * 			(znacznik synchronizacji i CRC nagłówka)
 *******************************************************************/
void audioFilesPlayerDecoderFlac::restartStream(void) {
	(void) drflac__seek_to_first_frame(pFlac);	//tylko zerowanie: seekCallback() niczego nie przesuwa
}

/********************************************************************
 * @brief  Dekoduje następny kawałek; 24 bity obcina do 16
 *
 * Więcej niż 2 kanały: gra dwa pierwsze (lewy i prawy przód).
 *
 * Najwyżej JEDNA nowa ramka na wywołanie - na tyle danych jest bufor. Bloki
 * bywają krótsze niż PCM_SAMPLES, więc najpierw 1 próbka (biblioteka czyta
 * ramkę), a potem nie więcej, niż z tej ramki zostało.
 *******************************************************************/
void audioFilesPlayerDecoderFlac::decodeStream(int16_t *pPcm, frame_t *pFrame) {
	const uint32_t channels = pFlac->channels;
	const uint32_t maxSamples = PCM_SAMPLES / ((channels > 2) ? channels : 2);
	uint32_t samples = (uint32_t) drflac_read_pcm_frames_s16(pFlac, 1, pPcm);
	if (samples > 0) {
		const uint32_t rest = pFlac->currentFLACFrame.pcmFramesRemaining;
		samples += (uint32_t) drflac_read_pcm_frames_s16(pFlac, (rest < maxSamples) ? rest : (maxSamples - 1), &pPcm[channels]);
	}
	if (channels > 2) {
		for (uint32_t i = 0; i < samples; i++) {
			pPcm[2 * i] = pPcm[i * channels];
			pPcm[2 * i + 1] = pPcm[i * channels + 1];
		}
	}
	pFrame->samples = (uint16_t) samples;
	pFrame->channels = (channels > 2) ? 2 : (uint8_t) channels;
	pFrame->sampleRate = pFlac->sampleRate;
}

/********************************************************************
 * @brief  Biblioteka prosi o dane: nagłówek z pliku, dźwięk z bufora
 *******************************************************************/
size_t audioFilesPlayerDecoderFlac::readCallback(void *pUserData, void *pBufferOut, size_t bytesToRead) {
	audioFilesPlayerDecoderFlac &decoder = *static_cast<audioFilesPlayerDecoderFlac*>(pUserData);
	if (decoder.isHeaderOk) {
		return decoder.readInput(pBufferOut, bytesToRead);
	}
	const size_t count = decoder.file.read(decoder.headerPosition, pBufferOut, bytesToRead);
	decoder.headerPosition += count;
	return count;
}

/********************************************************************
 * @brief  Biblioteka zmienia miejsce czytania - naprawdę tylko w nagłówku
 *******************************************************************/
drflac_bool32 audioFilesPlayerDecoderFlac::seekCallback(void *pUserData, int offset, drflac_seek_origin origin) {
	audioFilesPlayerDecoderFlac &decoder = *static_cast<audioFilesPlayerDecoderFlac*>(pUserData);
	if (decoder.isHeaderOk) {
		return DRFLAC_TRUE;	//z restartStream(): dane w buforze są już z nowego miejsca
	}
	const int64_t fileStart = (int64_t) decoder.file.getAudioStart();
	const int64_t base = (origin == DRFLAC_SEEK_SET) ? fileStart : (origin == DRFLAC_SEEK_CUR) ? (int64_t) decoder.headerPosition : (int64_t) decoder.file.getSize();
	const int64_t position = base + offset;
	if ((position < fileStart) || (position > (int64_t) decoder.file.getSize())) {
		return DRFLAC_FALSE;
	}
	decoder.headerPosition = (uint64_t) position;
	return DRFLAC_TRUE;
}

/********************************************************************
 * @brief  Biblioteka pyta o miejsce czytania (tylko nagłówek)
 *******************************************************************/
drflac_bool32 audioFilesPlayerDecoderFlac::tellCallback(void *pUserData, drflac_int64 *pCursor) {
	const audioFilesPlayerDecoderFlac &decoder = *static_cast<audioFilesPlayerDecoderFlac*>(pUserData);
	*pCursor = (drflac_int64) (decoder.headerPosition - decoder.file.getAudioStart());
	return DRFLAC_TRUE;
}

/********************************************************************
 * @brief  Biblioteka przeczytała blok nagłówka - potrzebny tylko STREAMINFO
 *******************************************************************/
void audioFilesPlayerDecoderFlac::metadataCallback(void *pUserData, drflac_metadata *pMetadata) {
	if (pMetadata->type == DRFLAC_METADATA_BLOCK_TYPE_STREAMINFO) {
		audioFilesPlayerDecoderFlac &decoder = *static_cast<audioFilesPlayerDecoderFlac*>(pUserData);
		decoder.maxBlockSamples = pMetadata->data.streaminfo.maxBlockSizeInPCMFrames;
		decoder.maxFrameBytes = pMetadata->data.streaminfo.maxFrameSizeInPCMFrames;	//mimo nazwy: bajty
	}
}

#endif /* dr_flac_h */
