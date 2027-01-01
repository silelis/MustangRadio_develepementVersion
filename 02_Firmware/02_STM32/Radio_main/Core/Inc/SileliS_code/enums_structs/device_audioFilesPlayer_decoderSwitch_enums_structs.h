/*
 * device_audioFilesPlayer_decoderSwitch_enums_structs.h
 *
 *  Created on: Dec 29, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_DECODERSWITCH_ENUMS_STRUCTS_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_DECODERSWITCH_ENUMS_STRUCTS_H_

#include <stddef.h>
#include <stdint.h>

//Enumy i struktury klasy audioFilesPlayerDecoderSwitch - osobno, żeby deklaracja klasy była krótka. audioFilesPlayerDecoderSwitch po nich dziedziczy,
//więc są jej częścią. Same definicje typów: nie zajmują pamięci, nie tworzyć obiektu tej klasy.
class audioFilesPlayerDecoderSwitchTypes {
public:
	enum audioFormat_t : uint8_t {	//format rozpoznany po danych pliku; nowy kodek = nowa wartość
		AUDIO_FORMAT_UNKNOWN = 0,
		AUDIO_FORMAT_MP3,			//także MP1 i MP2
		AUDIO_FORMAT_WAV,			//także AIFF i W64
		AUDIO_FORMAT_FLAC,
		AUDIO_FORMAT_OGG_VORBIS,
		AUDIO_FORMAT_AAC,				//pliki .aac (ADTS)
		AUDIO_FORMAT_M4A,				//także MP4; dźwięk AAC albo ALAC
		AUDIO_FORMAT_OPUS,				//Opus w pojemniku OGG
		AUDIO_FORMAT_MIDI,				//nuty - dźwięk robi syntezator
		AUDIO_FORMAT_WAVPACK,
		AUDIO_FORMAT_MUSEPACK,
		AUDIO_FORMAT_TTA,
		AUDIO_FORMAT_SPEEX,
		AUDIO_FORMAT_APE,
		AUDIO_FORMAT_WMA,				//pojemnik ASF
		AUDIO_FORMAT_MOD,				//moduły muzyczne: MOD, XM, S3M, IT
		AUDIO_FORMAT_SID,				//Commodore 64
		AUDIO_FORMAT_GME,				//muzyka z gier: NSF, SPC, GBS, VGM, VGZ
		AUDIO_FORMAT_COUNT			//liczba formatów - zawsze ostatnie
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
	enum hwLimitation_t : uint8_t {	//dobry plik, ale nie na ten sprzęt
		HW_LIMITATION_NONE = 0,
		HW_LIMITATION_RAM,			//nie mieści się w pamięci
		HW_LIMITATION_CPU			//procesor za wolny
	};
	struct frame_t {				//wynik dekodowania jednej ramki
		size_t bytesUsed;			//ile bajtów wejścia zużyto; 0 = za mało danych
		uint16_t samples;			//próbek na kanał; 0 = bez dźwięku (pominięty tag, śmieci)
		uint8_t channels;			//1 = mono, 2 = stereo (próbki L, R na przemian)
		uint32_t sampleRate;		//[Hz]
		uint16_t bitrate;			//[kbit/s]
	};
};

#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_DECODERSWITCH_ENUMS_STRUCTS_H_ */
