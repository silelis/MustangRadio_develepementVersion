/*
 * device_audioFilesPlayer_decoderFile.h
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_DECODERFILE_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_DECODERFILE_H_

#include <stddef.h>
#include <stdint.h>

//Drugi, osobny uchwyt do właśnie granego pliku - dla dekoderów, które potrzebują nagłówka albo tabel z dowolnego miejsca pliku
//(także po wznowieniu od środka). Dane dźwięku dekoder dostaje jak zawsze w decodeFrame().
//Opis: device_audioFilesPlayer_decoderFile.cpp.
class audioFilesPlayerDecoderFile {
public:
	static constexpr size_t READ_BUFFER_SIZE = 4096;				//[B]; wielokrotność sektora

	audioFilesPlayerDecoderFile(void);								//otwiera nowPlaying.filePath
	~audioFilesPlayerDecoderFile(void);
	audioFilesPlayerDecoderFile(const audioFilesPlayerDecoderFile&) = delete;
	audioFilesPlayerDecoderFile &operator=(const audioFilesPlayerDecoderFile&) = delete;

	bool isOpen(void) const { return isFileOpen; }
	uint64_t getSize(void) const { return fileSize; }				//[B]
	uint64_t getAudioStart(void) const { return audioStart; }		//pierwszy bajt za znacznikami ID3v2 - stąd zaczyna odtwarzacz
	size_t read(uint64_t offset, void *pBuffer, size_t size);		//zwraca ile przeczytano; mniej = koniec pliku albo błąd nośnika
	static uint32_t getPlayedSamples(void);							//miejsce w utworze [próbki na kanał]; po przewinięciu i wznowieniu już nowe

private:
	void findAudioStart(void);

	bool isFileOpen;
	uint64_t fileSize;
	uint64_t audioStart;
	uint64_t bufferOffset;											//miejsce w pliku, z którego są dane w readBuffer
	size_t bufferFill;												//ile ich jest [B]; 0 = nic
};

#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_DECODERFILE_H_ */
