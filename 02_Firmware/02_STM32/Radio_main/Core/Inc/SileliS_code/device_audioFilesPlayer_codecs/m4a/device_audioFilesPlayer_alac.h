/*
 * device_audioFilesPlayer_alac.h
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_ALAC_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_ALAC_H_

#include <stddef.h>
#include <stdint.h>

#if __has_include("../../../../../Middlewares/Third_Party/alac/ALACDecoder.h")		//brak biblioteki na dysku = plik pusty
class ALACDecoder;

//Dekoder ALAC (Apple Lossless), bez formatu pliku - używa go M4A. Opis: device_audioFilesPlayer_alac.cpp.
class audioFilesPlayerAlacCore {
public:
	audioFilesPlayerAlacCore(void);
	~audioFilesPlayerAlacCore(void);
	bool configure(uint8_t *pCookie, size_t cookieSize);			//nagłówek ALAC z pliku; false = nieobsługiwany albo brak pamięci
	uint8_t *getInputBuffer(void) { return pInput; }				//tu wpisać ramkę, najwyżej getMaxFrameSize()
	size_t getMaxFrameSize(void) const { return maxFrameSize; }
	uint32_t decode(size_t frameSize);								//ramka z getInputBuffer(); zwraca próbki na kanał, 0 = uszkodzona
	void getPcm(uint32_t first, uint32_t count, int16_t *pPcm) const;	//kawałek ostatniej ramki, 16 bit
	uint32_t getChannels(void) const { return channels; }
	uint32_t getSampleRate(void) const { return sampleRate; }

private:
	static constexpr size_t CONFIG_SIZE = 24;						//[B]
	ALACDecoder *pDecoder;
	uint8_t *pInput;
	uint8_t *pOutput;
	size_t maxFrameSize;											//[B]
	uint32_t blockSamples;											//na kanał, w ramce
	uint32_t channels;
	uint32_t bitDepth;
	uint32_t sampleRate;
};

#endif /* __has_include */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_ALAC_H_ */
