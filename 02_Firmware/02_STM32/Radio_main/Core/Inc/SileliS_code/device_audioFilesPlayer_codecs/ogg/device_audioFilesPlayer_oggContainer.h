/*
 * device_audioFilesPlayer_oggContainer.h
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_OGGCONTAINER_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_OGGCONTAINER_H_

#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderTimeline.h>

#if __has_include("../../../../../Middlewares/Third_Party/libogg/include/ogg/ogg.h")		//brak biblioteki na dysku = plik pusty
#include <ogg/ogg.h>

//Pojemnik OGG wspólny dla kodeków, które w nim siedzą (Vorbis, Opus, Speex). Opis: device_audioFilesPlayer_oggContainer.cpp.
class audioFilesPlayerDecoderOggContainer : public audioFilesPlayerDecoderTimeline {
public:
	~audioFilesPlayerDecoderOggContainer(void) override;

protected:
	static constexpr size_t MAX_ID_SIZE = 80;						//[B] pierwszy pakiet (opis dźwięku)

	explicit audioFilesPlayerDecoderOggContainer(uint32_t headerCount);
																	//headerCount: ile pakietów nagłówka ma kodek
	void openFile(void);											//wołać w konstruktorze kodeka; totalSamples = 0 - nie ma czego grać

	virtual bool isIdPacket(const uint8_t *pId, size_t idSize) const = 0;
																	//czy to pierwszy pakiet tego kodeka
	virtual bool startCodec(uint8_t *pId, size_t idSize, uint8_t *pSetup, size_t setupSize) = 0;
																	//wpisuje też sampleRate i channels; pSetup: trzeci pakiet nagłówka, nullptr - kodek go nie ma
	virtual void restartCodec(void) = 0;							//nowe miejsce w pliku: wyzerować bibliotekę
	virtual uint32_t getPacketSamples(ogg_packet *pPacket, bool isFirst) = 0;
																	//ile próbek na kanał da pakiet; isFirst - pierwszy po restartCodec()
	virtual void usePacket(ogg_packet *pPacket) = 0;				//przekazuje pakiet bibliotece
	virtual size_t takePcm(int16_t *pPcm, size_t maxSamples) = 0;	//gotowe próbki na kanał; 0 - potrzebny następny pakiet
	virtual size_t getMinPcmSpace(void) const { return 1; }			//najmniejsze maxSamples, z jakim wolno wołać takePcm()
	virtual uint32_t getStartSkip(void) const { return 0; }			//próbki z początku strumienia, których się nie gra (rozbieg kodera)
	virtual uint32_t getPreroll(void) const = 0;					//tyle próbek przed miejscem skoku zacząć dekodować

private:
	static constexpr size_t READ_SIZE = 4096;						//[B] porcja dla libogg
	static constexpr size_t MAX_SETUP_SIZE = 65536;					//[B] tabele dekodera Vorbis; zwykle 3 - 8 KB
	static constexpr size_t MAX_SERIALS = 8;						//strumieni naraz w pliku (dźwięk, obraz...)
	static constexpr size_t MAX_LINKS = 256;						//części pliku sklejonego
	static constexpr uint32_t MAX_GUESSES = 8;						//findPage(): potem już tylko połowienie
	static constexpr size_t PAGE_RESERVE = 32768;					//[B]; strona ma najwyżej ok. 64 KB, zwykle 4 KB

	struct link_t {													//część pliku: zwykły plik ma jedną
		uint64_t start;												//[B] początek nagłówków
		uint64_t dataStart;											//[B] pierwsza strona z dźwiękiem
		uint64_t end;												//[B]
		uint64_t firstGranule;										//czas zapisany w stronach, od którego zaczyna się muzyka
		uint64_t samples;											//na kanał
		uint32_t serial;											//numer strumienia
	};

	bool seekTo(uint64_t sample) override;
	size_t decodePart(int16_t *pPcm, size_t maxSamples) override;

	void setPosition(uint64_t offset);
	bool nextPage(ogg_page *pPage, uint64_t *pOffset, uint64_t limit);
	bool nextPacket(ogg_packet *pPacket);
	bool openHeaders(uint64_t start, link_t *pLink);
	bool isKnownSerial(uint32_t serial) const;
	bool findLastPage(uint64_t from, uint64_t to, const uint32_t *pSerial, uint64_t *pOffset, uint32_t *pFoundSerial, uint64_t *pGranule);
	uint64_t findLinkEnd(uint64_t from, uint64_t foreignPage);
	uint64_t findPage(const link_t &link, uint64_t granule);
	bool getStartGranule(const link_t &link, uint64_t offset, uint64_t *pGranule);
	bool startLink(size_t index, uint64_t sample);

	const uint32_t headerCount;
	ogg_sync_state sync;											//bajty -> strony OGG
	ogg_stream_state stream;										//strony -> pakiety
	uint64_t readOffset;											//[B] skąd czytać następną porcję dla sync
	uint64_t scanOffset;											//[B] miejsce w pliku pierwszego bajtu, którego sync jeszcze nie oddał
	uint32_t serials[MAX_SERIALS];									//strumienie ostatnio otwartej części
	size_t serialCount;
	link_t *pLinks;
	size_t linkCount;
	size_t activeLink;												//którą część ma ustawioną kodek; MAX_LINKS = żadną
	uint64_t linkPosition;											//ile próbek tej części już zagrano
	uint64_t skipSamples;											//ile jeszcze zdekodować po cichu
	bool isLastPage;												//true = dekoduje ostatnią stronę części
};

#endif /* __has_include */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_OGGCONTAINER_H_ */
