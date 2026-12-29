/*
 * device_audioFilesPlayer_decoderSwitch.h
 *
 *  Created on: Dec 29, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_DECODERSWITCH_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_DECODERSWITCH_H_

#include <stddef.h>
#include <stdint.h>

//BIBLIOTEKI DEKODERÓW: dołączane tylko, gdy leżą na dysku. Usunięcie katalogu biblioteki (np. z powodu licencji) = program
//kompiluje się bez jej dekodera.
//AUDIO_CODEC_MP3 - umiemy grać MP3 (dowolną biblioteką): lista rozszerzeń. MINIMP3_H (strażnik nagłówka) - robi to minimp3: klasa dekodera.
//Druga biblioteka tego samego formatu = #elif: gdy na dysku są obie, działa pierwsza, a druga się nie kompiluje.
//Przykład, gdyby kiedyś doszedł Helix (dziś go nie ma) - wstawić przed #endif:
//	#elif __has_include("…/helix…/mp3dec.h")	//tylko gdy nie ma minimp3
//	#include "…/helix…/mp3dec.h"
//	#define AUDIO_CODEC_MP3
#if __has_include("../../../Middlewares/Third_Party/minimp3/minimp3.h")
#include "../../../Middlewares/Third_Party/minimp3/minimp3.h"	//ścieżka względna - bez zmian w ustawieniach projektu CubeIDE
#define AUDIO_CODEC_MP3
#endif

//Wspólny interfejs dekoderów odtwarzacza. Każdy format = klasa pochodna w device_audioFilesPlayer_<kodek>.h/.cpp;
//klasę wybiera createDecoder() (switch) po formacie z detectFormat(). Dekoder nie zna FatFs, I2S ani FreeRTOS.
//NOWY KODEK zmienia tylko: ten plik (biblioteka, extension, audioFormat_t), device_audioFilesPlayer_decoderSwitch.cpp
//(getFormatInfo(), detectFormat(), createDecoder()) i własne device_audioFilesPlayer_<kodek>.h/.cpp. audioFilesPlayer - bez zmian.
class audioFilesPlayerDecoderSwitch {
public:
	//Rozszerzenia plików, które odtwarzacz umie zagrać (bez kropki). Nowy kodek = nowy wpis w #ifdef swojego formatu.
	//Używa ich skan nośnika (fatfsMedia::isAudioFile()); prawdziwy format pliku rozpoznaje odtwarzacz po nagłówku.
	static constexpr char extension[][5] = {	//[5] - zmieszczą się "flac", "opus"
#ifdef AUDIO_CODEC_MP3
			"mp3",
#endif
			"" };	//pusty wpis na końcu: tablica nie może mieć 0 elementów, gdy nie ma żadnego kodeka
	static constexpr uint8_t extensionCount = sizeof(extension) / sizeof(extension[0]) - 1;	//bez pustego wpisu

	enum audioFormat_t : uint8_t {	//format rozpoznany po danych pliku; nowy kodek = nowa wartość
		AUDIO_FORMAT_UNKNOWN = 0,
		AUDIO_FORMAT_MP3,
		AUDIO_FORMAT_COUNT		//liczba formatów - zawsze ostatnie
	};

	struct formatInfo_t {			//opis formatu; nowy kodek = nowy wiersz w getFormatInfo() (pilnuje tego static_assert)
		audioFormat_t format;
		const char *name;			//do logów, docelowo na wyświetlacz
		bool canPause;				//klawisz niedozwolonej operacji nic nie robi
		bool canSeekForward;		//przewijanie w przód
		bool canSeekBackward;		//przewijanie w tył
		//konstruktor tylko po to, żeby pominięty parametr był błędem kompilacji (bez niego byłby po cichu false)
		constexpr formatInfo_t(audioFormat_t format, const char *name, bool canPause, bool canSeekForward, bool canSeekBackward) :
				format(format), name(name), canPause(canPause), canSeekForward(canSeekForward), canSeekBackward(canSeekBackward) {
		}
	};

	static audioFormat_t detectFormat(const uint8_t *pData, size_t size);		//rozpoznaje format po danych pliku
	static audioFilesPlayerDecoderSwitch *createDecoder(audioFormat_t format);		//nullptr = brak dekodera albo pamięci; usuwa wywołujący (delete)
	static const formatInfo_t &getFormatInfo(audioFormat_t format);				//nazwa i dozwolone operacje

	struct frame_t {			//wynik dekodowania jednej ramki
		size_t bytesUsed;		//ile bajtów wejścia zużyto; 0 = za mało danych
		uint16_t samples;		//próbek na kanał; 0 = bez dźwięku (pominięty tag, śmieci)
		uint8_t channels;		//1 = mono, 2 = stereo (próbki L, R na przemian)
		uint32_t sampleRate;	//[Hz]
		uint16_t bitrate;		//[kbit/s]
	};

	virtual ~audioFilesPlayerDecoderSwitch() = default;
	virtual void reset(void) = 0;	//nowy plik albo zmiana miejsca w pliku
	virtual void decodeFrame(const uint8_t *pData, size_t size, int16_t *pPcm, frame_t *pFrame) = 0;	//pPcm: getMaxPcmSamples() próbek
	virtual size_t getMinInputSize(void) const = 0;		//tyle ciągłych bajtów podawać do decodeFrame() (mniej tylko na końcu pliku)
	virtual size_t getMaxPcmSamples(void) const = 0;	//rozmiar bufora PCM [int16_t], oba kanały razem
};

#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_DECODERSWITCH_H_ */
