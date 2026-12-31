/*
 * device_audioFilesPlayer_asfFile.h
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_ASFFILE_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_ASFFILE_H_

#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderFile.h>

//Czyta format pliku ASF (.wma): znajduje strumień dźwięku i podaje jego bloki. Opis: device_audioFilesPlayer_asfFile.cpp.
class audioFilesPlayerAsfFile {
public:
	static constexpr size_t MAX_EXTRA_SIZE = 32;					//[B]; WMA Standard ma najwyżej 10
	//Opis dźwięku (WAVEFORMATEX) z nagłówka
	typedef struct {
		uint16_t formatTag;											//0x160 = WMA v1, 0x161 = WMA v2
		uint16_t channels;
		uint32_t sampleRate;										//[Hz]
		uint32_t byteRate;											//[B/s]
		uint16_t blockAlign;										//[B]
		uint8_t extra[MAX_EXTRA_SIZE];
		size_t extraSize;
	} format_t;

	explicit audioFilesPlayerAsfFile(audioFilesPlayerDecoderFile &file);
	~audioFilesPlayerAsfFile(void);
	audioFilesPlayerAsfFile(const audioFilesPlayerAsfFile&) = delete;
	audioFilesPlayerAsfFile &operator=(const audioFilesPlayerAsfFile&) = delete;

	bool open(void);												//false = to nie ASF, plik zaszyfrowany (DRM) albo brak pamięci
	const format_t &getFormat(void) const { return format; }
	uint32_t getDuration(void) const { return duration; }			//[ms]
	void seek(uint32_t time);										//[ms]; na ostatni pakiet, który zaczyna się nie później
	const uint8_t *readBlock(uint32_t &time);						//następny blok (blockAlign bajtów), ważny do następnego wywołania; nullptr = koniec
																	//time [ms od początku utworu]: tylko pierwszy blok obiektu, w pozostałych NO_TIME
	static constexpr uint32_t NO_TIME = UINT32_MAX;

private:
	static constexpr uint32_t MAX_BUFFER_SIZE = 65536;				//[B]

	bool readStreamProperties(uint64_t offset, uint64_t size);
	bool readLength(uint64_t &offset, uint64_t end, uint8_t type, uint32_t &value);
	bool openPacket(uint32_t newPacket);
	bool nextPayload(void);
	bool getPacketTime(uint32_t packetIndex, uint32_t &time);
	void restart(uint32_t newPacket);

	audioFilesPlayerDecoderFile &file;
	format_t format;
	uint32_t duration;
	uint8_t streamNumber;											//0 = jeszcze nie znaleziony
	uint8_t span;													//przeplot: ile części (<= 1 = bez przeplotu)
	uint32_t spanPacketSize;										//[B]
	uint32_t spanChunkSize;											//[B]
	uint32_t packetSize;											//[B], wszystkie są równe
	uint32_t packetCount;
	uint64_t packetsOffset;											//pierwszy pakiet w pliku
	uint32_t firstTime;												//[ms] czas pierwszego obiektu = początek utworu

	//Bieżący pakiet
	uint32_t packet;												//numer następnego pakietu
	uint64_t position;												//w pliku: następny fragment
	uint64_t packetEnd;												//bez wypełnienia na końcu
	uint8_t payloadsLeft;
	bool isMultiple;
	uint8_t lengthTypes;											//długości pól: opis fragmentu
	uint8_t payloadLengthType;

	//Bieżący fragment obiektu
	uint64_t dataOffset;
	uint32_t dataLeft;
	uint32_t objectSize;
	uint32_t objectOffset;											//miejsce fragmentu w obiekcie
	uint32_t objectTime;											//[ms], z pliku
	uint32_t compressedLeft;										//> 0 = krótkie obiekty jeden za drugim (replicated data = 1 B)
	uint32_t compressedDelta;										//[ms] między nimi

	//Składanie bloków
	uint8_t *pBuffer;
	uint8_t *pScrambled;											//tylko przy przeplocie
	uint32_t bufferSize;											//[B]; blok albo cały obiekt z przeplotem
	uint32_t bufferFill;
	uint32_t bufferUsed;											//oddane bloki [B]
	uint32_t objectRead;											//ile bajtów obiektu już przeczytano
	bool isObjectGood;												//false = czekać na początek następnego
	bool isBufferReady;
	bool isTimeUsed;												//czas obiektu już podany
};

#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_ASFFILE_H_ */
