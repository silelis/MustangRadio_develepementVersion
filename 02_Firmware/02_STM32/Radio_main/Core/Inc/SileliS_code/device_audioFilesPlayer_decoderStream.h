/*
 * device_audioFilesPlayer_decoderStream.h
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_DECODERSTREAM_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_DECODERSTREAM_H_

#include <SileliS_code/device_audioFilesPlayer_decoderSwitch.h>
#include <SileliS_code/device_audioFilesPlayer_decoderFile.h>

//Wspólna część dekoderów, których biblioteka SAMA prosi o dane albo potrzebuje więcej niż 4096 B naraz (FLAC, OGG, Opus...).
//Kodek dziedziczy po tej klasie i pisze tylko decodeStream() i restartStream(). Opis: device_audioFilesPlayer_decoderStream.cpp.
class audioFilesPlayerDecoderStream : public audioFilesPlayerDecoderSwitch {
public:
	~audioFilesPlayerDecoderStream(void) override;
	void reset(void) override;
	void decodeFrame(const uint8_t *pData, size_t size, int16_t *pPcm, frame_t *pFrame) override;
	size_t getMinInputSize(void) const override { return MIN_INPUT_SIZE; }

protected:
	static constexpr size_t MIN_INPUT_SIZE = 4096;					//[B]; najwięcej, ile odtwarzacz obiecuje w jednym kawałku (FILE_BUFFER_RESERVE)

	audioFilesPlayerDecoderStream(void);
	bool allocateInput(size_t size);								//size: z ilu bajtów na zapas biblioteka zdekoduje następny kawałek dźwięku
	//Kodek: następny kawałek dźwięku do pPcm, najwyżej getMaxPcmSamples() próbek. Wpisuje samples, channels, sampleRate; samples = 0 - jeszcze nic.
	virtual void decodeStream(int16_t *pPcm, frame_t *pFrame) = 0;
	virtual void restartStream(void) = 0;							//nowe miejsce w pliku: wyzerować bibliotekę; dane mogą zaczynać się w środku ramki

	const uint8_t *getInput(void) const { return &pInput[inputUsed]; }
	size_t getInputSize(void) const { return inputFill - inputUsed; }
	void useInput(size_t size);
	size_t readInput(void *pBuffer, size_t size);					//kopiuje i zużywa; zwraca ile było
	bool isInputEnd(void) const { return isFileEnd; }				//true = w buforze jest już wszystko do końca pliku

	audioFilesPlayerDecoderFile file;
	uint64_t headerSize;											//[B] od getAudioStart(): tyle pominąć na początku pliku

private:
	static constexpr size_t LAST_PART_SIZE = 1024;					//[B] tyle danych zostawia zawsze w odtwarzaczu, dopóki plik się nie kończy
	static constexpr size_t EXTRA_SIZE = 256;						//[B] zapas bufora: po bajcie na wywołanie, które nic nie zużyło

	uint8_t *pInput;
	size_t inputSize;
	size_t inputFill;												//ile bajtów jest w pInput
	size_t inputUsed;												//ile z nich biblioteka już zużyła
	size_t copiedAhead;												//ile pierwszych bajtów z pData jest już w pInput
	uint64_t skipBytes;
	uint64_t usedBytes;												//od reset(): zużyte bajty i próbki - średni bitrate
	uint64_t decodedSamples;
	bool isStarted;													//false = po reset(): zacząć od nowa
	bool isRestartNeeded;
	bool isFileEnd;
};

#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_DECODERSTREAM_H_ */
