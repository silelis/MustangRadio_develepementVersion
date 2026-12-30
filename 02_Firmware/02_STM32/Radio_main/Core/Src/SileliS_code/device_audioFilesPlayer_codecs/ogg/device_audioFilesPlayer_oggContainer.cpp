/*
 * device_audioFilesPlayer_oggContainer.cpp
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Pojemnik OGG: strony i pakiety, biblioteka libogg (licencja BSD). Kodek
 * (Vorbis, Opus, Speex) dziedziczy po tej klasie i dostaje gotowe pakiety.
 *
 * SKOKI: strona OGG trwa zwykle ok. 1 s, a bitrate jest zmienny, więc miejsca
 * wyliczonego z bajtów nie da się użyć. Każda strona ma zapisany czas swojego
 * końca (granulepos). Strona jest szukana połowieniem pliku, a próbki od jej
 * początku do miejsca skoku dekodowane po cichu - skok trafia co do próbki.
 *
 * NAGŁÓWKI: opis, komentarze (bywa w nich okładka, nawet kilka MB) i w Vorbis
 * tabele dekodera. Komentarze są pomijane.
 *
 * PLIK SKLEJONY Z KILKU (np. nagrane radio internetowe): każda część ma własny
 * numer strumienia, własny czas i nagłówki, także inną częstotliwość. Granice
 * części są szukane raz, przy otwieraniu pliku (pLinks).
 */

#include <SileliS_code/device_audioFilesPlayer_codecs/ogg/device_audioFilesPlayer_oggContainer.h>

#if __has_include("../../../../../Middlewares/Third_Party/libogg/include/ogg/ogg.h")	//brak biblioteki na dysku = plik pusty

#pragma GCC optimize ("O2")	//także w Debug (-O0): bez optymalizacji dekodowanie może nie nadążyć za graniem

#include <stdlib.h>
#include <string.h>

audioFilesPlayerDecoderOggContainer::audioFilesPlayerDecoderOggContainer(uint32_t headerCount) :
		headerCount(headerCount), sync { }, stream { }, readOffset(0), scanOffset(0), serials { }, serialCount(0), pLinks(nullptr), linkCount(0), activeLink(MAX_LINKS), linkPosition(0),
		skipSamples(0), isLastPage(false) {
	(void) ogg_sync_init(&sync);
	(void) ogg_stream_init(&stream, 0);
}

audioFilesPlayerDecoderOggContainer::~audioFilesPlayerDecoderOggContainer(void) {
	free(pLinks);
	(void) ogg_stream_clear(&stream);
	(void) ogg_sync_clear(&sync);
}

/********************************************************************
 * @brief  Znajduje wszystkie części pliku i ich długości
 *******************************************************************/
void audioFilesPlayerDecoderOggContainer::openFile(void) {
	uint64_t lastPage = 0;
	uint32_t lastSerial = 0;
	uint64_t start = file.getAudioStart();
	const uint64_t fileEnd = file.getSize();
	if (!file.isOpen() || !findLastPage(start, fileEnd, nullptr, &lastPage, &lastSerial, nullptr)) {
		return;
	}
	uint64_t allSamples = 0;
	while ((start < fileEnd) && (linkCount < MAX_LINKS)) {
		link_t link = { };
		activeLink = MAX_LINKS;	//kodek dostaje nagłówki innej części
		if (!openHeaders(start, &link)) {
			break;
		}
		link.end = isKnownSerial(lastSerial) ? fileEnd : findLinkEnd(link.dataStart, lastPage);
		start = link.end;
		uint64_t lastGranule = 0;
		if (!getStartGranule(link, link.dataStart, &link.firstGranule) || !findLastPage(link.dataStart, link.end, &link.serial, nullptr, nullptr, &lastGranule)) {
			continue;	//część bez dźwięku
		}
		link.firstGranule += getStartSkip();
		if (lastGranule <= link.firstGranule) {
			continue;
		}
		link.samples = lastGranule - link.firstGranule;
		link_t *pBigger = (link_t*) realloc(pLinks, (linkCount + 1) * sizeof(link_t));
		if (pBigger == nullptr) {
			break;
		}
		pLinks = pBigger;
		activeLink = linkCount;
		pLinks[linkCount++] = link;
		allSamples += link.samples;
	}
	totalSamples = allSamples;
}

void audioFilesPlayerDecoderOggContainer::setPosition(uint64_t offset) {
	(void) ogg_sync_reset(&sync);
	readOffset = offset;
	scanOffset = offset;
}

