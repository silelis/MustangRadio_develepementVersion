/*
 * device_audioFilesPlayer_decoderTimeline.h
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_DECODERTIMELINE_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_DECODERTIMELINE_H_

#include <SileliS_code/device_audioFilesPlayer_decoderSwitch.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderFile.h>

//Wspólna część dekoderów, których biblioteka SAMA czyta plik i umie skoczyć do podanej próbki (WavPack...).
//Kodek dziedziczy po tej klasie i pisze tylko seekTo() i decodePart(). Opis: device_audioFilesPlayer_decoderTimeline.cpp.
class audioFilesPlayerDecoderTimeline : public audioFilesPlayerDecoderSwitch {
public:
	void reset(void) override { isStarted = false; }
	void decodeFrame(const uint8_t *pData, size_t size, int16_t *pPcm, frame_t *pFrame) override;
	size_t getMinInputSize(void) const override { return 4096; }	//mniej = koniec pliku
	size_t getMaxPcmSamples(void) const override { return pcmSamples; }
	bool isReady(void) const override { return totalSamples > 0; }

protected:
	static constexpr size_t PCM_SAMPLES = 4096;						//[int16_t], oba kanały
	static constexpr size_t MAX_PCM_SAMPLES = 32768;				//[int16_t], po setPcmSize()
	static constexpr uint32_t MIN_SAMPLE_RATE = 8000;				//[Hz]; tyle umie I2S
	static constexpr uint32_t MAX_SAMPLE_RATE = 96000;

	audioFilesPlayerDecoderTimeline(void);
	void setPcmSize(void);											//kodek z małymi plikami (muzyka retro): na końcu konstruktora
	//Kodek: ustawia bibliotekę na podaną próbkę; false = nie da się, koniec utworu
	virtual bool seekTo(uint64_t sample) = 0;
	//Kodek: najwyżej maxSamples próbek na kanał do pPcm (kanały na przemian); zwraca ile, 0 = koniec utworu albo błąd
	virtual size_t decodePart(int16_t *pPcm, size_t maxSamples) = 0;

	audioFilesPlayerDecoderFile file;
	uint64_t totalSamples;											//na kanał; kodek wpisuje w konstruktorze, 0 = pliku nie da się grać
	uint32_t sampleRate;											//[Hz], wpisuje kodek
	uint8_t channels;												//1 albo 2, wpisuje kodek

private:
	size_t pcmSamples;												//rozmiar bufora PCM [int16_t]
	uint64_t playedSamples;
	uint64_t startSamples;											//od którego miejsca gra (start, skok, wznowienie)
	uint64_t acknowledgedBytes;										//ile bajtów oddano odtwarzaczowi od startSamples
	bool isStarted;													//false = po reset(): ustawić miejsce według czasu
};

#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_DECODERTIMELINE_H_ */
