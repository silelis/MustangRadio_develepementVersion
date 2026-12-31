/*
 * device_audioFilesPlayer_decoderEmulator.cpp
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank
 *
 * Wspólna część dekoderów, które udają dawny komputer albo konsolę.
 *
 * PRZEWIJANIE: emulatora nie da się cofnąć. Co SNAPSHOT_SECONDS klasa zapisuje
 * jego stan, a skok to powrót do najbliższego wcześniejszego zapisu i dogranie
 * reszty bez dźwięku. Zapis obejmuje tylko strony pamięci zmienione od początku
 * utworu - zwykle kilka KB zamiast kilkuset. Wskaźniki w bibliotece zostają
 * ważne, bo pamięć wraca pod te same adresy. Gdy zapisów jest za dużo, co
 * drugi jest usuwany: skok w tył trwa wtedy dłużej.
 *
 * KONIEC UTWORU: po czasie podanym przez kodek albo po MAX_SILENCE_SECONDS
 * ciszy (krótka melodia, po której program konsoli już nic nie gra).
 */

#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderEmulator.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderMemory.h>
#include <string.h>

#pragma GCC optimize ("O2")	//także w Debug (-O0)

struct audioFilesPlayerDecoderEmulator::snapshot_t {
	uint64_t sample;												//próbka, od której gra ten stan
	size_t pageCount;
	struct page_t {
		uint16_t region;
		uint16_t number;
		uint8_t data[PAGE_SIZE];
	} pages[];
};

//słowami, nie memcmp(): w newlib-nano porównuje po bajcie, a RAM bez cache jest wolny
static bool isEqual(const uint8_t *pFirst, const uint8_t *pSecond, size_t size) {
	size_t i = 0;
	for (; i + sizeof(uint32_t) <= size; i += sizeof(uint32_t)) {
		uint32_t first, second;
		memcpy(&first, &pFirst[i], sizeof(first));
		memcpy(&second, &pSecond[i], sizeof(second));
		if (first != second) {
			return false;
		}
	}
	return memcmp(&pFirst[i], &pSecond[i], size - i) == 0;
}

audioFilesPlayerDecoderEmulator::audioFilesPlayerDecoderEmulator(void) :
		regions { }, regionCount(0), pSnapshots { }, snapshotBytes(0), snapshotSamples(0), nextSample(0), silentSamples(0) {
}

audioFilesPlayerDecoderEmulator::~audioFilesPlayerDecoderEmulator(void) {
	decoderMemoryFreeAll();	//emulator, kopie i wszystkie zapisy stanu
}

/********************************************************************
 * @brief  Dopisuje kawałek pamięci do stanu emulatora
 *
 * @return [bool] false - za dużo kawałków albo kawałek za duży
 *******************************************************************/
bool audioFilesPlayerDecoderEmulator::addState(void *pMemory, size_t size) {
	if ((regionCount >= MAX_REGIONS) || (size > PAGE_SIZE * UINT16_MAX)) {
		return false;
	}
	regions[regionCount++] = { static_cast<uint8_t*>(pMemory), nullptr, size };
	return true;
}

/********************************************************************
 * @brief  Zapamiętuje początek utworu; od teraz pliku można słuchać
 *
 * @param  [hz] [uint32_t] częstotliwość próbkowania
 * @param  [channelCount] [uint8_t] 1 albo 2
 * @param  [samples] [uint64_t] czas utworu w próbkach na kanał
 *
 * @return [bool] false - brak pamięci
 *******************************************************************/
bool audioFilesPlayerDecoderEmulator::startPlaying(uint32_t hz, uint8_t channelCount, uint64_t samples) {
	syncState();
	for (size_t i = 0; i < regionCount; i++) {
		regions[i].pStart = static_cast<uint8_t*>(decoderMemoryAlloc(regions[i].size));
		if (regions[i].pStart == nullptr) {
			return false;
		}
		memcpy(regions[i].pStart, regions[i].pMemory, regions[i].size);
	}
	snapshotSamples = (uint64_t) SNAPSHOT_SECONDS * hz;
	sampleRate = hz;
	channels = channelCount;
	totalSamples = samples;
	setPcmSize();
	return true;
}

audioFilesPlayerDecoderEmulator::snapshot_t *audioFilesPlayerDecoderEmulator::saveState(void) {
	syncState();
	size_t changed = 0;
	for (size_t i = 0; i < regionCount; i++) {
		for (size_t start = 0; start < regions[i].size; start += PAGE_SIZE) {
			const size_t left = regions[i].size - start;
			changed += !isEqual(&regions[i].pMemory[start], &regions[i].pStart[start], (left < PAGE_SIZE) ? left : PAGE_SIZE);
		}
	}
	snapshot_t *pSnapshot = static_cast<snapshot_t*>(decoderMemoryAlloc(sizeof(snapshot_t) + changed * sizeof(snapshot_t::page_t)));
	if (pSnapshot == nullptr) {
		return nullptr;
	}
	snapshotBytes += changed * sizeof(snapshot_t::page_t);
	pSnapshot->sample = nextSample;
	pSnapshot->pageCount = 0;
	for (size_t i = 0; i < regionCount; i++) {
		for (size_t start = 0; start < regions[i].size; start += PAGE_SIZE) {
			const size_t left = regions[i].size - start;
			const size_t size = (left < PAGE_SIZE) ? left : PAGE_SIZE;
			if (!isEqual(&regions[i].pMemory[start], &regions[i].pStart[start], size)) {
				snapshot_t::page_t *pPage = &pSnapshot->pages[pSnapshot->pageCount++];
				pPage->region = (uint16_t) i;
				pPage->number = (uint16_t) (start / PAGE_SIZE);
				memcpy(pPage->data, &regions[i].pMemory[start], size);
			}
		}
	}
	return pSnapshot;
}