/********************************************************************
 * @brief  Następna cała strona (napis OggS i zgodna suma kontrolna)
 *
 * @param  [pPage] [ogg_page*] ważna do następnego wywołania
 * @param  [pOffset] [uint64_t*] miejsce strony w pliku
 * @param  [limit] [uint64_t] strona musi zaczynać się przed tym miejscem
 *
 * @return [bool] false - nie ma takiej strony
 *******************************************************************/
bool audioFilesPlayerDecoderOggContainer::nextPage(ogg_page *pPage, uint64_t *pOffset, uint64_t limit) {
	while (scanOffset < limit) {
		const long result = ogg_sync_pageseek(&sync, pPage);
		if (result > 0) {
			*pOffset = scanOffset;
			scanOffset += (uint64_t) result;
			return true;
		}
		if (result < 0) {	//pominięto śmieci
			scanOffset += (uint64_t) -result;
			continue;
		}
		char *pBuffer = ogg_sync_buffer(&sync, (long) READ_SIZE);
		const size_t count = (pBuffer != nullptr) ? file.read(readOffset, pBuffer, READ_SIZE) : 0;
		if (count == 0) {
			return false;
		}
		(void) ogg_sync_wrote(&sync, (long) count);
		readOffset += count;
	}
	return false;
}

/********************************************************************
 * @brief  Następny pakiet dźwięku bieżącej części
 *
 * @param  [pPacket] [ogg_packet*] ważny do następnego wywołania
 *
 * @return [bool] false - koniec części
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
		uint64_t offset;
		if (!nextPage(&page, &offset, pLinks[activeLink].end)) {
			return false;
		}
		if ((uint32_t) ogg_page_serialno(&page) == pLinks[activeLink].serial) {
			(void) ogg_stream_pagein(&stream, &page);
			isLastPage = ogg_page_eos(&page) != 0;
		}
	}
}

bool audioFilesPlayerDecoderOggContainer::isKnownSerial(uint32_t serial) const {
	for (size_t i = 0; i < serialCount; i++) {
		if (serials[i] == serial) {
			return true;
		}
	}
	return false;
}

/********************************************************************
 * @brief  Szuka od podanego miejsca nagłówków strumienia i uruchamia kodek
 *
 * Idzie po nagłówkach stron (27 B + tabela długości), treść stron omija -
 * czyta tylko pakiet 1 (opis) i pakiet 3 (tabele Vorbis).
 *
 * @param  [start] [uint64_t] początek strony
 * @param  [pLink] [link_t*] wpisuje start, dataStart i serial
 *
 * @return [bool] false - nie ma takiego strumienia albo jest uszkodzony
 *******************************************************************/
