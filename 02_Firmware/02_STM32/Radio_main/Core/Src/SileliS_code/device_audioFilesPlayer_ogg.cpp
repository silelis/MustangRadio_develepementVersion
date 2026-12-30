/*
 * device_audioFilesPlayer_ogg.cpp
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Dekoder OGG Vorbis odtwarzacza plików audio. Biblioteki Tremor (liczy na
 * liczbach całkowitych) i libogg, licencja BSD - patrz
 * device_audioFilesPlayer_oggLibrary.c.
 *
 * NAGŁÓWKI: Vorbis ma trzy: opis, komentarze (bywa w nich okładka, nawet kilka
 * MB) i tabele dekodera. Czytane są z pliku osobno, bo po wznowieniu dekoder
 * dostaje dane od środka utworu. Komentarze są pomijane - biblioteka dostaje
 * puste.
 *
 * PLIK SKLEJONY Z KILKU (np. nagrane radio internetowe): każda część ma własny
 * numer strumienia i własne nagłówki, także inną częstotliwość. Strona z nowym
 * numerem = szukanie jego nagłówków od początku pliku.
 */

#include <SileliS_code/device_audioFilesPlayer_ogg.h>

#if __has_include("../../../Middlewares/Third_Party/tremor/ivorbiscodec.h")	//brak biblioteki na dysku = plik pusty

#pragma GCC optimize ("O2")	//także w Debug (-O0): bez optymalizacji dekodowanie może nie nadążyć za graniem

#include <assert.h>
#include <stdlib.h>
#include <string.h>

extern "C" void oggLibraryFreeTemp(void);

audioFilesPlayerDecoderOgg::audioFilesPlayerDecoderOgg(void) :
		info { }, dsp { }, block { }, isVorbisReady(false), sync { }, stream { }, streamSerial(0), ignoredSerials { }, ignoredCount(0) {
	(void) ogg_sync_init(&sync);
	(void) ogg_stream_init(&stream, 0);
	if (file.isOpen() && allocateInput(INPUT_SIZE)) {
		(void) openStream(true, 0);
	}
}

audioFilesPlayerDecoderOgg::~audioFilesPlayerDecoderOgg(void) {
	closeVorbis();
	(void) ogg_stream_clear(&stream);
	(void) ogg_sync_clear(&sync);
}

void audioFilesPlayerDecoderOgg::closeVorbis(void) {
	if (isVorbisReady) {
		(void) vorbis_block_clear(&block);
		vorbis_dsp_clear(&dsp);
		isVorbisReady = false;
	}
	vorbis_info_clear(&info);
}

/********************************************************************
 * @brief  Szuka w pliku nagłówków strumienia Vorbis i wczytuje je
 *
 * Idzie po nagłówkach stron (27 B + tabela długości), treść stron omija -
 * czyta tylko pakiet 1 (opis) i pakiet 3 (tabele).
 *
 * @param  [isAnySerial] [bool] true - pierwszy strumień Vorbis w pliku
 * @param  [serial] [uint32_t] szukany numer strumienia
 *
 * @return [bool] false - nie ma takiego albo uszkodzony; gra dalej poprzedni
 *******************************************************************/
bool audioFilesPlayerDecoderOgg::openStream(bool isAnySerial, uint32_t serial) {
	uint8_t page[27 + 255];
	uint8_t id[64];
	size_t idSize = 0;
	uint8_t *pSetup = nullptr;
	size_t setupSize = 0;
	uint32_t packet = 0;	//numer pakietu w strumieniu, liczony od 0
	bool isFound = false;
	bool isOk = false;
	uint64_t position = file.getAudioStart();
	while ((packet < 3) && (file.read(position, page, 27) == 27) && (memcmp(page, "OggS", 4) == 0) && (file.read(position + 27, &page[27], page[26]) == page[26])) {
		uint64_t dataPosition = position + 27 + page[26];
		size_t bodySize = 0;
		for (size_t i = 0; i < page[26]; i++) {
			bodySize += page[27 + i];
		}
		position = dataPosition + bodySize;
		const uint32_t pageSerial = (uint32_t) page[14] | ((uint32_t) page[15] << 8) | ((uint32_t) page[16] << 16) | ((uint32_t) page[17] << 24);
		if (!isFound) {
			if (((page[5] & 0x02) == 0) || (!isAnySerial && (pageSerial != serial)) || (bodySize < 7) || (bodySize > sizeof(id))) {	//0x02 = pierwsza strona strumienia
				continue;
			}
			if ((file.read(dataPosition, id, bodySize) != bodySize) || (memcmp(id, "\x01vorbis", 7) != 0)) {
				continue;
			}
			isFound = true;
			serial = pageSerial;
			idSize = bodySize;
			packet = 1;
			continue;
		}
		if (pageSerial != serial) {
			continue;
		}
		for (size_t i = 0; (i < page[26]) && (packet < 3); i++) {
			const size_t part = page[27 + i];
			if ((packet == 2) && (part > 0)) {
				uint8_t *pBigger = (setupSize + part <= MAX_SETUP_SIZE) ? (uint8_t*) realloc(pSetup, setupSize + part) : nullptr;
				if ((pBigger == nullptr) || (file.read(dataPosition, &pBigger[setupSize], part) != part)) {
					free((pBigger != nullptr) ? pBigger : pSetup);
					return false;
				}
				pSetup = pBigger;
				setupSize += part;
			}
			dataPosition += part;
			if (part < 255) {
				packet++;
			}
		}
	}
	if ((packet == 3) && (pSetup != nullptr)) {
		isOk = startVorbis(id, idSize, pSetup, setupSize);
	}
	free(pSetup);
	if (isOk) {
		streamSerial = serial;
		(void) ogg_stream_reset_serialno(&stream, (int) serial);
		if (isAnySerial) {
			headerSize = position - file.getAudioStart();	//dźwięk zaczyna się od nowej strony - tak każe opis formatu
		}
	}
	return isOk;
}

