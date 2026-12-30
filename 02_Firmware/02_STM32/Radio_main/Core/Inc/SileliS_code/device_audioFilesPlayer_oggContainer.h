/*
 * device_audioFilesPlayer_oggContainer.h
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_OGGCONTAINER_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_OGGCONTAINER_H_

#include <SileliS_code/device_audioFilesPlayer_decoderStream.h>

#if __has_include("../../../Middlewares/Third_Party/libogg/include/ogg/ogg.h")		//brak biblioteki na dysku = plik pusty
#include <ogg/ogg.h>

//Pojemnik OGG wspólny dla kodeków, które w nim siedzą (Vorbis, Opus, Speex). Opis: device_audioFilesPlayer_oggContainer.cpp.
class audioFilesPlayerDecoderOggContainer : public audioFilesPlayerDecoderStream {
public:
	~audioFilesPlayerDecoderOggContainer(void) override;

protected:
	static constexpr size_t MAX_ID_SIZE = 80;						//[B] pierwszy pakiet (opis dźwięku)

	explicit audioFilesPlayerDecoderOggContainer(uint32_t headerCount);
																	//headerCount: ile pakietów nagłówka ma kodek
	bool openFile(void);											//wołać w konstruktorze kodeka; false - nie ma czego grać
	bool nextPacket(ogg_packet *pPacket);							//następny pakiet strumienia; false = zabrakło danych
	void restartStream(void) override;								//kodek dokłada wyzerowanie swojej biblioteki

	virtual bool isIdPacket(const uint8_t *pId, size_t idSize) const = 0;
																	//czy to pierwszy pakiet tego kodeka
	virtual bool startCodec(uint8_t *pId, size_t idSize, uint8_t *pSetup, size_t setupSize) = 0;
																	//pSetup: trzeci pakiet nagłówka; nullptr, gdy kodek go nie ma

private:
	static constexpr size_t INPUT_SIZE = 1024;						//[B]; mały, bo skok (FF / FR) gubi zawartość bufora
	static constexpr size_t READ_SIZE = 1024;						//[B] porcja dla libogg
	static constexpr size_t MAX_SETUP_SIZE = 65536;					//[B] tabele dekodera Vorbis; zwykle 3 - 8 KB
	static constexpr size_t MAX_IGNORED_STREAMS = 4;

	bool openStream(bool isAnySerial, uint32_t serial);
	void usePage(ogg_page *pPage);

	const uint32_t headerCount;
	ogg_sync_state sync;											//bajty -> strony OGG
	ogg_stream_state stream;										//strony -> pakiety
	uint32_t streamSerial;											//numer strumienia, który teraz gra
	uint32_t ignoredSerials[MAX_IGNORED_STREAMS];					//strumienie innego rodzaju (np. obraz) - nie szukać ich nagłówków drugi raz
	size_t ignoredCount;
};

#endif /* __has_include */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_OGGCONTAINER_H_ */