void audioFilesPlayerDecoderEmulator::restoreState(const snapshot_t *pSnapshot) {
	syncState();
	for (size_t i = 0; i < regionCount; i++) {
		memcpy(regions[i].pMemory, regions[i].pStart, regions[i].size);
	}
	for (size_t i = 0; i < pSnapshot->pageCount; i++) {
		const snapshot_t::page_t *pPage = &pSnapshot->pages[i];
		const region_t *pRegion = &regions[pPage->region];
		const size_t start = pPage->number * PAGE_SIZE;
		const size_t left = pRegion->size - start;
		memcpy(&pRegion->pMemory[start], pPage->data, (left < PAGE_SIZE) ? left : PAGE_SIZE);
	}
	nextSample = pSnapshot->sample;
}

//Usuwa co drugi zapis stanu i podwaja odstęp między nimi
void audioFilesPlayerDecoderEmulator::thinSnapshots(void) {
	for (size_t i = 0; i < MAX_SNAPSHOTS; i++) {
		if (((i % 2) != 0) && (pSnapshots[i] != nullptr)) {
			snapshotBytes -= pSnapshots[i]->pageCount * sizeof(snapshot_t::page_t);
			decoderMemoryFree(pSnapshots[i]);
		}
	}
	for (size_t i = 0; i < MAX_SNAPSHOTS; i++) {
		pSnapshots[i] = (i < MAX_SNAPSHOTS / 2) ? pSnapshots[2 * i] : nullptr;
	}
	snapshotSamples *= 2;
}

bool audioFilesPlayerDecoderEmulator::seekTo(uint64_t sample) {
	if (sample == nextSample) {
		return true;
	}
	silentSamples = 0;
	size_t i = (size_t) (sample / snapshotSamples);
	while ((i > 0) && ((i >= MAX_SNAPSHOTS) || (pSnapshots[i] == nullptr) || (pSnapshots[i]->sample > sample))) {
		i--;
	}
	if ((sample < nextSample) || ((pSnapshots[i] != nullptr) && (pSnapshots[i]->sample > nextSample))) {	//inaczej bliżej jest stąd, gdzie gra
		if (pSnapshots[i] == nullptr) {
			return false;	//i = 0: na pierwszy zapis zabrakło pamięci
		}
		restoreState(pSnapshots[i]);
	}
	int16_t unused[128];
	while (nextSample < sample) {
		const size_t count = sizeof(unused) / sizeof(int16_t) / channels;
		const uint64_t left = sample - nextSample;
		play(unused, (left < count) ? (size_t) left : count);
	}
	return true;
}

//Następne próbki i po drodze zapisy stanu
void audioFilesPlayerDecoderEmulator::play(int16_t *pPcm, size_t samples) {
	size_t done = 0;
	while (done < samples) {
		while (nextSample / snapshotSamples >= MAX_SNAPSHOTS) {
			thinSnapshots();
		}
		const uint64_t place = nextSample % snapshotSamples;
		const size_t i = (size_t) (nextSample / snapshotSamples);
		const bool isSnapshot = (place == 0) && (pSnapshots[i] == nullptr);
		const uint64_t left = isSnapshot ? getBufferedSamples() : snapshotSamples - place;
		size_t count = (left < samples - done) ? (size_t) left : samples - done;
		if (count > 0) {
			generate(&pPcm[done * channels], count);
			done += count;
			nextSample += count;
		}
		if (isSnapshot) {
			pSnapshots[i] = saveState();	//brak pamięci: przewijanie zacznie od wcześniejszego zapisu
			if ((pSnapshots[i] == nullptr) && (count == 0)) {	//grać dalej, nie próbować w kółko
				count = samples - done;
				generate(&pPcm[done * channels], count);
				done += count;
				nextSample += count;
			}
			if (snapshotBytes > MAX_SNAPSHOT_BYTES) {
				thinSnapshots();
			}
		}
	}
}

size_t audioFilesPlayerDecoderEmulator::decodePart(int16_t *pPcm, size_t maxSamples) {
	if (silentSamples >= (uint64_t) MAX_SILENCE_SECONDS * sampleRate) {
		return 0;
	}
	play(pPcm, maxSamples);
	for (uint8_t channel = 0; channel < channels; channel++) {
		int lowest = pPcm[channel];
		int highest = lowest;
		for (size_t i = channel; i < maxSamples * channels; i += channels) {
			lowest = (pPcm[i] < lowest) ? pPcm[i] : lowest;
			highest = (pPcm[i] > highest) ? pPcm[i] : highest;
		}
		if (highest - lowest > SILENCE_RANGE) {
			silentSamples = 0;
			return maxSamples;
		}
	}
	silentSamples += maxSamples;
	return maxSamples;
}