/********************************************************************
 * @brief  Uruchamia bibliotekę z podanymi nagłówkami
 *
 * @return [bool] false - nagłówek uszkodzony albo mało pamięci
 *******************************************************************/
bool audioFilesPlayerDecoderOgg::startVorbis(uint8_t *pId, size_t idSize, uint8_t *pSetup, size_t setupSize) {
	static uint8_t emptyComment[] = { 3, 'v', 'o', 'r', 'b', 'i', 's', 0, 0, 0, 0, 0, 0, 0, 0, 1 };
	closeVorbis();
	void *pTest = malloc(MIN_FREE_MEMORY);
	free(pTest);
	if (pTest == nullptr) {
		return false;
	}
	vorbis_comment comment;
	vorbis_info_init(&info);
	vorbis_comment_init(&comment);
	ogg_packet packet = { };
	packet.packet = pId;
	packet.bytes = (long) idSize;
	packet.b_o_s = 1;
	bool isOk = vorbis_synthesis_headerin(&info, &comment, &packet) == 0;
	packet.b_o_s = 0;
	packet.packet = emptyComment;
	packet.bytes = sizeof(emptyComment);
	isOk = isOk && (vorbis_synthesis_headerin(&info, &comment, &packet) == 0);
	packet.packet = pSetup;
	packet.bytes = (long) setupSize;
	isOk = isOk && (vorbis_synthesis_headerin(&info, &comment, &packet) == 0);
	vorbis_comment_clear(&comment);
	isOk = isOk && (vorbis_synthesis_init(&dsp, &info) == 0);
	oggLibraryFreeTemp();
	if (isOk) {
		(void) vorbis_block_init(&dsp, &block);
		isVorbisReady = true;
	}
	return isOk;
}

/********************************************************************
 * @brief  Nowe miejsce w pliku: następna cała strona znajdzie się sama
 * 			(napis OggS i suma kontrolna)
 *******************************************************************/
void audioFilesPlayerDecoderOgg::restartStream(void) {
	(void) ogg_sync_reset(&sync);
	(void) ogg_stream_reset(&stream);
	if (isVorbisReady) {
		(void) vorbis_synthesis_restart(&dsp);
	}
}

/********************************************************************
 * @brief  Przekazuje stronę bibliotece; nowy numer strumienia = nowe nagłówki
 *******************************************************************/
void audioFilesPlayerDecoderOgg::usePage(ogg_page *pPage) {
	const uint32_t serial = (uint32_t) ogg_page_serialno(pPage);
	if (serial != streamSerial) {
		for (size_t i = 0; i < ignoredCount; i++) {
			if (ignoredSerials[i] == serial) {
				return;
			}
		}
		if (!openStream(false, serial)) {
			if (ignoredCount < MAX_IGNORED_STREAMS) {
				ignoredSerials[ignoredCount++] = serial;
			}
			return;
		}
	}
	(void) ogg_stream_pagein(&stream, pPage);
}

/********************************************************************
 * @brief  Dekoduje następny kawałek
 *
 * Kolejność: gotowe próbki -> pakiet -> strona -> nowe dane. Więcej niż 2
 * kanały: gra pierwszy i ostatni z przodu (w Vorbis: lewy, środek, prawy...).
 *******************************************************************/
void audioFilesPlayerDecoderOgg::decodeStream(int16_t *pPcm, frame_t *pFrame) {
	while (true) {
		ogg_int32_t **ppChannels = nullptr;
		int samples = isVorbisReady ? vorbis_synthesis_pcmout(&dsp, &ppChannels) : 0;
		if (samples > 0) {
			const int maxSamples = (int) (PCM_SAMPLES / 2);
			samples = (samples < maxSamples) ? samples : maxSamples;
			const int channels = (info.channels > 1) ? 2 : 1;
			const int right = ((info.channels == 3) || (info.channels > 4)) ? 2 : 1;
			for (int channel = 0; channel < channels; channel++) {
				const ogg_int32_t *pSource = ppChannels[(channel == 0) ? 0 : right];
				for (int i = 0; i < samples; i++) {
					const int32_t value = pSource[i] >> 9;
					pPcm[i * channels + channel] = (int16_t) ((value > 32767) ? 32767 : (value < -32768) ? -32768 : value);
				}
			}
			(void) vorbis_synthesis_read(&dsp, samples);
			pFrame->samples = (uint16_t) samples;
			pFrame->channels = (uint8_t) channels;
			pFrame->sampleRate = (uint32_t) info.rate;
			return;
		}
		ogg_packet packet;
		const int packetResult = ogg_stream_packetout(&stream, &packet);
		if (packetResult != 0) {	//-1 = przerwa w danych, grać od następnego
			if ((packetResult > 0) && isVorbisReady && (vorbis_synthesis(&block, &packet) == 0)) {	//nagłówki odrzuca samo: to nie pakiety dźwięku
				(void) vorbis_synthesis_blockin(&dsp, &block);
			}
			continue;
		}
		ogg_page page;
		const int pageResult = ogg_sync_pageout(&sync, &page);
		if (pageResult != 0) {	//-1 = pominięto śmieci
			if (pageResult > 0) {
				usePage(&page);
			}
			continue;
		}
		const size_t count = (getInputSize() < READ_SIZE) ? getInputSize() : READ_SIZE;
		char *pBuffer = (count > 0) ? ogg_sync_buffer(&sync, (long) count) : nullptr;
		if (pBuffer == nullptr) {
			return;
		}
		(void) ogg_sync_wrote(&sync, (long) readInput(pBuffer, count));
	}
}

#endif /* __has_include */
