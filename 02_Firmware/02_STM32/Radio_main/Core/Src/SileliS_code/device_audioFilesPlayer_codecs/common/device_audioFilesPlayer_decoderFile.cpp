/*
 * device_audioFilesPlayer_decoderFile.cpp
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Drugi uchwyt do granego pliku, tylko do odczytu nagłówków i tabel.
 *
 * PO CO: odtwarzacz podaje dekoderowi dane po kolei, a po wznowieniu albo
 * przewinięciu od środka pliku. Częstotliwość, liczba kanałów czy tabele
 * M4A są gdzie indziej - dekoder czyta je sam, a odtwarzacz nic o tym nie wie.
 *
 * KARTA: każde wywołanie FatFs między lockIo() a unlockIo(), jak w fatfsMedia.
 * Błąd odczytu nie jest zgłaszany - ten sam błąd zaraz zobaczy fileReadTask.
 */

#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderFile.h>
#include <SileliS_code/menu_radioMegaStruct.h>
#include "fatfs.h"	//SDPath
#include <assert.h>
#include <string.h>

extern radioMegaStruct radioStruct;	//tasksFunctions.cpp

//Jeden na radio: gra tylko jeden plik naraz. BEZ CACHE: DMA karty pisze sektory do bufora w FIL (jak audioFileMemory w device_fatfs.cpp).
DMA_NOCACHE static FIL headerFileMemory;
DMA_NOCACHE alignas(32) static uint8_t readBuffer[audioFilesPlayerDecoderFile::READ_BUFFER_SIZE];	//używać tylko w read()
static bool isHeaderFileUsed = false;

/********************************************************************
 * @brief  Nośnik, z którego pochodzi grany plik (po literze dysku)
 *******************************************************************/
static fatfsMedia *getPlayingDevice(void) {
	const char *pPath = radioStruct.audioDevices.mp3Player.nowPlaying.filePath;
	return fatfsMedia::getDevice((pPath[0] == SDPath[0]) ? fatfsMedia::MEDIA_SD : fatfsMedia::MEDIA_USB);
}

/********************************************************************
 * @brief  Otwiera grany plik i omija znaczniki ID3v2
 *
 * @note   Po nieudanym otwarciu isOpen() = false, a read() zwraca 0.
 *******************************************************************/
audioFilesPlayerDecoderFile::audioFilesPlayerDecoderFile(void) :
		isFileOpen(false), fileSize(0), audioStart(0), bufferOffset(0), bufferFill(0) {
	assert(!isHeaderFileUsed);	//drugi obiekt naraz zniszczyłby uchwyt pierwszego
	fatfsMedia *pDevice = getPlayingDevice();
	if ((pDevice == nullptr) || (pDevice->getState() != fatfsMedia::MEDIA_STATE_SCANNED) || !pDevice->lockIo()) {
		return;
	}
	isFileOpen = f_open(&headerFileMemory, radioStruct.audioDevices.mp3Player.nowPlaying.filePath, FA_READ) == FR_OK;
	pDevice->unlockIo();
	if (isFileOpen) {
		isHeaderFileUsed = true;
		fileSize = f_size(&headerFileMemory);
		findAudioStart();
	}
}

/********************************************************************
 * @brief  Zamyka plik
 *
 * @note   Po wyjęciu nośnika f_close() zwróci błąd - bez skutków, plik
 * 			jest tylko do odczytu.
 *******************************************************************/
audioFilesPlayerDecoderFile::~audioFilesPlayerDecoderFile(void) {
	if (!isFileOpen) {
		return;
	}
	fatfsMedia *pDevice = getPlayingDevice();
	if ((pDevice != nullptr) && pDevice->lockIo()) {
		(void) f_close(&headerFileMemory);
		pDevice->unlockIo();
	}
	isHeaderFileUsed = false;
}

/********************************************************************
 * @brief  Czyta dane z dowolnego miejsca pliku
 *
 * PO CO własny bufor: całe sektory FatFs czyta przez DMA wprost do podanej
 * pamięci, a pBuffer nie musi być wyrównany ani bez cache. Do readBuffer idzie
 * naraz 8 sektorów - dużo szybciej niż po jednym przez bufor w FIL.
 *
 * @param  [offset] [uint64_t] od początku pliku [B]
 * @param  [pBuffer] [void*] wynik; dowolna pamięć
 * @param  [size] [size_t] ile bajtów
 *
 * @return [size_t] ile przeczytano; mniej niż size - koniec pliku albo błąd
 *******************************************************************/
size_t audioFilesPlayerDecoderFile::read(uint64_t offset, void *pBuffer, size_t size) {
	uint8_t *pOut = static_cast<uint8_t*>(pBuffer);
	size_t done = 0;
	fatfsMedia *pDevice = getPlayingDevice();
	while (isFileOpen && (done < size) && (offset < fileSize)) {
		const size_t place = (size_t) (offset % READ_BUFFER_SIZE);
		if ((offset - place != bufferOffset) || (place >= bufferFill)) {	//tego kawałka pliku nie ma w buforze
			UINT bytesRead = 0;
			bufferFill = 0;
			bufferOffset = offset - place;
			if (!pDevice->lockIo()) {
				break;
			}
			FRESULT result = (f_tell(&headerFileMemory) == bufferOffset) ? FR_OK : f_lseek(&headerFileMemory, bufferOffset);
			if (result == FR_OK) {
				result = f_read(&headerFileMemory, readBuffer, READ_BUFFER_SIZE, &bytesRead);
			}
			pDevice->unlockIo();
			if ((result != FR_OK) || (bytesRead <= place)) {
				break;
			}
			bufferFill = bytesRead;
		}
		const size_t part = ((size - done) < (bufferFill - place)) ? (size - done) : (bufferFill - place);
		memcpy(&pOut[done], &readBuffer[place], part);
		done += part;
		offset += part;
	}
	return done;
}

/********************************************************************
 * @brief  Miejsce w utworze, od którego gra (albo zaraz zagra) odtwarzacz
 *
 * @note   Odtwarzacz ustawia je przy wznowieniu i przewijaniu przed
 * 			następnym decodeFrame(), ale już PO reset() - czytać dopiero w
 * 			decodeFrame().
 *******************************************************************/
uint32_t audioFilesPlayerDecoderFile::getPlayedSamples(void) {
	return radioStruct.audioDevices.mp3Player.nowPlaying.playedSamples;
}

/********************************************************************
 * @brief  Ustawia audioStart za znacznikami ID3v2 - tak samo jak
 * 			audioFilesPlayer::skipId3Tag()
 *******************************************************************/
void audioFilesPlayerDecoderFile::findAudioStart(void) {
	uint8_t header[10];
	while ((read(audioStart, header, sizeof(header)) == sizeof(header)) && (memcmp(header, "ID3", 3) == 0)) {
		audioStart += sizeof(header) + (((uint32_t) (header[6] & 0x7F) << 21) | ((uint32_t) (header[7] & 0x7F) << 14) | ((uint32_t) (header[8] & 0x7F) << 7)
				| (uint32_t) (header[9] & 0x7F)) + ((header[5] & 0x10) ? sizeof(header) : 0);
	}
}
