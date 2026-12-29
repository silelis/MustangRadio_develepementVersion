/*
 * device_audioFilesPlayer.h
 *
 *  Created on: Dec 27, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_H_
#define INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_H_

#include <SileliS_code/enums_structs/device_audioFilesPlayer_enums_structs.h>
															//typy klasy, przełączniki Debug
#include <SileliS_code/CircularBuffer_threadSafe.h>
#include "task.h"

//Odtwarzacz plików audio z USB / SD (KONTEKST_MP3.md 9.2 B). Obiekt istnieje tylko w menu USB / SD (Init -> DestroyInit);
//dane audioFilesMedia leżą w radioStruct.audioDevices.mp3Player - istnieją zawsze.
//Enumy i struktury: device_audioFilesPlayer_enums_structs.h - są częścią klasy (audioFilesPlayer::audioFilesMedia itd.).
class audioFilesPlayer : public audioFilesPlayerTypes {
public:
	audioFilesPlayer(audioFilesMedia *pMedia, fatfsMedia *pStorageDevice);
															//pMedia - radioStruct.audioDevices.mp3Player; pStorageDevice - fatfsMedia::getDevice()
	~audioFilesPlayer();									//kończy taski, potem i2sOff() - piny I2S zawsze wracają do high-Z
	bool isReady(void) const { return workingVariables.createdTaskCount == TASK_COUNT; }
															//false = brak pamięci na taski, obiekt usunąć

	//polecenia klawiszy (task menu): nie czekają na kartę ani na dźwięk, wykonuje je audioDecodeTask
	void togglePause(void);									//pauza / graj dalej
	void playNextFile(void);								//następny plik; w pauzie - od razu gra
	void playPreviousFile(void);							//po 3 s grania początek pliku, wcześniej poprzedni; w pauzie - od razu gra
	void fastForward(void);									//jeden skok w przód; w pauzie - od razu gra
	void fastRewind(void);									//jeden skok w tył; w pauzie - od razu gra
	void toggleRandom(void);								//losowo / po kolei; działa od następnego pliku

private:
	static constexpr size_t I2S_BUFFER_HALF_SIZE = 8192;	//[B]; 2048 próbek stereo 16 bit = 46 ms przy 44,1 kHz
	static constexpr size_t FILE_BUFFER_HALF_SIZE = 16384;	//[B]; ok. 0,4 s MP3 320 kbit/s
	static constexpr size_t FILE_BUFFER_RESERVE = 4096;		//[B] przed pierwszą połową: końcówka ramki z granicy 2 -> 1
	static constexpr uint8_t TASK_COUNT = 2;				//fileReadTask + audioDecodeTask
	static constexpr uint32_t RESTART_FILE_AFTER_S = 3;		//[s] klawisz "poprzedni": po tylu sekundach grania - początek tego samego pliku
	static constexpr uint32_t FFORWARD_FREWIND_STEP_TIME_S = 3;
															//[s] skok przewijania na jedno powtórzenie długiego naciśnięcia (co 750 ms)

	bool i2sOn(void);										//piny -> I2S1; tylko przy łączu UP i pinach I2S ESP32 w high-Z (inaczej log, false)
	void i2sOff(void);										//stop DMA i I2S1, piny -> high-Z
	bool i2sSetSampleRate(uint32_t sampleRate);				//8000 - 96000 Hz; po i2sOn(), przed startem DMA
	bool i2sStartDma(void);									//start dźwięku; wcześniej zapełnić obie połowy i2sBuffer
	void i2sStopDma(void);									//stop dźwięku, piny zostają I2S
	uint8_t *waitForI2sFreeHalf(void);						//wolna połowa i2sBuffer; nullptr = stop albo błąd DMA

	bool startFileReading(const char *pPath, uint64_t offset, uint64_t *pFileSize);
															//otwiera plik i budzi fileReadTask
	void stopFileReading(void);								//zatrzymuje fileReadTask i zamyka plik
	void fileReadTask(void);								//task 1: plik z karty -> fileBuffer
	void audioDecodeTask(void);								//task 2: fileBuffer -> dekoder -> i2sBuffer
	void stopTasks(void);									//kończy oba taski (destruktor)
	void sendCommand(playerCommand_t command, const char *pName);
															//wspólna część klawiszy zmiany pliku i przewijania; task menu

	//wszystkie poniższe: tylko audioDecodeTask
	bool isMediaReady(void) const;							//karta włożona, przeskanowana i ma pliki audio
	FRESULT selectFile(void);								//który plik gra teraz -> filePath
	void changeFile(playerCommand_t command);				//który plik następny: klawisz, koniec pliku albo uszkodzony
	void goToPreviousFile(void);							//cofa dirIdx / fileIdx o jeden plik
	playResult_t playFile(const char *pPath);				//cały plik: otwarcie, granie, zamknięcie
	bool resumeFile(uint64_t *pFileSize);					//otwarty plik: przejście do punktu wznowienia, jeżeli go dotyczy
	void saveResumePoint(void);								//wyjście z menu: zapamiętuje, gdzie skończyło się granie
	playResult_t decodeFile(audioFilesPlayerDecoderSwitch *pDecoder, int16_t *pPcm, uint64_t audioStart);
															//pętla: ramka -> I2S
	bool loadFileData(size_t minSize);						//co najmniej minSize ciągłych bajtów w fileData
	bool seekFile(audioFilesPlayerDecoderSwitch *pDecoder, uint64_t filePosition);
															//gra dalej ten sam plik od podanego bajtu
	void consumeFileData(size_t size);						//zużyte bajty
	bool skipId3Tag(const char *pPath);						//omija blok ID3 (tytuł, wykonawca, obrazek okładki) - to nie jest dźwięk
	void refreshLed3(void);									//zgłasza taskowi menu przeliczenie led3
	void setPlayError(bool isError);						//zapis isPlayError + led3
	bool prepareI2s(uint32_t sampleRate);					//częstotliwość pliku; ta sama - DMA gra dalej, najpierw połowa ciszy
	static void convertMonoToStereo(int16_t *pPcm, size_t samples);
	bool writeStereoToI2s(const int16_t *pPcm, size_t samples);
	bool playI2sHalf(bool isFileEnd);						//oddaje połowę do zagrania, startuje DMA

	audioFilesMedia *pMedia;
	fatfsMedia *pStorageDevice;								//nośnik, z którego gra odtwarzacz (USB albo SD) - obiekt static, nie zwalniać
	CircularBuffer i2sBuffer;								//PCM 16 bit stereo: pisze task dekodera, czyta DMA
	CircularBuffer fileBuffer;								//skompresowane dane pliku: pisze fileReadTask, czyta audioDecodeTask

	semaphores_t semaphores;
	workingVariables_t workingVariables;
	fileData_t fileData;									//tylko audioDecodeTask
	i2sWrite_t i2sWrite;									//tylko audioDecodeTask
	static constexpr const char *TAG = "Audio files player log:";
};

#endif /* INC_SILELIS_CODE_DEVICE_AUDIOFILESPLAYER_H_ */
