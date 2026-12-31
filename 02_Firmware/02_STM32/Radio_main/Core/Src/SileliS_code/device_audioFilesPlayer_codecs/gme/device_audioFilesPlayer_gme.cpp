/*
 * device_audioFilesPlayer_gme.cpp
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank
 *
 * Dekoder muzyki z gier: NSF (NES), SPC (SNES), GBS (Game Boy), VGM i VGZ
 * (Sega). Licencja biblioteki: LGPL 2.1 - patrz
 * device_audioFilesPlayer_gmeLibrary.cpp.
 *
 * W PLIKU jest program gry albo zapis poleceń dla układu dźwiękowego, nie
 * dźwięk. Biblioteka udaje konsolę. Gra domyślny utwór z pliku.
 *
 * KONIEC UTWORU: czas z pliku (SPC, VGM; zapętloną część VGM słychać dwa razy),
 * a gdy go nie ma - PLAY_SECONDS.
 *
 * VGZ to VGM spakowany gzip: trzeba go rozpakować w całości do RAM.
 */

#include <SileliS_code/device_audioFilesPlayer_codecs/gme/device_audioFilesPlayer_gme.h>

#ifdef AUDIO_CODEC_GME

#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderMemory.h>
#include <initializer_list>
#include <string.h>

audioFilesPlayerDecoderGme::audioFilesPlayerDecoderGme(void) {
	if (!file.isOpen()) {
		return;
	}
	size_t size;
	uint8_t *pFile = readFile(&size);
	gmeLibraryInfo_t info;
	if ((pFile == nullptr) || !gmeLibraryOpen(pFile, size, PLAY_SECONDS, &info)) {
		return;
	}
	void *pMemory;
	size_t memorySize;
	for (size_t i = 0; gmeLibraryGetState(i, &pMemory, &memorySize); i++) {
		if (!addState(pMemory, memorySize)) {
			return;
		}
	}
	(void) startPlaying(info.sampleRate, 2, info.samples);
}

/********************************************************************
 * @brief  Czyta cały plik do pamięci utworu, VGZ od razu rozpakowany
 *
 * @param  [pSize] [size_t*] rozmiar danych, bez GME_FILE_PADDING
 *
 * @return [uint8_t*] nullptr - uszkodzony albo za duży plik
 *******************************************************************/
uint8_t *audioFilesPlayerDecoderGme::readFile(size_t *pSize) {
	static constexpr size_t MIN_FILE_SIZE = 32;						//[B]; mniej niż nagłówek najmniejszego formatu
	const uint64_t start = file.getAudioStart();
	const uint64_t size = file.getSize() - start;
	if ((size < MIN_FILE_SIZE) || (size > UINT32_MAX - GME_FILE_PADDING)) {
		return nullptr;
	}
	uint8_t *pData = static_cast<uint8_t*>(decoderMemoryAlloc((size_t) size + GME_FILE_PADDING));
	if ((pData == nullptr) || (file.read(start, pData, (size_t) size) != size)) {
		return nullptr;
	}
	memset(&pData[size], 0, GME_FILE_PADDING);
	*pSize = (size_t) size;
	return ((pData[0] == 0x1F) && (pData[1] == 0x8B)) ? unpackFile(pData, *pSize, pSize) : pData;
}

/********************************************************************
 * @brief  Rozpakowuje plik gzip i zwalnia spakowany
 *
 * @return [uint8_t*] nullptr - uszkodzony plik, w środku nie ma VGM albo
 * 			brak pamięci
 *******************************************************************/
uint8_t *audioFilesPlayerDecoderGme::unpackFile(uint8_t *pPacked, size_t packedSize, size_t *pSize) {
	static constexpr size_t HEADER_SIZE = 10, TRAILER_SIZE = 8;		//[B]
	static constexpr uint8_t FLAG_CRC = 0x02, FLAG_EXTRA = 0x04, FLAG_NAME = 0x08, FLAG_COMMENT = 0x10;
	const size_t end = packedSize - TRAILER_SIZE;
	const uint8_t flags = pPacked[3];
	size_t position = HEADER_SIZE;
	if (flags & FLAG_EXTRA) {
		position += 2 + (pPacked[position] | ((size_t) pPacked[position + 1] << 8));
	}
	for (const uint8_t flag : { FLAG_NAME, FLAG_COMMENT }) {	//teksty zakończone zerem
		if (flags & flag) {
			while ((position < end) && (pPacked[position] != 0)) {
				position++;
			}
			position++;
		}
	}
	if (flags & FLAG_CRC) {
		position += 2;
	}
	uint32_t size;	//na samym końcu pliku; little endian jak STM32
	memcpy(&size, &pPacked[packedSize - sizeof(size)], sizeof(size));
	if ((position >= end) || (size < HEADER_SIZE) || (size > UINT32_MAX - GME_FILE_PADDING)) {
		return nullptr;
	}
	uint8_t *pData = static_cast<uint8_t*>(decoderMemoryAlloc(size + GME_FILE_PADDING));
	if ((pData == nullptr) || !gmeLibraryUnpack(pData, size, &pPacked[position], end - position) || (memcmp(pData, "Vgm ", 4) != 0)) {
		return nullptr;
	}
	memset(&pData[size], 0, GME_FILE_PADDING);
	decoderMemoryFree(pPacked);
	*pSize = size;
	return pData;
}

#endif /* AUDIO_CODEC_GME */
