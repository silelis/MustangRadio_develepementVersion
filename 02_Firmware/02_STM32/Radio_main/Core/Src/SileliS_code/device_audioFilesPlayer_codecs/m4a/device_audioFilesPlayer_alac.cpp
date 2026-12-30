/*
 * device_audioFilesPlayer_alac.cpp
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Dekoder ALAC (Apple Lossless) dla plików M4A. Biblioteka i licencja: patrz
 * device_audioFilesPlayer_alacLibrary.c.
 *
 * BEZPIECZEŃSTWO: biblioteka wierzy liczbie próbek zapisanej w ramce i przy
 * uszkodzonym pliku pisałaby za swoimi buforami. Dlatego decode() sprawdza
 * początek ramki sam, zanim ją odda.
 */

#include <SileliS_code/device_audioFilesPlayer_codecs/m4a/device_audioFilesPlayer_alac.h>

#if __has_include("../../../../../Middlewares/Third_Party/alac/ALACDecoder.h")	//brak biblioteki na dysku = plik pusty

#pragma GCC optimize ("O2", "no-strict-aliasing")	//także w Debug (-O0): bez optymalizacji dekodowanie może nie nadążyć za graniem

#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <new>
#include "../../../../../Middlewares/Third_Party/alac/ALACDecoder.cpp"

audioFilesPlayerAlacCore::audioFilesPlayerAlacCore(void) :
		pDecoder(nullptr), pInput(nullptr), pOutput(nullptr), maxFrameSize(0), blockSamples(0), channels(0), bitDepth(0), sampleRate(0) {
}

audioFilesPlayerAlacCore::~audioFilesPlayerAlacCore(void) {
	delete pDecoder;
	free(pInput);
	free(pOutput);
}

/********************************************************************
 * @brief  Uruchamia dekoder; wywołać raz
 *
 * @param  [pCookie] [uint8_t*] ALACSpecificConfig (24 B)
 *
 * @return [bool] false - nieobsługiwany albo brak pamięci
 *******************************************************************/
bool audioFilesPlayerAlacCore::configure(uint8_t *pCookie, size_t cookieSize) {
	assert(pCookie);
	assert(pDecoder == nullptr);
	if (cookieSize < CONFIG_SIZE) {
		return false;
	}
	blockSamples = ((uint32_t) pCookie[0] << 24) | ((uint32_t) pCookie[1] << 16) | ((uint32_t) pCookie[2] << 8) | pCookie[3];
	bitDepth = pCookie[5];
	channels = pCookie[9];
	sampleRate = ((uint32_t) pCookie[20] << 24) | ((uint32_t) pCookie[21] << 16) | ((uint32_t) pCookie[22] << 8) | pCookie[23];
	if ((blockSamples < 64) || (blockSamples > 16384) || (channels == 0) || (channels > 2) || ((bitDepth != 16) && (bitDepth != 20) && (bitDepth != 24) && (bitDepth != 32))) {
		return false;
	}
	const size_t pcmSize = blockSamples * channels * 4;
	maxFrameSize = pcmSize + 64;	//ramka nieskompresowana + nagłówki
	pInput = (uint8_t*) calloc(maxFrameSize * 2, 1);	//x2: w uszkodzonej ramce biblioteka może czytać dalej niż jej koniec
	pOutput = (uint8_t*) malloc(pcmSize);
	pDecoder = new (std::nothrow) ALACDecoder();
	return (pInput != nullptr) && (pOutput != nullptr) && (pDecoder != nullptr) && (pDecoder->Init(pCookie, CONFIG_SIZE) == ALAC_noErr);
}

/********************************************************************
 * @brief  Dekoduje ramkę wpisaną do getInputBuffer()
 *
 * Początek ramki: 3 bity rodzaj (0 = mono, 1 = stereo), 4 numer, 12 zer, 1
 * "własna liczba próbek", 2 + 1 bit opcje, a potem ewentualnie ta liczba (32).
 *
 * @return [uint32_t] próbki na kanał; 0 - ramka uszkodzona
 *******************************************************************/
uint32_t audioFilesPlayerAlacCore::decode(size_t frameSize) {
	if ((frameSize < 8) || (frameSize > maxFrameSize) || ((pInput[0] >> 5) != (channels - 1))) {
		return 0;
	}
	if ((pInput[2] & 0x10) != 0) {	//bit 19
		uint32_t samples = 0;
		for (size_t bit = 23; bit < 55; bit++) {
			samples = (samples << 1) | ((pInput[bit / 8] >> (7 - bit % 8)) & 1u);
		}
		if ((samples == 0) || (samples > blockSamples)) {
			return 0;
		}
	}
	BitBuffer bits;
	BitBufferInit(&bits, pInput, (uint32_t) frameSize);
	uint32_t samples = 0;
	if (pDecoder->Decode(&bits, pOutput, blockSamples, channels, &samples) != ALAC_noErr) {
		return 0;
	}
	return (samples <= blockSamples) ? samples : 0;
}

/********************************************************************
 * @brief  Kawałek ostatniej ramki jako 16 bit
 *******************************************************************/
void audioFilesPlayerAlacCore::getPcm(uint32_t first, uint32_t count, int16_t *pPcm) const {
	const size_t sampleSize = (bitDepth == 16) ? 2 : ((bitDepth == 32) ? 4 : 3);	//20 bit: w 3 bajtach, wyrównane w górę
	const uint8_t *pSource = &pOutput[first * channels * sampleSize + sampleSize - 2];	//2 najstarsze bajty, little endian
	for (uint32_t i = 0; i < count * channels; i++) {
		pPcm[i] = (int16_t) (pSource[0] | (pSource[1] << 8));
		pSource += sampleSize;
	}
}

#endif /* __has_include */
