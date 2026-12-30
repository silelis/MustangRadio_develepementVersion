/*
 * device_audioFilesPlayer_mp3.cpp
 *
 *  Created on: Dec 29, 2026
 *      Author: dbank
 *
 * Dekoder MP3 odtwarzacza plików audio. Biblioteka minimp3 (licencja CC0):
 * Middlewares/Third_Party/minimp3 - pliki autora bez zmian,
 * https://github.com/lieff/minimp3, commit
 * 928adbca79502dbeb4cd6dc8194c31c36228e221.
 *
 * Kod biblioteki kompiluje się TYLKO w tym pliku (MINIMP3_IMPLEMENTATION).
 */

#include <SileliS_code/device_audioFilesPlayer_decoderSwitch.h>	//minimp3.h, jeśli jest

#ifdef MINIMP3_H	//brak biblioteki minimp3 na dysku = plik pusty

#pragma GCC optimize ("O2")	//także w Debug (-O0): bez optymalizacji dekodowanie może nie nadążyć za graniem

#define MINIMP3_IMPLEMENTATION	//drugie dołączenie minimp3.h: teraz z kodem dekodera
#include "../../../../../Middlewares/Third_Party/minimp3/minimp3.h"
#include <SileliS_code/device_audioFilesPlayer_codecs/mp3/device_audioFilesPlayer_mp3.h>
#include <assert.h>

/********************************************************************
 * @brief  Konstruktor: dekoder gotowy na początek pliku
 *******************************************************************/
audioFilesPlayerDecoderMp3::audioFilesPlayerDecoderMp3(void) {
	reset();
}

/********************************************************************
 * @brief  Zeruje stan dekodera
 *
 * PO CO: ramka MP3 korzysta z danych poprzednich ramek. Po zmianie pliku
 * albo miejsca w pliku stare dane dałyby zakłócenie.
 *
 * @param  NONE
 *
 * @return NONE
 *******************************************************************/
void audioFilesPlayerDecoderMp3::reset(void) {
	mp3dec_init(&decoder);
}

/********************************************************************
 * @brief  Dekoduje jedną ramkę MP3
 *
 * Sam szuka początku ramki. Zawsze przesunąć wejście o bytesUsed, także
 * przy samples = 0 (pominięte dane bez dźwięku).
 *
 * @param  [pData] [const uint8_t*] ciągłe dane pliku
 * @param  [size] [size_t] liczba bajtów: co najmniej getMinInputSize(),
 * 			mniej tylko na końcu pliku. Ucięta ramka w środku pliku
 * 			kasuje stan dekodera (słyszalna przerwa)
 * @param  [pPcm] [int16_t*] wynik, getMaxPcmSamples() próbek
 * @param  [pFrame] [frame_t*] wynik: parametry ramki
 *
 * @return NONE
 *
 * @note   Ok. 17,5 KB stosu taska (kompilator, -fstack-usage) - wołać
 * 			tylko z taska dekodera.
 *******************************************************************/
void audioFilesPlayerDecoderMp3::decodeFrame(const uint8_t *pData, size_t size, int16_t *pPcm, frame_t *pFrame) {
	assert(pData);
	assert(pPcm);
	assert(pFrame);
	mp3dec_frame_info_t info = { };
	const int samples = mp3dec_decode_frame(&decoder, pData, (int) size, pPcm, &info);
	pFrame->bytesUsed = info.frame_bytes;
	pFrame->samples = samples;
	pFrame->channels = info.channels;
	pFrame->sampleRate = info.hz;
	pFrame->bitrate = info.bitrate_kbps;
}

#endif /* MINIMP3_H */