bool audioFilesPlayerDecoderOggContainer::openHeaders(uint64_t start, link_t *pLink) {
	uint8_t page[27 + 255];
	uint8_t id[MAX_ID_SIZE];
	size_t idSize = 0;
	uint8_t *pSetup = nullptr;
	size_t setupSize = 0;
	uint32_t packet = 0;	//numer pakietu w strumieniu, liczony od 0
	bool isFound = false;
	bool isOk = false;
	bool isPreviousFirst = false;	//poprzednia strona też zaczynała strumień
	uint64_t position = start;
	while ((packet < headerCount) && (file.read(position, page, 27) == 27) && (memcmp(page, "OggS", 4) == 0) && (file.read(position + 27, &page[27], page[26]) == page[26])) {
		const uint64_t pagePosition = position;
		uint64_t dataPosition = position + 27 + page[26];
		size_t bodySize = 0;
		for (size_t i = 0; i < page[26]; i++) {
			bodySize += page[27 + i];
		}
		position = dataPosition + bodySize;
		const uint32_t pageSerial = (uint32_t) page[14] | ((uint32_t) page[15] << 8) | ((uint32_t) page[16] << 16) | ((uint32_t) page[17] << 24);
		const bool isFirst = (page[5] & 0x02) != 0;	//pierwsza strona strumienia; w jednej części wszystkie takie są na początku
		if (isFirst) {
			if (!isPreviousFirst) {
				if (isFound) {	//już następna część, a nagłówki niepełne
					break;
				}
				serialCount = 0;
				pLink->start = pagePosition;
			}
			if (serialCount < MAX_SERIALS) {
				serials[serialCount++] = pageSerial;
			}
		}
		isPreviousFirst = isFirst;
		if (!isFound) {
			if (isFirst && (bodySize <= sizeof(id)) && (file.read(dataPosition, id, bodySize) == bodySize) && isIdPacket(id, bodySize)) {
				isFound = true;
				pLink->serial = pageSerial;
				idSize = bodySize;
				packet = 1;
			}
			continue;
		}
		if (pageSerial != pLink->serial) {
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
	pLink->dataStart = position;	//dźwięk zaczyna się od nowej strony - tak każe opis formatu
	return isOk;
}

/********************************************************************
 * @brief  Szuka od końca ostatniej strony, w coraz większych kawałkach
 *
 * @param  [pSerial] [const uint32_t*] tylko ten strumień i tylko strona z
 * 			czasem; nullptr - dowolna strona
 * @param  [pOffset, pFoundSerial, pGranule] wynik; nullptr - niepotrzebne
 *
 * @return [bool] false - nie ma takiej strony
 *******************************************************************/
bool audioFilesPlayerDecoderOggContainer::findLastPage(uint64_t from, uint64_t to, const uint32_t *pSerial, uint64_t *pOffset, uint32_t *pFoundSerial, uint64_t *pGranule) {
	bool isFound = false;
	uint64_t end = to;
	for (uint64_t size = 16384; !isFound && (end > from); size *= 2) {
		const uint64_t begin = (end - from > size) ? (end - size) : from;
		ogg_page page;
		uint64_t offset;
		setPosition(begin);
		while (nextPage(&page, &offset, end)) {
			const uint32_t serial = (uint32_t) ogg_page_serialno(&page);
			const ogg_int64_t granule = ogg_page_granulepos(&page);
			if ((pSerial != nullptr) && ((serial != *pSerial) || (granule < 0))) {
				continue;
			}
			isFound = true;
			if (pOffset != nullptr) {
				*pOffset = offset;
			}
			if (pFoundSerial != nullptr) {
				*pFoundSerial = serial;
			}
			if (pGranule != nullptr) {
				*pGranule = (uint64_t) granule;
			}
		}
		end = begin;
	}
	return isFound;
}

/********************************************************************
 * @brief  Koniec części = pierwsza strona z obcym numerem strumienia
 *
 * @param  [from] [uint64_t] początek dźwięku tej części
 * @param  [foreignPage] [uint64_t] strona, która na pewno do niej nie należy
 *******************************************************************/
uint64_t audioFilesPlayerDecoderOggContainer::findLinkEnd(uint64_t from, uint64_t foreignPage) {
	uint64_t end = foreignPage;	//do tego miejsca jest jeszcze coś do sprawdzenia
	while (from < end) {
		const uint64_t middle = (end - from > READ_SIZE * 2) ? (from + (end - from) / 2) : from;
		ogg_page page;
		uint64_t offset;
		setPosition(middle);
		if (!nextPage(&page, &offset, end)) {
			end = middle;
		} else if (isKnownSerial((uint32_t) ogg_page_serialno(&page))) {
			from = scanOffset;
		} else {
			foreignPage = offset;
			end = middle;
		}
	}
	return foreignPage;
}

/********************************************************************
 * @brief  Strona, od której zacząć dekodowanie, żeby trafić w podany czas
 *
 * @return [uint64_t] miejsce w pliku: koniec ostatniej strony z czasem nie
 * 			późniejszym niż granule
 *******************************************************************/
uint64_t audioFilesPlayerDecoderOggContainer::findPage(const link_t &link, uint64_t granule) {
	uint64_t from = link.dataStart;
	uint64_t end = link.end;
	uint64_t fromGranule = link.firstGranule - getStartSkip();
	uint64_t endGranule = link.firstGranule + link.samples;
	for (uint32_t step = 0; from < end; step++) {
		uint64_t middle = from + (end - from) / 2;
		if ((step < MAX_GUESSES) && (granule >= fromGranule) && (granule < endGranule)) {	//miejsce wyliczone z czasu, z zapasem jednej strony
			middle = from + (uint64_t) ((double) (end - from) * (double) (granule - fromGranule) / (double) (endGranule - fromGranule));
			middle = (middle > from + PAGE_RESERVE) ? (middle - PAGE_RESERVE) : from;
		}
		if ((end - from <= READ_SIZE * 2) || (middle - from <= PAGE_RESERVE)) {	//już blisko: strona po stronie
			middle = from;
		}
		ogg_page page;
		uint64_t offset;
		bool isBefore = false;
		if (scanOffset != middle) {
			setPosition(middle);
		}
		while (nextPage(&page, &offset, end)) {
			const ogg_int64_t pageGranule = ogg_page_granulepos(&page);
			if (((uint32_t) ogg_page_serialno(&page) == link.serial) && (pageGranule >= 0)) {	//-1 = na tej stronie nie kończy się żaden pakiet
				isBefore = (uint64_t) pageGranule <= granule;
				(isBefore ? fromGranule : endGranule) = (uint64_t) pageGranule;
				break;
			}
		}
		if (isBefore) {
			from = scanOffset;
		} else {
			end = middle;
		}
	}
	return from;
}

/********************************************************************
 * @brief  Czas pierwszej próbki, którą dekoder odda, zaczynając od tej strony
 *
 * Strona ma zapisany tylko czas swojego końca, więc trzeba odjąć długość
 * pakietów, które się na niej kończą.
 *
 * @return [bool] false - dalej nie ma już dźwięku
 *******************************************************************/
bool audioFilesPlayerDecoderOggContainer::getStartGranule(const link_t &link, uint64_t offset, uint64_t *pGranule) {
	ogg_page page;
	uint64_t pageOffset;
	uint64_t samples = 0;
	bool isFirst = true;
	setPosition(offset);
	(void) ogg_stream_reset_serialno(&stream, (int) link.serial);
	while (nextPage(&page, &pageOffset, link.end)) {
		if ((uint32_t) ogg_page_serialno(&page) != link.serial) {
			continue;
		}
		(void) ogg_stream_pagein(&stream, &page);
		ogg_packet packet;
		int result;
		while ((result = ogg_stream_packetout(&stream, &packet)) != 0) {
			if (result > 0) {
				samples += getPacketSamples(&packet, isFirst);
				isFirst = false;
			}
		}
		const ogg_int64_t granule = ogg_page_granulepos(&page);
		if (!isFirst && (granule >= 0)) {
			const bool isOnlyPage = (offset == link.dataStart) && (ogg_page_eos(&page) != 0);	//czas ostatniej strony bywa skrócony
			*pGranule = (!isOnlyPage && ((uint64_t) granule > samples)) ? ((uint64_t) granule - samples) : 0;
			return true;
		}
	}
	return false;
}

/********************************************************************
 * @brief  Ustawia dekoder w podanej części
 *
 * @param  [index] [size_t] numer części
 * @param  [sample] [uint64_t] próbka, liczona od początku części
 *******************************************************************/
bool audioFilesPlayerDecoderOggContainer::startLink(size_t index, uint64_t sample) {
	const link_t &link = pLinks[index];
	if (index != activeLink) {
		link_t opened = { };
		activeLink = MAX_LINKS;
		if (!openHeaders(link.start, &opened)) {
			return false;
		}
		activeLink = index;
	}
	const uint64_t target = link.firstGranule + sample;
	const uint64_t offset = ((sample > 0) && (target > getPreroll())) ? findPage(link, target - getPreroll()) : link.dataStart;
	uint64_t startGranule = link.firstGranule - getStartSkip();	//na początku części znany od otwarcia pliku
	if ((offset != link.dataStart) && !getStartGranule(link, offset, &startGranule)) {
		return false;
	}
	setPosition(offset);
	(void) ogg_stream_reset_serialno(&stream, (int) link.serial);
	restartCodec();
	skipSamples = (target > startGranule) ? (target - startGranule) : 0;
	linkPosition = sample;
	isLastPage = false;
	return true;
}

bool audioFilesPlayerDecoderOggContainer::seekTo(uint64_t sample) {
	size_t index = 0;
	while ((index + 1 < linkCount) && (sample >= pLinks[index].samples)) {
		sample -= pLinks[index].samples;
		index++;
	}
	return startLink(index, sample);
}

size_t audioFilesPlayerDecoderOggContainer::decodePart(int16_t *pPcm, size_t maxSamples) {
	size_t done = 0;
	while ((activeLink < linkCount) && (maxSamples - done >= getMinPcmSpace())) {
		int16_t *pOut = &pPcm[done * channels];
		size_t samples = takePcm(pOut, maxSamples - done);
		if (samples > 0) {
			const size_t skipped = (skipSamples < samples) ? (size_t) skipSamples : samples;
			skipSamples -= skipped;
			samples -= skipped;
			if ((skipped > 0) && (samples > 0)) {
				memmove(pOut, &pOut[skipped * channels], samples * channels * sizeof(int16_t));
			}
			const uint64_t left = (pLinks[activeLink].samples > linkPosition) ? (pLinks[activeLink].samples - linkPosition) : 0;
			if (isLastPage && (samples > left)) {	//ostatni pakiet jest dopełniony ciszą
				samples = (size_t) left;
			}
			linkPosition += samples;
			done += samples;
			continue;
		}
		ogg_packet packet;
		if (nextPacket(&packet)) {
			usePacket(&packet);
			continue;
		}
		if ((done > 0) || (activeLink + 1 >= linkCount) || !startLink(activeLink + 1, 0)) {	//następna część może mieć inną częstotliwość - dopiero w nowym kawałku
			break;
		}
	}
	return done;
}

#endif /* __has_include */
