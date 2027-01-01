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
#include <SileliS_code/device_audioFilesPlayer_codecs/mp3/device_audioFilesPlayer_mp3.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/wav/device_audioFilesPlayer_wav.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/flac/device_audioFilesPlayer_flac.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/ogg/device_audioFilesPlayer_ogg.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/opus/device_audioFilesPlayer_opus.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/aac/device_audioFilesPlayer_aac.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/m4a/device_audioFilesPlayer_m4a.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/midi/device_audioFilesPlayer_midi.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/wavpack/device_audioFilesPlayer_wavpack.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/musepack/device_audioFilesPlayer_musepack.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/tta/device_audioFilesPlayer_tta.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/speex/device_audioFilesPlayer_speex.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/ape/device_audioFilesPlayer_ape.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/wma/device_audioFilesPlayer_wma.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/mod/device_audioFilesPlayer_mod.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/sid/device_audioFilesPlayer_sid.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/gme/device_audioFilesPlayer_gme.h>
#include <assert.h>
#include <string.h>	//memcmp
#include <new>		//std::nothrow
#include <errno.h>	//ENOMEM
#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderMemory.h>	//decoderMemoryAlloc()

/********************************************************************
 * @brief  Rozpoznaje format pliku po jego danych
 *
 * Najpierw formaty ze stałym podpisem na początku. MP3 na końcu: szuka
 * początku ramki - 11 jedynek i niezerowe pole warstwy (zero ma AAC).
 * Zgodność następnych ramek sprawdza już sam dekoder. Znany format bez
 * dekodera odrzuca od razu: bajty podobne do ramki MP3 są w nim
 * przypadkiem i grałyby szumem.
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
	if ((size >= 12) && ((((memcmp(pData, "RIFF", 4) == 0) || (memcmp(pData, "RIFX", 4) == 0) || (memcmp(pData, "RF64", 4) == 0)) && (memcmp(&pData[8], "WAVE", 4) == 0))
			|| (memcmp(pData, "riff\x2E\x91\xCF\x11", 8) == 0)	//W64: początek GUID
			|| ((memcmp(pData, "FORM", 4) == 0) && (memcmp(&pData[8], "AIF", 3) == 0)))) {	//AIFF, AIFC
		return AUDIO_FORMAT_WAV;
	}
	if ((size >= 4) && (memcmp(pData, "fLaC", 4) == 0)) {
		return AUDIO_FORMAT_FLAC;
	}
	if ((size >= 35) && (memcmp(pData, "OggS", 4) == 0) && (memcmp(&pData[28], "\x01vorbis", 7) == 0)) {	//pierwsza strona OGG: 27 B, 1 długość i nagłówek kodeka
		return AUDIO_FORMAT_OGG_VORBIS;
	}
	if ((size >= 36) && (memcmp(pData, "OggS", 4) == 0) && (memcmp(&pData[28], "OpusHead", 8) == 0)) {
		return AUDIO_FORMAT_OPUS;
	}
	if ((size >= 2) && (pData[0] == 0xFF) && ((pData[1] & 0xF6) == 0xF0)) {	//ADTS
		return AUDIO_FORMAT_AAC;
	}
	if ((size >= 8) && (memcmp(&pData[4], "ftyp", 4) == 0)) {
		return AUDIO_FORMAT_M4A;
	}
	if ((size >= 12) && ((memcmp(pData, "MThd", 4) == 0) || ((memcmp(pData, "RIFF", 4) == 0) && (memcmp(&pData[8], "RMID", 4) == 0)))) {
		return AUDIO_FORMAT_MIDI;
	}
	if ((size >= 4) && (memcmp(pData, "wvpk", 4) == 0)) {
		return AUDIO_FORMAT_WAVPACK;
	}
	if ((size >= 4) && ((memcmp(pData, "MPCK", 4) == 0) || ((memcmp(pData, "MP+", 3) == 0) && ((pData[3] & 0x0F) == 7)))) {	//SV8, SV7
		return AUDIO_FORMAT_MUSEPACK;
	}
	if ((size >= 4) && (memcmp(pData, "TTA1", 4) == 0)) {
		return AUDIO_FORMAT_TTA;
	}
	if ((size >= 36) && (memcmp(pData, "OggS", 4) == 0) && (memcmp(&pData[28], "Speex   ", 8) == 0)) {
		return AUDIO_FORMAT_SPEEX;
	}
	if ((size >= 4) && (memcmp(pData, "MAC ", 4) == 0)) {
		return AUDIO_FORMAT_APE;
	}
	if ((size >= 8) && (memcmp(pData, "\x30\x26\xB2\x75\x8E\x66\xCF\x11", 8) == 0)) {	//ASF: początek GUID
		return AUDIO_FORMAT_WMA;
	}
	if ((size >= 4) && ((memcmp(pData, "PSID", 4) == 0) || (memcmp(pData, "RSID", 4) == 0))) {
		return AUDIO_FORMAT_SID;
	}
	if (((size >= 5) && (memcmp(pData, "NESM\x1A", 5) == 0)) || ((size >= 27) && (memcmp(pData, "SNES-SPC700 Sound File Data", 27) == 0))
			|| ((size >= 4) && ((memcmp(pData, "GBS\x01", 4) == 0) || (memcmp(pData, "Vgm ", 4) == 0)))
			|| ((size >= 3) && (memcmp(pData, "\x1F\x8B\x08", 3) == 0))) {	//gzip = VGZ
		return AUDIO_FORMAT_GME;
	}
	if (((size >= 17) && (memcmp(pData, "Extended Module: ", 17) == 0)) || ((size >= 4) && (memcmp(pData, "IMPM", 4) == 0))
			|| ((size >= 48) && (memcmp(&pData[44], "SCRM", 4) == 0))) {	//XM, IT, S3M
		return AUDIO_FORMAT_MOD;
	}
	if (size >= 1084) {	//MOD: znak dopiero za nazwami 31 próbek
		const uint8_t *pMark = &pData[1080];
		if ((memcmp(pMark, "M.K.", 4) == 0) || (memcmp(pMark, "M!K!", 4) == 0) || (memcmp(pMark, "FLT4", 4) == 0)
				|| ((pMark[0] >= '1') && (pMark[0] <= '9') && ((memcmp(&pMark[1], "CHN", 3) == 0)	//6CHN, 8CHN
						|| ((pMark[1] >= '0') && (pMark[1] <= '9') && (memcmp(&pMark[2], "CH", 2) == 0))))) {	//10CH...32CH
			return AUDIO_FORMAT_MOD;
		}
	}
	if ((size >= 8) && ((memcmp(pData, "RIFF", 4) == 0) || (memcmp(pData, "OggS", 4) == 0))) {	//znane, ale bez dekodera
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
 * kodek = nowy case. Dekoder, który nie poradził sobie z nagłówkiem
 * pliku (isReady() = false), usuwa od razu.
 *
 * KTO WOŁA: audioFilesPlayer::playFile().
 *
 * @param  [format] [audioFormat_t] wynik detectFormat()
 * @param  [pLimitation] [hwLimitation_t*] wynik: dlaczego sprzęt nie
 * 			zagra tego pliku; HW_LIMITATION_NONE - inny powód albo sukces
 *
 * @return [audioFilesPlayerDecoderSwitch*] dekoder, zwalnia wywołujący
 * 			(delete); nullptr - nieznany format, zły nagłówek, brak
 * 			biblioteki albo pamięci
 *******************************************************************/
