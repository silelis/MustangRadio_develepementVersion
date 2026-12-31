/*
 * device_audioFilesPlayer_decoderEmulator.h
 *
 *  Created on: Dec 31, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_DECODEREMULATOR_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_DECODEREMULATOR_H_

#include <SileliS_code/device_audioFilesPlayer_codecs/common/device_audioFilesPlayer_decoderTimeline.h>

//Baza dekoderów, które udają dawny komputer albo konsolę (SID, gry). Opis: device_audioFilesPlayer_decoderEmulator.cpp.
class audioFilesPlayerDecoderEmulator : public audioFilesPlayerDecoderTimeline {
public:
	~audioFilesPlayerDecoderEmulator(void) override;

protected:
	static constexpr uint32_t PLAY_SECONDS = 180;					//[s]; gdy plik nie ma zapisanego końca (użytkownik 2026-12-31)

	audioFilesPlayerDecoderEmulator(void);
	bool addState(void *pMemory, size_t size);						//kodek: każdy kawałek pamięci, który zmienia się w czasie grania
	bool startPlaying(uint32_t hz, uint8_t channelCount, uint64_t samples);	//kodek: na końcu konstruktora, po addState()

	virtual void generate(int16_t *pPcm, size_t samples) = 0;		//kodek: następne próbki (na kanał)
	virtual size_t getBufferedSamples(void) { return 0; }			//kodek: ile gotowych próbek czeka w bibliotece; po ich oddaniu zapis stanu jest mały
	virtual void syncState(void) { }								//kodek: przed zapisem i odtworzeniem stanu

private:
	struct snapshot_t;												//stan w jednej chwili: tylko strony zmienione od początku utworu
	struct region_t {
		uint8_t *pMemory;
		uint8_t *pStart;											//kopia z początku utworu
		size_t size;
	};
	static constexpr size_t PAGE_SIZE = 256;						//[B]
	static constexpr size_t MAX_REGIONS = 32;
	static constexpr size_t MAX_SNAPSHOTS = 64;
	static constexpr size_t MAX_SNAPSHOT_BYTES = 256 * 1024;		//wszystkie zapisy razem
	static constexpr uint32_t MAX_SILENCE_SECONDS = 8;				//dłuższa cisza = koniec utworu
	static constexpr int SILENCE_RANGE = 16;						//tyle najwyżej zmienia się dźwięk w ciszy
	static constexpr uint32_t SNAPSHOT_SECONDS = 5;					//na początku; patrz thinSnapshots()

	bool seekTo(uint64_t sample) override;
	size_t decodePart(int16_t *pPcm, size_t maxSamples) override;
	void play(int16_t *pPcm, size_t samples);
	snapshot_t *saveState(void);
	void restoreState(const snapshot_t *pSnapshot);
	void thinSnapshots(void);

	region_t regions[MAX_REGIONS];
	size_t regionCount;
	snapshot_t *pSnapshots[MAX_SNAPSHOTS];							//[i] = pierwszy zapis po i * snapshotSamples próbkach; nullptr = tam jeszcze nie grało
	size_t snapshotBytes;
	uint64_t snapshotSamples;										//odstęp między zapisami
	uint64_t nextSample;											//próbka, którą odda następny play()
	uint64_t silentSamples;											//od ilu próbek trwa cisza
};

#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_DECODEREMULATOR_H_ */
