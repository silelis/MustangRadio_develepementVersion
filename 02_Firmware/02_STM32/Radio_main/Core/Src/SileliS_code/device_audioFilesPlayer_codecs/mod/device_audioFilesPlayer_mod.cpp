/*
 * device_audioFilesPlayer_mod.cpp
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank
 *
 * Dekoder modułów muzycznych (.mod, .xm, .s3m, .it). Licencja biblioteki MIT -
 * patrz device_audioFilesPlayer_modLibrary.c.
 *
 * MODUŁ to nuty i nagrane próbki instrumentów; dźwięk miksuje biblioteka.
 * Przy otwieraniu rozpakowuje do RAM wszystkie nuty i próbki (całego pliku nie
 * trzeba wczytywać osobno). Gdy pamięci jest za mało, plik jest pomijany.
 *
 * KONIEC UTWORU: moduły często grają w kółko. Biblioteka przy otwieraniu
 * przechodzi cały utwór i liczy czas do pierwszego powtórzenia - tam jest
 * koniec.
 */

#include <SileliS_code/device_audioFilesPlayer_codecs/mod/device_audioFilesPlayer_mod.h>

#ifdef AUDIO_CODEC_MOD

#pragma GCC optimize ("O2")	//także w Debug (-O0)

#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderMemory.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/mod/device_audioFilesPlayer_modLibrary.h>
#include <stdio.h>	//SEEK_CUR, SEEK_END
#include <string.h>

audioFilesPlayerDecoderMod::audioFilesPlayerDecoderMod(void) :
		context(nullptr), position(0), nextSample(0), tickSamples(0), tickUsed(0), tick() {
	if (!file.isOpen()) {
		return;
	}
	context = xmp_create_context();
	if (context == nullptr) {
		return;
	}
	const xmp_callbacks callbacks = { readFile, seekInFile, tellFile, nullptr };
	if ((xmp_load_module_from_callbacks(context, this, callbacks) != 0) || (xmp_start_player(context, MOD_SAMPLE_RATE, 0) != 0)) {
		return;
	}
	xmp_get_frame_info(context, &tick);
	sampleRate = MOD_SAMPLE_RATE;
	channels = 2;
	totalSamples = (tick.total_time > 0) ? ((uint64_t) tick.total_time * MOD_SAMPLE_RATE / 1000) : 0;
	setPcmSize();
}

audioFilesPlayerDecoderMod::~audioFilesPlayerDecoderMod(void) {
	decoderMemoryFreeAll();	//cała pamięć biblioteki, także po błędzie w połowie otwierania; osobne zamykanie jest niepotrzebne
}

unsigned long audioFilesPlayerDecoderMod::readFile(void *pOut, unsigned long size, unsigned long count, void *pUser) {
	audioFilesPlayerDecoderMod *pDecoder = static_cast<audioFilesPlayerDecoderMod*>(pUser);
	static constexpr uint64_t MOD_MARK_OFFSET = 1080;				//znak formatu MOD
	if ((size == 0) || (count == 0)) {
		return 0;
	}
	const uint64_t start = pDecoder->position;
	const uint64_t left = pDecoder->file.getSize() - pDecoder->file.getAudioStart();
	if (start >= left) {
		return 0;
	}
	const unsigned long maxCount = (unsigned long) ((left - start) / size + 1);	//uszkodzony plik może chcieć więcej, niż mieści size_t
	const size_t done = pDecoder->file.read(pDecoder->file.getAudioStart() + start, pOut, (size_t) size * ((count < maxCount) ? count : maxCount));
	pDecoder->position += done;
	//M!K! (ponad 64 wzory) i FLT4 (StarTrekker, 4 kanały) mają taki sam układ jak M.K., ale libxmp-lite zna tylko M.K.
	if ((start == MOD_MARK_OFFSET) && (done == 4) && ((memcmp(pOut, "M!K!", 4) == 0) || (memcmp(pOut, "FLT4", 4) == 0))) {
		memcpy(pOut, "M.K.", 4);
	}
	return (unsigned long) (done / size);
}

