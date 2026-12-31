/*
 * device_audioFilesPlayer_m4aFile.h
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_M4AFILE_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_M4AFILE_H_

#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderFile.h>

//Czyta format pliku MP4 / M4A: znajduje ścieżkę dźwięku i podaje jej ramki. Opis: device_audioFilesPlayer_m4aFile.cpp.
class audioFilesPlayerM4aFile {
public:
	typedef enum {
		CODEC_NONE = 0,
		CODEC_AAC,
		CODEC_ALAC,
	} codec_t;
	static constexpr size_t MAX_CONFIG_SIZE = 64;					//[B]

	explicit audioFilesPlayerM4aFile(audioFilesPlayerDecoderFile &file);
	~audioFilesPlayerM4aFile(void);
	audioFilesPlayerM4aFile(const audioFilesPlayerM4aFile&) = delete;
	audioFilesPlayerM4aFile &operator=(const audioFilesPlayerM4aFile&) = delete;
	bool open(void);												//false = to nie MP4 albo nie ma w nim obsługiwanego dźwięku
	codec_t getCodec(void) const { return codec; }
	uint8_t *getConfig(void) { return config; }
	size_t getConfigSize(void) const { return configSize; }
	uint32_t getFrameCount(void) const { return frameCount; }
	bool seek(uint64_t time, uint32_t rate);						//na ramkę, w której jest czas time / rate [s]
	uint32_t getFrame(void) const { return frame; }					//numer następnej ramki
	size_t readFrame(uint8_t *pBuffer, size_t bufferSize);			//następna ramka; 0 = koniec albo błąd

private:
	//Tabela z pliku: ostatnio czytany kawałek w RAM-ie
	typedef struct {
		uint64_t offset;											//pierwszy wpis [B od początku pliku]; 0 = nie ma tabeli
		uint32_t count;
		uint32_t cacheFirst;										//numer pierwszej liczby w cache
		uint32_t cacheCount;
		uint8_t cache[256];
	} table_t;
	//Kawałek pliku (moof) - w plikach zapisywanych na bieżąco nie ma jednej tabeli ramek w moov
	typedef struct {
		uint64_t offset;											//atom moof [B od początku pliku]
		uint32_t firstFrame;										//numer jego pierwszej ramki w utworze
	} fragment_t;

	static uint32_t getBe32(const uint8_t *pData);
	bool readAtom(uint64_t offset, uint64_t end, uint32_t &type, uint64_t &dataOffset, uint64_t &nextOffset);
	bool findAtom(uint64_t offset, uint64_t end, uint32_t type, uint64_t &dataOffset, uint64_t &dataEnd);
	bool openTrack(uint64_t offset, uint64_t end);
	bool openCodec(uint64_t offset, uint64_t end);
	bool openTable(uint64_t offset, uint64_t end, uint32_t type, table_t &table);
	bool readTable(table_t &table, uint32_t index, uint32_t &value);
	bool findChunk(void);
	bool getFrameSize(uint32_t index, uint32_t &size);
	bool openFragments(uint64_t moov, uint64_t moovEnd);
	bool openFragment(uint64_t offset);
	bool nextRun(void);
	bool seekFragment(uint64_t units);
	bool nextFragmentFrame(uint32_t &size);

	audioFilesPlayerDecoderFile &file;
	codec_t codec;
	uint8_t config[MAX_CONFIG_SIZE];
	size_t configSize;
	uint32_t timeScale;												//jednostek czasu na sekundę
	uint32_t frameCount;
	uint32_t fixedFrameSize;										//0 = każda ramka ma własną długość
	bool isOffset64;
	table_t times;													//stts: ile ramek, czas ramki
	table_t groups;													//stsc: od której grupy, ile ramek w grupie, opis
	table_t sizes;													//stsz: długości ramek
	table_t offsets;												//stco / co64: miejsca grup w pliku
	uint32_t frame;
	uint32_t chunk;													//grupa ramek (chunk), od 0
	uint32_t groupIndex;											//wpis w groups dla tej grupy
	uint32_t framesLeft;											//w tej grupie
	uint64_t frameOffset;

	//Plik w kawałkach
	uint32_t trackId;
	fragment_t *pFragments;											//nullptr = zwykły plik
	uint32_t fragmentCount;
	uint32_t fragment;												//bieżący
	uint32_t frameDuration;											//[jednostki timeScale]
	uint32_t trackFrameSize;										//wartość dla całej ścieżki (trex); 0 = w każdym kawałku osobno
	uint64_t trafEnd;
	uint64_t nextRunOffset;											//następna seria ramek (trun) w kawałku
	uint64_t baseOffset;											//od tego miejsca liczone są dane kawałka
	uint32_t runFields;												//liczb na ramkę w tabeli serii (tabela: sizes)
	uint32_t runSizeField;											//która z nich to długość
	uint32_t runFrame;												//numer ramki w serii; w serii zostało framesLeft
};

#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_M4AFILE_H_ */