audioFilesPlayerDecoderSwitch *audioFilesPlayerDecoderSwitch::createDecoder(audioFormat_t format, hwLimitation_t *pLimitation) {
	audioFilesPlayerDecoderSwitch *pDecoder = nullptr;
	*pLimitation = HW_LIMITATION_NONE;
	errno = 0;	//malloc / new ustawi ENOMEM, gdy zabraknie RAM (osobne dla każdego taska)
	switch (format) {
	case AUDIO_FORMAT_MP3:
#ifdef MINIMP3_H
		pDecoder = new (std::nothrow) audioFilesPlayerDecoderMp3();
#endif
		break;	//bez biblioteki: nullptr - plik zostanie pominięty (tak samo w każdym formacie)
	case AUDIO_FORMAT_WAV:
#ifdef dr_wav_h
		pDecoder = new (std::nothrow) audioFilesPlayerDecoderWav();
#endif
		break;
	case AUDIO_FORMAT_FLAC:
#ifdef dr_flac_h
		pDecoder = new (std::nothrow) audioFilesPlayerDecoderFlac();
#endif
		break;
	case AUDIO_FORMAT_OGG_VORBIS:
#ifdef AUDIO_CODEC_OGG_VORBIS
		pDecoder = new (std::nothrow) audioFilesPlayerDecoderOgg();
#endif
		break;
	case AUDIO_FORMAT_AAC:
#ifdef AUDIO_CODEC_AAC
		pDecoder = new (std::nothrow) audioFilesPlayerDecoderAac();
#endif
		break;
	case AUDIO_FORMAT_M4A:
#ifdef AUDIO_CODEC_M4A
		pDecoder = new (std::nothrow) audioFilesPlayerDecoderM4a();
#endif
		break;
	case AUDIO_FORMAT_OPUS:
#ifdef AUDIO_CODEC_OPUS
		pDecoder = new (std::nothrow) audioFilesPlayerDecoderOpus();
#endif
		break;
	case AUDIO_FORMAT_MIDI:
#ifdef AUDIO_CODEC_MIDI
		pDecoder = new (std::nothrow) audioFilesPlayerDecoderMidi();
#endif
		break;
	case AUDIO_FORMAT_WAVPACK:
#ifdef AUDIO_CODEC_WAVPACK
		pDecoder = new (std::nothrow) audioFilesPlayerDecoderWavpack();
#endif
		break;
	case AUDIO_FORMAT_MUSEPACK:
#ifdef AUDIO_CODEC_MUSEPACK
		pDecoder = new (std::nothrow) audioFilesPlayerDecoderMusepack();
#endif
		break;
	case AUDIO_FORMAT_TTA:
#ifdef AUDIO_CODEC_TTA
		pDecoder = new (std::nothrow) audioFilesPlayerDecoderTta();
#endif
		break;
	case AUDIO_FORMAT_SPEEX:
#ifdef AUDIO_CODEC_SPEEX
		pDecoder = new (std::nothrow) audioFilesPlayerDecoderSpeex();
#endif
		break;
	case AUDIO_FORMAT_APE:
#ifdef AUDIO_CODEC_APE
		pDecoder = new (std::nothrow) audioFilesPlayerDecoderApe();
#endif
		break;
	case AUDIO_FORMAT_WMA:
#ifdef AUDIO_CODEC_WMA
		pDecoder = new (std::nothrow) audioFilesPlayerDecoderWma();
#endif
		break;
	case AUDIO_FORMAT_MOD:
#ifdef AUDIO_CODEC_MOD
		pDecoder = new (std::nothrow) audioFilesPlayerDecoderMod();
#endif
		break;
	case AUDIO_FORMAT_SID:
#ifdef AUDIO_CODEC_SID
		pDecoder = new (std::nothrow) audioFilesPlayerDecoderSid();
#endif
		break;
	case AUDIO_FORMAT_GME:
#ifdef AUDIO_CODEC_GME
		pDecoder = new (std::nothrow) audioFilesPlayerDecoderGme();
#endif
		break;
	case AUDIO_FORMAT_UNKNOWN:
		break;	//nieznany plik - log w playFile(), plik pominięty
	case AUDIO_FORMAT_COUNT:
		assert(0);	//to nie jest format - błąd w kodzie; z NDEBUG plik zostanie pominięty
		break;
	}
	//bez default: kompilator ostrzeże o formacie bez case
	if ((pDecoder != nullptr) && pDecoder->isCpuTooSlow()) {
		*pLimitation = HW_LIMITATION_CPU;
	} else if (((pDecoder == nullptr) || !pDecoder->isReady()) && (errno == ENOMEM)) {
		*pLimitation = HW_LIMITATION_RAM;
	}
	//A7 (dekoder zabierał RAM reszcie radia): biblioteki ze zwykłym malloc() nie zostawiają zapasu na ramki I2C i logi.
	//decoderMemoryAlloc() zwraca NULL, gdy zostało mniej niż RAM_RESERVE_FOR_RADIO - dlatego przydział 1 B na próbę.
	if ((pDecoder != nullptr) && pDecoder->isReady() && (*pLimitation == HW_LIMITATION_NONE)) {
		void *pTest = decoderMemoryAlloc(1);
		if (pTest == nullptr) {
			*pLimitation = HW_LIMITATION_RAM;
		} else {
			decoderMemoryFree(pTest);
		}
	}
	if ((pDecoder != nullptr) && (!pDecoder->isReady() || (*pLimitation != HW_LIMITATION_NONE))) {
		delete pDecoder;
		pDecoder = nullptr;
	}
	return pDecoder;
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
			{ AUDIO_FORMAT_MP3,		"MP3",		true,	true,	true },
			{ AUDIO_FORMAT_WAV,		"WAV",		true,	true,	true },
			{ AUDIO_FORMAT_FLAC,	"FLAC",		true,	true,	true },
			{ AUDIO_FORMAT_OGG_VORBIS,	"OGG",		true,	true,	true },
			{ AUDIO_FORMAT_AAC,		"AAC",		true,	true,	true },
			{ AUDIO_FORMAT_M4A,		"M4A",		true,	true,	true },
			{ AUDIO_FORMAT_OPUS,	"OPUS",		true,	true,	true },
			{ AUDIO_FORMAT_MIDI,	"MIDI",		true,	true,	true },
			{ AUDIO_FORMAT_WAVPACK,	"WavPack",	true,	true,	true },
			{ AUDIO_FORMAT_MUSEPACK,	"Musepack",	true,	true,	true },
			{ AUDIO_FORMAT_TTA,	"TTA",	true,	true,	true },
			{ AUDIO_FORMAT_SPEEX,	"SPEEX",	true,	true,	true },
			{ AUDIO_FORMAT_APE,	"APE",	true,	true,	true },
			{ AUDIO_FORMAT_WMA,	"WMA",	true,	true,	true },
			{ AUDIO_FORMAT_MOD,	"MOD",	true,	true,	true },
			{ AUDIO_FORMAT_SID,	"SID",	true,	true,	true },
			{ AUDIO_FORMAT_GME,	"GME",	true,	true,	true }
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
