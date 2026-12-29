/*
 * device_audioFilesPlayer_decoderSwitch.cpp
 *
 *  Created on: Dec 29, 2026
 *      Author: dbank
 *
 * Wspólna część dekoderów: rozpoznanie formatu, wybór klasy kodeka i opis
 * formatów. Nowy kodek dopisuje się tutaj - audioFilesPlayer się nie zmienia.
 */

#include <SileliS_code/device_audioFilesPlayer_decoderSwitch.h>
#include <SileliS_code/device_audioFilesPlayer_mp3.h>
#include <assert.h>
#include <string.h>	//memcmp
#include <new>		//std::nothrow

/********************************************************************
 * @brief  Rozpoznaje format pliku po jego danych
 *
 * MP3: szuka początku ramki - 11 jedynek i niezerowe pole warstwy (zero
 * ma AAC). Zgodność następnych ramek sprawdza już sam dekoder.
 * Inny znany format (po pierwszych bajtach) odrzuca od razu.
 *
 * PO CO: rozszerzenie nazwy może kłamać, dlatego decydują dane. Nowy
 * kodek = nowe rozpoznanie tutaj.
 *
 * KTO WOŁA: audioFilesPlayer::playFile().
 *
 * @param  [pData] [const uint8_t*] początek danych, za znacznikiem ID3
 * @param  [size] [size_t] liczba bajtów
 *
 * @return [audioFormat_t] format; AUDIO_FORMAT_UNKNOWN - nie do zagrania
 *******************************************************************/
audioFilesPlayerDecoderSwitch::audioFormat_t audioFilesPlayerDecoderSwitch::detectFormat(const uint8_t *pData, size_t size) {
	if ((size >= 8) && ((memcmp(pData, "RIFF", 4) == 0) || (memcmp(pData, "fLaC", 4) == 0) || (memcmp(pData, "OggS", 4) == 0) || (memcmp(&pData[4], "ftyp", 4) == 0)
			|| ((pData[0] == 0xFF) && ((pData[1] & 0xF6) == 0xF0)))) {	//WAV, FLAC, OGG, MP4, AAC (ADTS): bajty podobne do ramki MP3 są w nich przypadkiem i grałyby szumem
		return AUDIO_FORMAT_UNKNOWN;
	}
	for (size_t i = 0; (i + 1) < size; i++) {
		if ((pData[i] == 0xFF) && ((pData[i + 1] & 0xE0) == 0xE0) && ((pData[i + 1] & 0x06) != 0)) {
			return AUDIO_FORMAT_MP3;
		}
	}
	return AUDIO_FORMAT_UNKNOWN;
}

/********************************************************************
 * @brief  Tworzy dekoder podanego formatu
 *
 * PO CO: jedyne miejsce, które zna klasy wszystkich kodeków. Nowy
 * kodek = nowy case.
 *
 * KTO WOŁA: audioFilesPlayer::playFile().
 *
 * @param  [format] [audioFormat_t] wynik detectFormat()
 *
 * @return [audioFilesPlayerDecoderSwitch*] dekoder, zwalnia wywołujący
 * 			(delete); nullptr - nieznany format, brak biblioteki albo pamięci
 *******************************************************************/
audioFilesPlayerDecoderSwitch *audioFilesPlayerDecoderSwitch::createDecoder(audioFormat_t format) {
	switch (format) {
	case AUDIO_FORMAT_MP3:
#ifdef MINIMP3_H
		return new (std::nothrow) audioFilesPlayerDecoderMp3();
#else
		break;	//brak biblioteki dekodera MP3 - plik zostanie pominięty
#endif
	case AUDIO_FORMAT_UNKNOWN:
		break;	//nieznany plik - log w playFile(), plik pominięty
	case AUDIO_FORMAT_COUNT:
		assert(0);	//to nie jest format - błąd w kodzie; z NDEBUG plik zostanie pominięty
		break;
	}
	return nullptr;	//bez default: kompilator ostrzeże o formacie bez case
}

/********************************************************************
 * @brief  Opis formatu: nazwa i operacje, na które pozwala dekoder
 *
 * PO CO: nie każda biblioteka umie przewijać. Klawisz najpierw sprawdza
 * tutaj, czy operacja jest dozwolona dla granego pliku.
 *
 * NOWY KODEK: nowa wartość w audioFormat_t i wiersz tutaj, w tej samej
 * kolejności. Brak wiersza, brak parametru albo zła kolejność = błąd
 * kompilacji.
 *
 * @param  [format] [audioFormat_t] rozpoznany format pliku
 *
 * @return [const formatInfo_t&] stały opis (flash); nieznany format -
 * 			nic nie jest dozwolone
 *******************************************************************/
const audioFilesPlayerDecoderSwitch::formatInfo_t &audioFilesPlayerDecoderSwitch::getFormatInfo(audioFormat_t format) {
	static constexpr formatInfo_t formats[] = {
			//format				nazwa		pauza	w przód	w tył
			{ AUDIO_FORMAT_UNKNOWN,	"unknown",	false,	false,	false },
			{ AUDIO_FORMAT_MP3,		"MP3",		true,	true,	true }
	};
	static_assert((sizeof(formats) / sizeof(formats[0])) == AUDIO_FORMAT_COUNT, "getFormatInfo(): brak wiersza dla formatu z audioFormat_t");
	static_assert([] {	//wykonuje się podczas kompilacji, w programie tego nie ma
		for (uint8_t i = 0; i < AUDIO_FORMAT_COUNT; i++) {
			if (formats[i].format != i) {
				return false;
			}
		}
		return true;
	}(), "getFormatInfo(): wiersze w innej kolejnosci niz audioFormat_t");
	assert(format < AUDIO_FORMAT_COUNT);	//błąd w kodzie, nie w pliku; z NDEBUG - wiersz "unknown"
	return formats[(format < AUDIO_FORMAT_COUNT) ? format : AUDIO_FORMAT_UNKNOWN];
}
