/*
 * device_audioFilesPlayer_midi.h
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_MIDI_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_MIDI_H_

#include <SileliS_code/device_audioFilesPlayer_decoderSwitch.h>
#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderFile.h>

#ifdef AUDIO_CODEC_MIDI		//brak biblioteki na dysku = plik pusty

//Syntezator plików MIDI - biblioteka Sonivox EAS. Opis: device_audioFilesPlayer_midi.cpp.
class audioFilesPlayerDecoderMidi : public audioFilesPlayerDecoderSwitch {
public:
	audioFilesPlayerDecoderMidi(void);
	~audioFilesPlayerDecoderMidi(void) override;
	void reset(void) override { isStarted = false; }
	void decodeFrame(const uint8_t *pData, size_t size, int16_t *pPcm, frame_t *pFrame) override;
	size_t getMinInputSize(void) const override { return 4096; }	//jak w M4A: mniej = koniec pliku
	size_t getMaxPcmSamples(void) const override { return pcmSamples; }
	bool isReady(void) const override { return totalSamples > 0; }

private:
	static constexpr size_t MIN_PCM_SAMPLES = 4096;					//[int16_t], oba kanały
	static constexpr size_t MAX_PCM_SAMPLES = 32768;
	static constexpr size_t CACHE_SIZE = 256;						//[B]; biblioteka czyta plik po bajcie
	static constexpr uint32_t TAIL_TIME_MS = 1000;					//wybrzmienie po ostatniej nucie

	static constexpr uint32_t MAX_EMPTY_CALLS = 1000;				//tyle wywołań z rzędu bez dźwięku = plik uszkodzony

	static int readAt(void *pHandle, void *pBuffer, int offset, int size);
	static int getFileSize(void *pHandle);
	bool openFile(void);
	bool findMidi(void);
	void start(void);

	audioFilesPlayerDecoderFile file;
	uint8_t cache[CACHE_SIZE];
	uint64_t cachePosition;
	size_t cacheFill;
	uint64_t midiStart;												//w pliku; za nagłówkiem RIFF (RMID), jeśli jest
	uint64_t midiSize;												//[B]
	void *pSynth;													//EAS_DATA_HANDLE
	void *pStream;													//EAS_HANDLE
	uint32_t sampleRate;											//[Hz]
	size_t blockSamples;											//tyle na kanał liczy biblioteka w jednym wywołaniu
	size_t pcmSamples;												//[int16_t] na jedno decodeFrame()
	uint64_t totalSamples;											//długość utworu na kanał; 0 = pliku nie da się grać
	uint64_t playedSamples;
	uint64_t startSamples;											//od którego miejsca gra (start, skok, wznowienie)
	uint64_t acknowledgedBytes;										//ile bajtów oddano odtwarzaczowi od startSamples
	bool isStarted;													//false = po reset(): ustawić miejsce według czasu
};

#endif /* AUDIO_CODEC_MIDI */
#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_MIDI_H_ */
