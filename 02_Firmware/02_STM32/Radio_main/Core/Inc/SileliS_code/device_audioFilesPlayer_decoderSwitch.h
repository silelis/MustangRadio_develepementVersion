/*
 * device_audioFilesPlayer_decoderSwitch.h
 *
 *  Created on: Dec 29, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_DECODERSWITCH_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_DECODERSWITCH_H_

#include <SileliS_code/enums_structs/device_audioFilesPlayer_decoderSwitch_enums_structs.h>
																	//typy klasy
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
#include "../../../Middlewares/Third_Party/minimp3/minimp3.h"		//ścieżka względna - bez zmian w ustawieniach projektu CubeIDE
#define AUDIO_CODEC_MP3
#endif
#if __has_include("../../../Middlewares/Third_Party/dr_libs/dr_wav.h")
#define DR_WAV_NO_STDIO
#include "../../../Middlewares/Third_Party/dr_libs/dr_wav.h"
#define AUDIO_CODEC_WAV
#endif
#if __has_include("../../../Middlewares/Third_Party/dr_libs/dr_flac.h")
#define DR_FLAC_NO_STDIO
#define DR_FLAC_NO_OGG
#define DR_FLAC_BUFFER_SIZE 1024	//[B] zamiast 4096: mniej danych na zapas = dokładniejsze przewijanie
#include "../../../Middlewares/Third_Party/dr_libs/dr_flac.h"
#define AUDIO_CODEC_FLAC
#endif
#if __has_include("../../../Middlewares/Third_Party/tremor/ivorbiscodec.h") && __has_include("../../../Middlewares/Third_Party/libogg/include/ogg/ogg.h")
#define AUDIO_CODEC_OGG_VORBIS
#endif
#if __has_include("../../../Middlewares/Third_Party/opus/include/opus.h") && __has_include("../../../Middlewares/Third_Party/libogg/include/ogg/ogg.h")
#define AUDIO_CODEC_OPUS
#endif
#if __has_include("../../../Middlewares/Third_Party/pvaac/pvmp4audiodecoder_api.h")
#define AUDIO_CODEC_AAC
#endif
#if defined(AUDIO_CODEC_AAC) && __has_include("../../../Middlewares/Third_Party/alac/ALACDecoder.h")
#define AUDIO_CODEC_M4A
#endif
#if __has_include("../../../Middlewares/Third_Party/sonivox/arm-wt-22k/host_src/eas.h")
#define AUDIO_CODEC_MIDI
#endif
#if __has_include("../../../Middlewares/Third_Party/wavpack/include/wavpack.h")
#define AUDIO_CODEC_WAVPACK
#endif
#if __has_include("../../../Middlewares/Third_Party/musepack/include/mpc/mpcdec.h")
#define AUDIO_CODEC_MUSEPACK
#endif
#if __has_include("../../../Middlewares/Third_Party/libtta/ttalib.h")
#define AUDIO_CODEC_TTA
#endif
#if __has_include("../../../Middlewares/Third_Party/speex/include/speex/speex.h") && __has_include("../../../Middlewares/Third_Party/libogg/include/ogg/ogg.h")
#define AUDIO_CODEC_SPEEX
#endif
#if __has_include("../../../Middlewares/Third_Party/monkeysaudio/apeDecoder.h")
#define AUDIO_CODEC_APE
#endif
#if __has_include("../../../Middlewares/Third_Party/ffmpeg_wma/wmaDecoder.h")
#define AUDIO_CODEC_WMA
#endif
#if __has_include("../../../Middlewares/Third_Party/libxmp-lite/xmp.h")
#define AUDIO_CODEC_MOD
#endif
#if __has_include("../../../Middlewares/Third_Party/crsid/libcRSID.h")
#define AUDIO_CODEC_SID
#endif
#if __has_include("../../../Middlewares/Third_Party/game-music-emu/gme/Music_Emu.h") && __has_include("../../../Middlewares/Third_Party/puff/puff.c")
#define AUDIO_CODEC_GME
#endif

//Wspólny interfejs dekoderów odtwarzacza. Każdy format = klasa pochodna w device_audioFilesPlayer_<kodek>.h/.cpp;
//klasę wybiera createDecoder() (switch) po formacie z detectFormat(). Dekoder nie zna FatFs, I2S ani FreeRTOS.
//NOWY KODEK zmienia tylko: ten plik (biblioteka, extension), device_audioFilesPlayer_decoderSwitch_enums_structs.h (audioFormat_t),
//device_audioFilesPlayer_decoderSwitch.cpp
//(getFormatInfo(), detectFormat(), createDecoder()) i własne device_audioFilesPlayer_<kodek>.h/.cpp. audioFilesPlayer - bez zmian.
//Enumy i struktury: device_audioFilesPlayer_decoderSwitch_enums_structs.h - są częścią klasy.
class audioFilesPlayerDecoderSwitch : public audioFilesPlayerDecoderSwitchTypes {
public:
	//Rozszerzenia plików, które odtwarzacz umie zagrać (bez kropki). Nowy kodek = nowy wpis w #ifdef swojego formatu.
	//Używa ich skan nośnika (fatfsMedia::isAudioFile()); prawdziwy format pliku rozpoznaje odtwarzacz po nagłówku.
	static constexpr char extension[][5] = {						//[5] - zmieszczą się "flac", "opus"
#ifdef AUDIO_CODEC_MP3
			"mp3", "mp2", "mp1",
#endif
#ifdef AUDIO_CODEC_WAV
			"wav", "aif", "aiff", "aifc", "w64",
#endif
#ifdef AUDIO_CODEC_FLAC
			"flac",
#endif
#ifdef AUDIO_CODEC_OGG_VORBIS
			"ogg", "oga",
#endif
#ifdef AUDIO_CODEC_OPUS
			"opus",
#endif
#ifdef AUDIO_CODEC_AAC
			"aac",
#endif
#ifdef AUDIO_CODEC_M4A
			"m4a", "m4b", "mp4",
#endif
#ifdef AUDIO_CODEC_MIDI
			"mid", "midi", "rmi",
#endif
#ifdef AUDIO_CODEC_WAVPACK
			"wv",
#endif
#ifdef AUDIO_CODEC_MUSEPACK
			"mpc",
#endif
#ifdef AUDIO_CODEC_TTA
			"tta",
#endif
#ifdef AUDIO_CODEC_SPEEX
			"spx",
#endif
#ifdef AUDIO_CODEC_APE
			"ape",
#endif
#ifdef AUDIO_CODEC_WMA
			"wma",
#endif
#ifdef AUDIO_CODEC_MOD
			"mod", "xm", "s3m", "it",
#endif
#ifdef AUDIO_CODEC_SID
			"sid",
#endif
#ifdef AUDIO_CODEC_GME
			"nsf", "spc", "gbs", "vgm", "vgz",
#endif
			"" };													//pusty wpis na końcu: tablica nie może mieć 0 elementów, gdy nie ma żadnego
																	//kodeka
	static constexpr uint8_t extensionCount = sizeof(extension) / sizeof(extension[0]) - 1;
																	//bez pustego wpisu

	static audioFormat_t detectFormat(const uint8_t *pData, size_t size);
																	//rozpoznaje format po danych pliku
	static audioFilesPlayerDecoderSwitch *createDecoder(audioFormat_t format, hwLimitation_t *pLimitation);
																	//nullptr = brak dekodera albo pamięci; usuwa wywołujący (delete)
	static const formatInfo_t &getFormatInfo(audioFormat_t format);	//nazwa i dozwolone operacje

	virtual ~audioFilesPlayerDecoderSwitch() = default;
	virtual bool isReady(void) const { return true; }				//false = zły nagłówek albo brak pamięci: createDecoder() usuwa taki dekoder
	virtual bool isCpuTooSlow(void) const { return false; }			//true = dobry plik, ale procesor nie nadąży: createDecoder() usuwa taki dekoder
	virtual void reset(void) = 0;									//nowy plik albo zmiana miejsca w pliku
	virtual void decodeFrame(const uint8_t *pData, size_t size, int16_t *pPcm, frame_t *pFrame) = 0;
																	//pPcm: getMaxPcmSamples() próbek
	virtual size_t getMinInputSize(void) const = 0;					//tyle ciągłych bajtów podawać do decodeFrame() (mniej tylko na końcu pliku)
	virtual size_t getMaxPcmSamples(void) const = 0;				//rozmiar bufora PCM [int16_t], oba kanały razem
};

#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_DECODERSWITCH_H_ */
