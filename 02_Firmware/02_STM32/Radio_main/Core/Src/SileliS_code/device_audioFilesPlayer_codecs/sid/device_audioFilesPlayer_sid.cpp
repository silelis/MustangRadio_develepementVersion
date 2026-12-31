/*
 * device_audioFilesPlayer_sid.cpp
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank
 *
 * Dekoder SID (.sid) - muzyka z Commodore 64. Licencja biblioteki: wolno
 * wszystko - patrz device_audioFilesPlayer_sidLibrary.c.
 *
 * PLIK SID to program dla procesora C64. Biblioteka udaje procesor i układ
 * dźwiękowy SID (do 3 naraz, dźwięk mono). Gra domyślny utwór z pliku.
 *
 * KONIEC UTWORU: programy grają bez końca, a czas nie jest zapisany w pliku,
 * dlatego po PLAY_SECONDS rusza następny plik.
 */

#include <SileliS_code/device_audioFilesPlayer_codecs/sid/device_audioFilesPlayer_sid.h>

#ifdef AUDIO_CODEC_SID

#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderMemory.h>
#include <string.h>

audioFilesPlayerDecoderSid::audioFilesPlayerDecoderSid(void) {
	if (!file.isOpen() || !openFile()) {
		return;
	}
	void *pMemory;
	size_t size;
	for (size_t i = 0; sidLibraryGetState(i, &pMemory, &size); i++) {
		(void) addState(pMemory, size);	//4 kawałki, zawsze się mieszczą
	}
	(void) startPlaying(SID_SAMPLE_RATE, 1, (uint64_t) PLAY_SECONDS * SID_SAMPLE_RATE);
}

/********************************************************************
 * @brief  Sprawdza nagłówek i uruchamia program w bibliotece
 *
 * Nagłówek wersji 1 jest o 6 B krótszy; biblioteka czytałaby te pola z
 * programu, więc dostaje nagłówek uzupełniony zerami.
 *
 * @return [bool] false - zły plik, nieobsługiwany rodzaj albo brak pamięci
 *******************************************************************/
bool audioFilesPlayerDecoderSid::openFile(void) {
	static constexpr size_t C64_MEMORY = 0x10000;
	static constexpr size_t ADDRESS_SIZE = 2;						//adres programu w C64, gdy nie ma go w nagłówku
	uint8_t header[SID_HEADER_SIZE] = { };
	const uint64_t start = file.getAudioStart();
	if (file.read(start, header, sizeof(header)) < sizeof(header)) {
		return false;
	}
	const size_t headerSize = ((size_t) header[6] << 8) | header[7];
	if (((memcmp(header, "PSID", 4) != 0) && (memcmp(header, "RSID", 4) != 0)) || ((headerSize != SID_HEADER_SIZE) && (headerSize != SID_HEADER_SIZE - 6))) {
		return false;
	}
	memset(&header[headerSize], 0, sizeof(header) - headerSize);
	header[7] = SID_HEADER_SIZE;
	const bool isRsid = header[0] == 'R';
	if ((header[0x77] & 0x01) || (isRsid && (header[0x77] & 0x02))) {	//nuty Sidplayera bez programu albo program w BASIC-u: biblioteka ich nie gra
		return false;
	}
	const uint64_t dataSize = file.getSize() - start - headerSize;
	if ((dataSize <= ADDRESS_SIZE) || (dataSize > C64_MEMORY + ADDRESS_SIZE)) {
		return false;
	}
	uint8_t *pFile = static_cast<uint8_t*>(decoderMemoryAlloc(SID_HEADER_SIZE + (size_t) dataSize));
	if (pFile == nullptr) {
		return false;
	}
	bool isOk = file.read(start + headerSize, &pFile[SID_HEADER_SIZE], (size_t) dataSize) == dataSize;
	const bool isAddressInData = (header[8] == 0) && (header[9] == 0);
	const size_t address = isAddressInData ? (((size_t) pFile[SID_HEADER_SIZE + 1] << 8) | pFile[SID_HEADER_SIZE]) : (((size_t) header[8] << 8) | header[9]);
	if ((header[0x0A] == 0) && (header[0x0B] == 0)) {	//start programu = jego początek
		header[0x0A] = (uint8_t) (address >> 8);
		header[0x0B] = (uint8_t) address;
	}
	memcpy(pFile, header, sizeof(header));
	isOk = isOk && (address + dataSize - (isAddressInData ? ADDRESS_SIZE : 0) <= C64_MEMORY) && sidLibraryOpen(pFile, SID_HEADER_SIZE + (size_t) dataSize);
	decoderMemoryFree(pFile);
	return isOk;
}

#endif /* AUDIO_CODEC_SID */
