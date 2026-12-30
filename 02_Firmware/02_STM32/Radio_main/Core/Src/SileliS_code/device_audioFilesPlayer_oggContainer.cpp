/*
 * device_audioFilesPlayer_oggContainer.cpp
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Pojemnik OGG: strony i pakiety, biblioteka libogg (licencja BSD). Kodek
 * (Vorbis, Opus, Speex) dziedziczy po tej klasie i dostaje gotowe pakiety.
 *
 * NAGŁÓWKI: opis, komentarze (bywa w nich okładka, nawet kilka MB) i w Vorbis
 * tabele dekodera. Czytane są z pliku osobno, bo po wznowieniu dekoder
 * dostaje dane od środka utworu. Komentarze są pomijane.
 *
 * PLIK SKLEJONY Z KILKU (np. nagrane radio internetowe): każda część ma własny
 * numer strumienia i własne nagłówki, także inną częstotliwość. Strona z nowym
 * numerem = szukanie jego nagłówków od początku pliku.
 */

#include <SileliS_code/device_audioFilesPlayer_oggContainer.h>

#if __has_include("../../../Middlewares/Third_Party/libogg/include/ogg/ogg.h")	//brak biblioteki na dysku = plik pusty

#pragma GCC optimize ("O2")	//także w Debug (-O0): bez optymalizacji dekodowanie może nie nadążyć za graniem

#include <stdlib.h>
#include <string.h>

audioFilesPlayerDecoderOggContainer::audioFilesPlayerDecoderOggContainer(uint32_t headerCount) :
		headerCount(headerCount), sync { }, stream { }, streamSerial(0), ignoredSerials { }, ignoredCount(0) {
	(void) ogg_sync_init(&sync);
	(void) ogg_stream_init(&stream, 0);
}

audioFilesPlayerDecoderOggContainer::~audioFilesPlayerDecoderOggContainer(void) {
	(void) ogg_stream_clear(&stream);
	(void) ogg_sync_clear(&sync);
}

bool audioFilesPlayerDecoderOggContainer::openFile(void) {
	return file.isOpen() && allocateInput(INPUT_SIZE) && openStream(true, 0);
}

/********************************************************************
 * @brief  Szuka w pliku nagłówków strumienia i uruchamia kodek
 *
 * Idzie po nagłówkach stron (27 B + tabela długości), treść stron omija -
 * czyta tylko pakiet 1 (opis) i pakiet 3 (tabele Vorbis).
 *
 * @param  [isAnySerial] [bool] true - pierwszy strumień tego kodeka w pliku
 * @param  [serial] [uint32_t] szukany numer strumienia
 *
 * @return [bool] false - nie ma takiego albo uszkodzony; gra dalej poprzedni
 *******************************************************************/
bool audioFilesPlayerDecoderOggContainer::openStream(bool isAnySerial, uint32_t serial) {
	uint8_t page[27 + 255];
	uint8_t id[MAX_ID_SIZE];
	size_t idSize = 0;
	uint8_t *pSetup = nullptr;
	size_t setupSize = 0;
	uint32_t packet = 0;	//numer pakietu w strumieniu, liczony od 0
	bool isFound = false;
	bool isOk = false;
	uint64_t position = file.getAudioStart();
	while ((packet < headerCount) && (file.read(position, page, 27) == 27) && (memcmp(page, "OggS", 4) == 0) && (file.read(position + 27, &page[27], page[26]) == page[26])) {
		uint64_t dataPosition = position + 27 + page[26];
		size_t bodySize = 0;
		for (size_t i = 0; i < page[26]; i++) {
			bodySize += page[27 + i];
		}
		position = dataPosition + bodySize;
		const uint32_t pageSerial = (uint32_t) page[14] | ((uint32_t) page[15] << 8) | ((uint32_t) page[16] << 16) | ((uint32_t) page[17] << 24);
		if (!isFound) {
			if (((page[5] & 0x02) == 0) || (!isAnySerial && (pageSerial != serial)) || (bodySize > sizeof(id))) {	//0x02 = pierwsza strona strumienia
				continue;
			}
			if ((file.read(dataPosition, id, bodySize) != bodySize) || !isIdPacket(id, bodySize)) {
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
		for (size_t i = 0; (i < page[26]) && (packet < headerCount); i++) {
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
	if ((packet == headerCount) && ((headerCount < 3) || (pSetup != nullptr))) {
		isOk = startCodec(id, idSize, pSetup, setupSize);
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
 * @brief  Nowe miejsce w pliku: następna cała strona znajdzie się sama
 * 			(napis OggS i suma kontrolna)
 *******************************************************************/
void audioFilesPlayerDecoderOggContainer::restartStream(void) {
	(void) ogg_sync_reset(&sync);
	(void) ogg_stream_reset(&stream);
}

/********************************************************************
 * @brief  Przekazuje stronę bibliotece; nowy numer strumienia = nowe nagłówki
 *******************************************************************/
void audioFilesPlayerDecoderOggContainer::usePage(ogg_page *pPage) {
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
 * @brief  Następny pakiet. Kolejność: pakiet -> strona -> nowe dane
 *
 * @param  [pPacket] [ogg_packet*] ważny do następnego wywołania
 *
 * @return [bool] false - zabrakło danych, wołać znowu z nowymi
 *******************************************************************/
bool audioFilesPlayerDecoderOggContainer::nextPacket(ogg_packet *pPacket) {
	while (true) {
		const int packetResult = ogg_stream_packetout(&stream, pPacket);
		if (packetResult > 0) {
			return true;
		}
		if (packetResult < 0) {	//przerwa w danych, grać od następnego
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
			return false;
		}
		(void) ogg_sync_wrote(&sync, (long) readInput(pBuffer, count));
	}
}

#endif /* __has_include */