int audioFilesPlayerDecoderMod::seekInFile(void *pUser, long offset, int origin) {
	audioFilesPlayerDecoderMod *pDecoder = static_cast<audioFilesPlayerDecoderMod*>(pUser);
	int64_t target = offset;
	if (origin == SEEK_CUR) {
		target += (int64_t) pDecoder->position;
	} else if (origin == SEEK_END) {
		target += (int64_t) (pDecoder->file.getSize() - pDecoder->file.getAudioStart());
	}
	if (target < 0) {
		return -1;
	}
	pDecoder->position = (uint64_t) target;
	return 0;
}

long audioFilesPlayerDecoderMod::tellFile(void *pUser) {
	return (long) static_cast<audioFilesPlayerDecoderMod*>(pUser)->position;
}

/********************************************************************
 * @brief  Miksuje następny takt (najkrótszy kawałek, zwykle 20 ms)
 *
 * @return [bool] false - utwór zaczyna się powtarzać albo błąd
 *******************************************************************/
bool audioFilesPlayerDecoderMod::playTick(void) {
	tickSamples = 0;
	tickUsed = 0;
	if (xmp_play_frame(context) != 0) {
		return false;
	}
	xmp_get_frame_info(context, &tick);
	if (tick.loop_count > 0) {
		return false;
	}
	tickSamples = (size_t) tick.buffer_size / (2 * sizeof(int16_t));
	return tickSamples > 0;
}

/********************************************************************
 * @brief  Przechodzi do podanej próbki
 *
 * Biblioteka umie skoczyć tylko na początek wzoru (kilka sekund muzyki).
 * Dalej trzeba zagrać nuty bez dźwięku: przy głośności 0 biblioteka nie
 * miksuje, więc trwa to krótko.
 *******************************************************************/
bool audioFilesPlayerDecoderMod::seekTo(uint64_t sample) {
	if (sample == nextSample) {
		return true;
	}
	xmp_restart_module(context);
	if (!playTick()) {
		return false;
	}
	nextSample = 0;
	const int time = (int) (sample * 1000 / MOD_SAMPLE_RATE);
	if (xmp_seek_time(context, time) > tick.pos) {	//ten sam wzór = zostać; biblioteka i tak by nie skoczyła
		if (!playTick()) {
			return false;
		}
		const int64_t start = tick.time - tick.frame_time / 1000;	//time to koniec taktu
		nextSample = (uint64_t) ((start > 0) ? start : 0) * MOD_SAMPLE_RATE / 1000;
	}
	(void) xmp_set_player(context, XMP_PLAYER_VOLUME, 0);
	bool isOk = true;
	while (isOk && (nextSample + tickSamples <= sample)) {
		nextSample += tickSamples;
		if (nextSample + tickSamples > sample) {	//następny takt będzie już słychać
			(void) xmp_set_player(context, XMP_PLAYER_VOLUME, 100);
		}
		isOk = playTick();
	}
	(void) xmp_set_player(context, XMP_PLAYER_VOLUME, 100);
	if (isOk && (sample > nextSample)) {
		tickUsed = (size_t) (sample - nextSample);
	}
	nextSample = sample;
	return isOk;
}

size_t audioFilesPlayerDecoderMod::decodePart(int16_t *pPcm, size_t maxSamples) {
	size_t done = 0;
	while (done < maxSamples) {
		if ((tickUsed >= tickSamples) && !playTick()) {
			break;
		}
		const size_t left = tickSamples - tickUsed;
		const size_t count = ((maxSamples - done) < left) ? (maxSamples - done) : left;
		memcpy(&pPcm[done * 2], static_cast<const int16_t*>(tick.buffer) + tickUsed * 2, count * 2 * sizeof(int16_t));
		tickUsed += count;
		done += count;
	}
	nextSample += done;
	return done;
}

#endif /* AUDIO_CODEC_MOD */
