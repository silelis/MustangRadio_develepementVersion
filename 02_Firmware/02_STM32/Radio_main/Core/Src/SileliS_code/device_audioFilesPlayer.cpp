/*
 * device_audioFilesPlayer.cpp
 *
 *  Created on: Dec 27, 2026
 *      Author: dbank
 */

#include <SileliS_code/device_audioFilesPlayer.h>
#include <SileliS_code/menu_radioMegaStruct.h>	//radioStruct - stan pinów I2S ESP32
#include "SileliS_code/tasksFunctions.h"	//isEsp32LinkUp()
#include "myPrintfTask/myPrintfTask.h"
#include "i2s.h"	//MX_I2S1_Init(), hi2s1
#include "hwConfigFile.h"	//DMA_NOCACHE
#include <assert.h>
#include <string.h>	//memset
#include <new>		//std::nothrow

extern myPrintfTask *pPrintf;
extern radioMegaStruct radioStruct;	//tasksFunctions.cpp

DMA_NOCACHE static uint8_t i2sMemory[CircularBuffer::HALF_COUNT * 8192];	//pamięć i2sBuffer; BEZ CACHE: DMA I2S czyta z RAM - z cache mogłoby wysłać stare próbki (trzaski)
DMA_NOCACHE static uint8_t fileMemory[4096 + CircularBuffer::HALF_COUNT * 16384];	//zapas + pamięć fileBuffer; BEZ CACHE: DMA karty pisze do RAM - z cache dekoder mógłby dostać stare dane pliku
static CircularBuffer *volatile pI2sDmaBuffer = nullptr;	//bufor grany przez DMA (dla przerwań); nullptr = DMA stoi

/********************************************************************
 * @brief  Konstruktor: tworzy bufory, semafory i dwa taski; I2S nie włącza
 *
 * DROGA DŹWIĘKU:
 * karta -> fileReadTask -> fileBuffer -> audioDecodeTask -> i2sBuffer
 * -> DMA -> I2S1 -> DAC
 *
 * PO CO dwa taski: odczyt z karty potrafi czekać nawet ok. 1 s. Osobny
 * task czyta na zapas, a dekoder pracuje dalej z danych w buforze.
 *
 * BUFORY: każdy ma dwie połowy. Jedna strona zapisuje pierwszą, gdy
 * druga strona czyta drugą, potem zamiana. fileBuffer 2 x 16 KB - bajty
 * pliku (np. MP3), i2sBuffer 2 x 8 KB - gotowy dźwięk PCM.
 *
 * SEMAFORY BUFORÓW (wewnątrz CircularBuffer, po dwa na każdą połowę):
 * - "wolna": czytający zużył połowę - zapisujący może ją wypełnić,
 * - "pełna": zapisujący skończył - czytający może ją brać.
 * Kto nie ma swojej połowy, śpi na semaforze i nie zajmuje procesora.
 * W i2sBuffer czytającym jest DMA: "wolna" daje przerwanie po zagraniu
 * połowy, a na "pełna" DMA nie czeka - bez danych gra zera (cisza).
 *
 * SEMAFORY ODTWARZACZA (polecenia między taskami):
 * - fileReadStartSemaphore: dekoder -> odczyt, "plik otwarty, czytaj",
 * - fileReadDoneSemaphore: odczyt -> dekoder, "skończyłem, zamknij plik",
 * - fatfsMedia::wakePlayer(): budzi dekoder, "karta się zmieniła albo
 *   jest polecenie" (semafor leży w fatfsMedia),
 * - tasksEndedSemaphore: taski -> destruktor, "już mnie nie ma".
 *
 * CZYTANIE PLIKU KROK PO KROKU:
 * 1. audioDecodeTask woła startFileReading(): bufor pusty, plik otwarty,
 *    fileReadStartSemaphore.
 * 2. fileReadTask budzi się i wypełnia połowę 1 (waitForFree(),
 *    readFile(), commitWrite()), potem połowę 2, potem śpi.
 * 3. audioDecodeTask bierze połowę (waitForFull()), dekoduje ją i oddaje
 *    (release()) - to budzi fileReadTask, który czyta dalszy ciąg.
 * 4. Koniec pliku: ostatnia połowa ma znacznik isLast i liczbę ważnych
 *    bajtów; fileReadTask daje fileReadDoneSemaphore i czeka na nowy plik.
 * 5. audioDecodeTask woła stopFileReading() - zamyka plik.
 *
 * START DŹWIĘKU: i2sOn(), częstotliwość z nagłówka pliku
 * (i2sSetSampleRate()), obie połowy i2sBuffer pełne, dopiero potem
 * i2sStartDma(). Tempo nadaje DMA: zwalnia połowę i2sBuffer, to budzi
 * dekoder, a ten zwalnia fileBuffer i budzi odczyt.
 *
 * BŁĘDY I STOP: abort() budzi śpiących na buforze, dostają nullptr i
 * przerywają pracę.
 * - błąd odczytu / wyjęta karta: fileReadTask, powód w fileReadResult,
 * - błąd DMA: przerwanie HAL_I2S_ErrorCallback(), log w
 *   waitForI2sFreeHalf(),
 * - wyjście z menu: stopTasks() w destruktorze.
 *
 * @param  [pMedia] [audioFilesMedia*] radioStruct.audioDevices.mp3Player
 * @param  [pStorageDevice] [fatfsMedia*] nośnik USB / SD (fatfsMedia::getDevice())
 *
 * @note   Po utworzeniu sprawdzić isReady(). Priorytety: odczyt +2,
 * 			dekoder +1. Odczyt jest wyżej, bo krótko zleca DMA i śpi.
 *******************************************************************/
audioFilesPlayer::audioFilesPlayer(audioFilesMedia *pMedia, fatfsMedia *pStorageDevice) :
		i2sBuffer(i2sMemory, I2S_BUFFER_HALF_SIZE), fileBuffer(&fileMemory[FILE_BUFFER_RESERVE], FILE_BUFFER_HALF_SIZE) {
	static_assert(sizeof(i2sMemory) == CircularBuffer::HALF_COUNT * I2S_BUFFER_HALF_SIZE);
	static_assert(sizeof(fileMemory) == FILE_BUFFER_RESERVE + CircularBuffer::HALF_COUNT * FILE_BUFFER_HALF_SIZE);
	assert(pMedia);
	assert(pStorageDevice);
	this->pMedia = pMedia;
	this->pStorageDevice = pStorageDevice;
	this->pMedia->isPlayError = false;
	this->pMedia->audioPlayRandom = false;	//każde wejście do SD / USB zaczyna po kolei; losowość z SD nie przechodzi na USB
	this->semaphores.fileReadStartSemaphore = xSemaphoreCreateBinaryStatic(&this->semaphores.fileReadStartSemaphoreMemory);
	this->semaphores.fileReadDoneSemaphore = xSemaphoreCreateBinaryStatic(&this->semaphores.fileReadDoneSemaphoreMemory);
	this->semaphores.tasksEndedSemaphore = xSemaphoreCreateCountingStatic(TASK_COUNT, 0, &this->semaphores.tasksEndedSemaphoreMemory);
	//taski na końcu - od razu używają pól obiektu
	if (xTaskCreate([](void *pPlayer) { static_cast<audioFilesPlayer*>(pPlayer)->fileReadTask(); }, "fileRead", 5*128, this, tskIDLE_PRIORITY + 2, NULL) == pdPASS) {
		this->workingVariables.createdTaskCount++;
	}
	if (xTaskCreate([](void *pPlayer) { static_cast<audioFilesPlayer*>(pPlayer)->audioDecodeTask(); }, "audioDecode", 48*128, this, tskIDLE_PRIORITY + 1, NULL) == pdPASS) {	//24 KB: minimp3 potrzebuje ok. 17,5 KB
		this->workingVariables.createdTaskCount++;
	}
}

/********************************************************************
 * @brief  Destruktor: kończy taski, zamyka plik, oddaje szynę I2S
 *
 * PO CO ta kolejność: najpierw taski, bo używają buforów, pliku i I2S.
 * Dopiero potem stop DMA i high-Z - szynę może przejąć ESP32 (BT).
 *
 * @note   Czeka na trwający odczyt pliku (karta SD do ok. 1 s).
 *******************************************************************/
audioFilesPlayer::~audioFilesPlayer() {
	this->stopTasks();
	this->i2sOff();
	vSemaphoreDelete(this->semaphores.fileReadStartSemaphore);
	vSemaphoreDelete(this->semaphores.fileReadDoneSemaphore);
	vSemaphoreDelete(this->semaphores.tasksEndedSemaphore);
}

/********************************************************************
 * @brief  Włącza I2S1: piny PA4 / PA5 / PA7 z high-Z na I2S
 *
 * PO CO warunki: szyna I2S -> DAC jest wspólna z ESP32 - dwa układy
 * nadające naraz mogą się uszkodzić. Łącze UP gwarantuje, że ESP32 po
 * restarcie STM32 ustawił już high-Z (stm32Link::handleSync).
 *
 * @return [bool]
 * @retval [true] I2S włączone (także gdy było włączone wcześniej)
 * @retval [false] łącze DOWN albo ESP32 nie jest w high-Z - piny bez zmian
 *
 * @note   Tylko audioDecodeTask (i2sOff() także destruktor, gdy tasków
 * 			już nie ma) - dlatego przełączanie pinów nie potrzebuje blokady.
 * 			Po odmowie dekoder śpi; budzi go odpowiedź ESP32 o pinach I2S
 * 			albo ReturnInit po powrocie łącza.
 *******************************************************************/
bool audioFilesPlayer::i2sOn(void) {
	if (this->pMedia->stm32I2sPinsState == STM32_I2S_PINS_ACTIVE) {
		return true;
	}
	if ((isEsp32LinkUp() == false) || (radioStruct.audioDevices.bluetooth.highZstateState != highZenabled)) {
		pPrintf->feedPrintf("%s I2S NOT on - ESP32 link up: %d, ESP32 i2s pins state: %d", TAG, (int) isEsp32LinkUp(), (int) radioStruct.audioDevices.bluetooth.highZstateState);
		return false;
	}
	MX_I2S1_Init();
	this->pMedia->stm32I2sPinsState = STM32_I2S_PINS_ACTIVE;
	pPrintf->feedPrintf("%s STM32 I2S pins: high-Z -> I2S", TAG);
	return true;
}

/********************************************************************
 * @brief  Wyłącza I2S1: stop DMA, piny PA4 / PA5 / PA7 -> high-Z
 *
 * @note   Kolejność obowiązkowa: najpierw DMA, potem I2S.
 *******************************************************************/
void audioFilesPlayer::i2sOff(void) {
	if (this->pMedia->stm32I2sPinsState == STM32_I2S_PINS_HIGH_Z) {
		return;
	}
	this->i2sStopDma();
	HAL_I2S_DeInit(&hi2s1);	//HAL_I2S_MspDeInit() -> HAL_GPIO_DeInit() = high-Z
	this->pMedia->stm32I2sPinsState = STM32_I2S_PINS_HIGH_Z;
	pPrintf->feedPrintf("%s STM32 I2S pins: I2S -> high-Z", TAG);
}

/********************************************************************
 * @brief  Ustawia częstotliwość próbkowania I2S1 (PLL2 + dzielnik I2S)
 *
 * PO CO: 44,1 kHz i 48 kHz nie dzielą się z jednego zegara. PLL2 daje
 * 45,1584 MHz (44,1 / 22,05 / 11,025 / 88,2 kHz) albo 49,152 MHz
 * (pozostałe). MX_I2S1_Init() ustawia zawsze 48 kHz.
 *
 * @param  [sampleRate] [uint32_t] 8000 - 96000 Hz, z nagłówka pliku
 *
 * @return [bool]
 * @retval [true] częstotliwość ustawiona
 * @retval [false] zła częstotliwość, I2S wyłączone, DMA działa albo błąd
 * 			HAL - nie startować grania
 *
 * @note   Tylko przy zatrzymanym DMA. PLL2 używa wyłącznie I2S1. M, P, Q,
 * 			R i zakresy jak w HAL_I2S_MspInit() (i2s.c, CubeMX) - przy
 * 			zmianie w CubeMX poprawić też tutaj.
 *******************************************************************/
bool audioFilesPlayer::i2sSetSampleRate(uint32_t sampleRate) {
	if ((sampleRate < 8000) || (sampleRate > 96000) || (this->pMedia->stm32I2sPinsState != STM32_I2S_PINS_ACTIVE)
			|| (HAL_I2S_GetState(&hi2s1) != HAL_I2S_STATE_READY)) {
		pPrintf->feedPrintf("%s I2S sample rate NOT set: %lu Hz, I2S state: %d", TAG, (unsigned long) sampleRate, (int) HAL_I2S_GetState(&hi2s1));
		return false;
	}
	const bool is44k1Family = (sampleRate % 11025) == 0;
	RCC_PeriphCLKInitTypeDef clock = { };
	clock.PeriphClockSelection = RCC_PERIPHCLK_SPI1;
	clock.Spi123ClockSelection = RCC_SPI123CLKSOURCE_PLL2;
	clock.PLL2.PLL2M = 1;
	clock.PLL2.PLL2N = is44k1Family ? 45 : 49;
	clock.PLL2.PLL2FRACN = is44k1Family ? 1298 : 1245;
	clock.PLL2.PLL2P = 8;
	clock.PLL2.PLL2Q = 2;
	clock.PLL2.PLL2R = 2;
	clock.PLL2.PLL2RGE = RCC_PLL2VCIRANGE_3;
	clock.PLL2.PLL2VCOSEL = RCC_PLL2VCOWIDE;
	hi2s1.Init.AudioFreq = sampleRate;
	if ((HAL_RCCEx_PeriphCLKConfig(&clock) != HAL_OK) || (HAL_I2S_Init(&hi2s1) != HAL_OK)) {	//HAL_I2S_Init() liczy dzielnik z nowego zegara; pinów i DMA nie rusza (stan != RESET)
		pPrintf->feedPrintf("%s I2S sample rate ERROR: %lu Hz", TAG, (unsigned long) sampleRate);
		return false;
	}
	pPrintf->feedPrintf("%s I2S sample rate: %lu Hz", TAG, (unsigned long) sampleRate);
	return true;
}

/********************************************************************
 * @brief  Start dźwięku: kołowe DMA gra i2sBuffer bez końca
 *
 * @param  NONE
 *
 * @return [bool]
 * @retval [true] DMA działa
 * @retval [false] I2S wyłączone albo błąd HAL - dźwięku nie ma
 *
 * @note   Kolejność: i2sOn(), i2sSetSampleRate(), zapełnić obie połowy
 * 			i2sBuffer, dopiero potem start. Krótki plik: połowa bez danych
 * 			gra zera.
 *******************************************************************/
bool audioFilesPlayer::i2sStartDma(void) {
	if (this->pMedia->stm32I2sPinsState != STM32_I2S_PINS_ACTIVE) {
		return false;
	}
	pI2sDmaBuffer = &this->i2sBuffer;	//przed startem - pierwsze przerwanie już go potrzebuje
	if (HAL_I2S_Transmit_DMA(&hi2s1, reinterpret_cast<const uint16_t*>(i2sMemory), sizeof(i2sMemory) / sizeof(uint16_t)) != HAL_OK) {
		pI2sDmaBuffer = nullptr;
		pPrintf->feedPrintf("%s I2S DMA start ERROR, I2S state: %d", TAG, (int) HAL_I2S_GetState(&hi2s1));
		return false;
	}
	pPrintf->feedPrintf("%s I2S DMA started - playing", TAG);
	return true;
}

/********************************************************************
 * @brief  Stop dźwięku: zera do DAC, potem stop DMA i I2S1; piny zostają I2S
 *
 * PO CO osobno od i2sOff(): zmiana częstotliwości między plikami wymaga
 * zatrzymanego DMA, ale nie oddania szyny.
 *
 * PO CO zera: ostatnie próbki, które dostanie DAC, mają być ciszą, a nie
 * urwanym dźwiękiem. DMA stale czyta i2sMemory, więc po wyzerowaniu
 * wysyła zera od razu; 5 ms to co najmniej 40 próbek (przy 8 kHz).
 *
 * KTO WOŁA: i2sOff() (wyjście z menu, przed high-Z) i audioDecodeTask
 * (zmiana częstotliwości, błąd DMA).
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Nikt inny nie może wtedy pisać do i2sBuffer. DMA nie działa
 * 			(np. power on) - bez zer i bez czekania. Wynik
 * 			HAL_I2S_DMAStop() celowo pominięty (błąd także wtedy, gdy DMA
 * 			nie działało). Przed następnym startem i2sBuffer.reset().
 *******************************************************************/
void audioFilesPlayer::i2sStopDma(void) {
	if (HAL_I2S_GetState(&hi2s1) == HAL_I2S_STATE_BUSY_TX) {
		memset(i2sMemory, 0, sizeof(i2sMemory));
		vTaskDelay(pdMS_TO_TICKS(5));
	}
	(void) HAL_I2S_DMAStop(&hi2s1);
	pI2sDmaBuffer = nullptr;	//po zatrzymaniu DMA - przerwanie nie użyje usuniętego obiektu
}

/********************************************************************
 * @brief  Wspólna obsługa przerwań DMA I2S1: jedna połowa zagrana
 *
 * @param  [hi2s] [I2S_HandleTypeDef*] źródło przerwania
 * @param  [finishedHalf] [uint8_t] zagrana połowa: 0 albo 1
 *
 * @return NONE
 *
 * @note   Przerwanie. Brak danych -> zera i licznik, patrz
 * 			CircularBuffer::switchHalfFromISR().
 *******************************************************************/
static void i2sHalfPlayedFromISR(I2S_HandleTypeDef *hi2s, uint8_t finishedHalf) {
	CircularBuffer *pBuffer = pI2sDmaBuffer;
	if ((hi2s != &hi2s1) || (pBuffer == nullptr)) {
		return;
	}
	BaseType_t taskWoken = pdFALSE;
	(void) pBuffer->switchHalfFromISR(finishedHalf, &taskWoken);	//wynik zbędny - braki liczy getUnderrunCount()
	portYIELD_FROM_ISR(taskWoken);
}

/********************************************************************
 * @brief  Przerwanie "połowa": DMA zagrało pierwszą połowę bufora
 *
 * @param  [hi2s] [I2S_HandleTypeDef*] źródło przerwania
 *
 * @return NONE
 *
 * @note   Zastępuje pustą funkcję (weak) z HAL.
 *******************************************************************/
extern "C" void HAL_I2S_TxHalfCpltCallback(I2S_HandleTypeDef *hi2s) {
	i2sHalfPlayedFromISR(hi2s, 0);
}

/********************************************************************
 * @brief  Przerwanie "koniec": DMA zagrało drugą połowę i wraca na początek
 *
 * @param  [hi2s] [I2S_HandleTypeDef*] źródło przerwania
 *
 * @return NONE
 *
 * @note   Zastępuje pustą funkcję (weak) z HAL.
 *******************************************************************/
extern "C" void HAL_I2S_TxCpltCallback(I2S_HandleTypeDef *hi2s) {
	i2sHalfPlayedFromISR(hi2s, 1);
}

/********************************************************************
 * @brief  Przerwanie "błąd I2S / DMA": HAL zatrzymał nadawanie
 *
 * Budzi task dekodera; log i sprzątanie robi on - waitForI2sFreeHalf().
 *
 * @param  [hi2s] [I2S_HandleTypeDef*] źródło przerwania
 *
 * @return NONE
 *
 * @note   Zastępuje pustą funkcję (weak) z HAL.
 *******************************************************************/
extern "C" void HAL_I2S_ErrorCallback(I2S_HandleTypeDef *hi2s) {
	CircularBuffer *pBuffer = pI2sDmaBuffer;
	if ((hi2s != &hi2s1) || (pBuffer == nullptr)) {
		return;
	}
	BaseType_t taskWoken = pdFALSE;
	pBuffer->abortFromISR(&taskWoken);
	portYIELD_FROM_ISR(taskWoken);
}

/********************************************************************
 * @brief  Daje dekoderowi wolną połowę bufora I2S; wykrywa błąd DMA
 *
 * PO CO: dekoder jest szybszy niż dźwięk, więc tu śpi, aż DMA zagra
 * połowę bufora. To miejsce nadaje tempo całemu odtwarzaniu.
 * Po błędzie DMA przerwanie budzi task, a ta funkcja wypisuje powód
 * i zatrzymuje I2S - bez niej dekoder czekałby bez końca.
 *
 * KTO WOŁA: audioDecodeTask, przed zapisem każdej porcji PCM.
 *
 * @param  NONE
 *
 * @return [uint8_t*] połowa do zapisu (I2S_BUFFER_HALF_SIZE bajtów);
 * 			nullptr - stop albo błąd DMA: zakończyć granie pliku
 *
 * @note   Ponowny start po błędzie: i2sBuffer.reset(), zapełnienie obu
 * 			połów, i2sStartDma().
 *******************************************************************/
uint8_t *audioFilesPlayer::waitForI2sFreeHalf(void) {
	uint8_t *pHalf = this->i2sBuffer.waitForFree();
	if ((pHalf == nullptr) && !this->workingVariables.stopRequest) {
		pPrintf->feedPrintf("%s I2S DMA ERROR 0x%lX - playing stopped", TAG, (unsigned long) HAL_I2S_GetError(&hi2s1));
		this->i2sStopDma();
	}
	return pHalf;
}

/********************************************************************
 * @brief  Otwiera plik i zleca jego czytanie taskowi fileReadTask
 *
 * PO CO: początek grania każdego pliku. Po powrocie z funkcji
 * fileReadTask zapełnia fileBuffer w tle, a dekoder odbiera dane przez
 * fileBuffer.waitForFull().
 *
 * KTO WOŁA: audioDecodeTask, raz na plik. Po true zawsze zakończyć przez
 * stopFileReading(), także gdy plik doszedł do końca.
 *
 * @param  [pPath] [const char*] ścieżka z fatfsMedia::getFilePath()
 * @param  [offset] [uint64_t] od którego bajtu czytać; 0 = od początku
 * 			(inne: wznowienie grania, przewijanie)
 * @param  [pFileSize] [uint64_t*] wynik: rozmiar pliku [B]
 *
 * @return [bool]
 * @retval [true] plik otwarty, odczyt trwa
 * @retval [false] wyjście z menu albo błąd pliku (log); plik zamknięty
 *
 * @note   stopRequest sprawdzany PO reset(), bo reset() kasuje abort()
 * 			wysłany przez stopTasks().
 *******************************************************************/
bool audioFilesPlayer::startFileReading(const char *pPath, uint64_t offset, uint64_t *pFileSize) {
	this->stopFileReading();
	this->fileBuffer.reset();
	this->fileData = fileData_t();
	this->fileData.pData = &fileMemory[FILE_BUFFER_RESERVE];
	this->workingVariables.fileReadResult = FR_OK;
	if (this->workingVariables.stopRequest) {
		return false;
	}
	FRESULT result = this->pStorageDevice->openFile(pPath, pFileSize);
	if ((result == FR_OK) && (offset > 0)) {
		result = this->pStorageDevice->seekFile(offset);
	}
	if (result != FR_OK) {
		pPrintf->feedPrintf("%s file open ERROR %d: %s", TAG, (int) result, pPath);
		this->pStorageDevice->closeFile();
		return false;
	}
	this->workingVariables.isFileReading = true;
	xSemaphoreGive(this->semaphores.fileReadStartSemaphore);
	return true;
}

/********************************************************************
 * @brief  Przerywa czytanie pliku i zamyka plik
 *
 * PO CO: koniec pliku, zmiana utworu, błąd albo wyjście z menu. Pliku
 * nie wolno zamknąć, gdy fileReadTask jeszcze z niego czyta, więc
 * funkcja najpierw go zatrzymuje i czeka na potwierdzenie.
 *
 * KTO WOŁA: audioDecodeTask.
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Gdy żaden plik nie jest czytany, nic nie robi.
 *******************************************************************/
void audioFilesPlayer::stopFileReading(void) {
	if (!this->workingVariables.isFileReading) {
		return;
	}
	this->fileBuffer.abort();
	xSemaphoreTake(this->semaphores.fileReadDoneSemaphore, portMAX_DELAY);
	this->pStorageDevice->closeFile();
	this->workingVariables.isFileReading = false;
}

/********************************************************************
 * @brief  Task 1 "fileRead": przepisuje plik z karty do fileBuffer
 *
 * PO CO: trzyma w pamięci zapas danych pliku, żeby chwilowo wolna karta
 * nie przerwała dźwięku. Nie wie, co to MP3 - czyta same bajty.
 *
 * PRZEBIEG:
 * 1. Śpi, aż startFileReading() otworzy plik.
 * 2. Czeka na wolną połowę fileBuffer, wypełnia ją z karty, oddaje
 *    dekoderowi. Powtarza do końca pliku.
 * 3. Kończy plik także po błędzie odczytu albo stopFileReading(), daje
 *    znać dekoderowi i wraca do 1.
 *
 * BŁĄD ODCZYTU (np. wyjęta karta): niepełna połowa nie trafia do
 * dekodera; powód w fileReadResult, abort() budzi dekoder.
 *
 * @param  NONE
 *
 * @return NONE - po stopTasks() task sam się usuwa
 *
 * @note   Pliku nie otwiera ani nie zamyka - robi to audioDecodeTask.
 * 			Po ostatnim xSemaphoreGive() nie używać pól klasy: destruktor
 * 			mógł już usunąć obiekt.
 *******************************************************************/
void audioFilesPlayer::fileReadTask(void) {
	while (1) {
		xSemaphoreTake(this->semaphores.fileReadStartSemaphore, portMAX_DELAY);
		if (this->workingVariables.stopRequest) {
			break;
		}
		bool isLast = false;
		while (!isLast) {
			uint8_t *pHalf = this->fileBuffer.waitForFree();
			if (pHalf == nullptr) {
				break;	//stopFileReading() albo stopTasks()
			}
			size_t bytesRead = 0;
			this->workingVariables.fileReadResult = this->pStorageDevice->readFile(pHalf, FILE_BUFFER_HALF_SIZE, &bytesRead);
			if (this->workingVariables.fileReadResult != FR_OK) {
				this->fileBuffer.abort();
				break;
			}
			isLast = (bytesRead < FILE_BUFFER_HALF_SIZE);
			(void) this->fileBuffer.commitWrite(bytesRead, isLast);	//false możliwe tylko, gdy bufor czyta DMA
		}
		xSemaphoreGive(this->semaphores.fileReadDoneSemaphore);
	}
	xSemaphoreGive(this->semaphores.fileReadDoneSemaphore);	//stop zaraz po startFileReading() - dekoder czeka w stopFileReading()
	xSemaphoreGive(this->semaphores.tasksEndedSemaphore);
	vTaskDelete(NULL);
}

/********************************************************************
 * @brief  Task 2 "audioDecode": zamienia dane pliku na dźwięk
 *
 * PO CO: główny task odtwarzacza. Decyduje, który plik gra, i zamienia
 * skompresowane dane (np. MP3) na próbki PCM dla I2S. Tylko on otwiera
 * i zamyka pliki oraz uruchamia i zatrzymuje DMA I2S.
 *
 * PRZEBIEG:
 * 1. Śpi, aż karta będzie gotowa (isMediaReady()); budzi go zmiana
 *    stanu karty. Potem włącza I2S (i2sOn()).
 * 2. Wybiera plik (selectFile()), gra go do końca (playFile()) i
 *    przechodzi do następnego; po ostatnim zaczyna od pierwszego.
 * 3. Zły plik: log i następny. Gdy z rzędu zawiodą wszystkie pliki albo
 *    wystąpi błąd DMA, granie staje (I2S w high-Z) do wyjęcia karty lub
 *    wyjścia z menu.
 * 4. Wyjście z menu (stopRequest): zamyka plik i kończy się.
 *
 * WYJĘCIE KARTY W TRAKCIE: fatfsMedia wykrywa je i zmienia stan nośnika,
 * readFile() zwraca błąd, fileReadTask budzi dekoder, playFile() zamyka
 * plik. Potem isMediaReady() = false: zera, stop DMA, piny w high-Z.
 *
 * Nowa karta zawsze zaczyna od pierwszego pliku.
 *
 * @param  NONE
 *
 * @return NONE - po stopTasks() task sam się usuwa
 *
 * @note   Osobny task z dużym stosem (24 KB), bo dekoder MP3 potrzebuje
 * 			go ok. 17,5 KB. Po ostatnim xSemaphoreGive() nie używać pól
 * 			klasy: destruktor mógł już usunąć obiekt.
 *******************************************************************/
void audioFilesPlayer::audioDecodeTask(void) {
	uint16_t failedFiles = 0;	//ile plików z rzędu nie dało się zagrać
	while (!this->workingVariables.stopRequest) {
		if (!this->isMediaReady()) {
			this->i2sOff();	//karta wyjęta - szyna wolna; gdy już wolna, nic nie robi
			this->pMedia->nowPlaying.dirIdx = 0;
			this->pMedia->nowPlaying.fileIdx = 0;
			failedFiles = 0;
			this->setPlayError(false);
			this->workingVariables.isPaused = false;	//nowa karta gra od razu
			this->pStorageDevice->waitForWake();
			continue;
		}
		if (this->pMedia->isPlayError) {	//nie próbować dalej z tą kartą
			this->i2sOff();
			this->pStorageDevice->waitForWake();
			continue;
		}
		if (!this->i2sOn()) {	//ESP32 jeszcze nie potwierdził high-Z - obudzi jego odpowiedź
			this->pStorageDevice->waitForWake();
			continue;
		}
		if (this->selectFile() != FR_OK) {	//karta właśnie wyjęta albo błąd - obudzi zmiana stanu
			this->pStorageDevice->waitForWake();
			continue;
		}
		switch (this->playFile(this->pMedia->nowPlaying.filePath)) {
		case PLAY_FILE_END:
			failedFiles = 0;
			this->pMedia->nowPlaying.fileIdx++;
			break;
		case PLAY_FILE_FAILED:
			failedFiles++;
			this->pMedia->nowPlaying.fileIdx++;
			if (failedFiles >= this->pStorageDevice->getData().audioFiles.totalAudioFiles) {
				pPrintf->feedPrintf("%s no playable files - stopped", TAG);
				this->setPlayError(true);
			}
			break;
		case PLAY_STOPPED:
		default:
			if (!this->workingVariables.stopRequest) {	//wyjście z menu to nie błąd
				this->setPlayError(true);
			}
			break;
		}
	}
	this->stopFileReading();
	xSemaphoreGive(this->semaphores.tasksEndedSemaphore);
	vTaskDelete(NULL);
}

/********************************************************************
 * @brief  Prosi oba taski o zakończenie i czeka, aż się skończą
 *
 * PO CO: przy wyjściu z menu SD / USB obiekt odtwarzacza znika z
 * pamięci. Gdyby któryś task jeszcze działał, używałby usuniętych
 * buforów (HardFault). Nie vTaskDelete() z zewnątrz: task przerwany w
 * połowie odczytu zostawiłby otwarty plik i zajętą blokadę FatFs.
 *
 * PRZEBIEG: ustawia stopRequest, budzi taski ze wszystkich miejsc, w
 * których mogą spać, i czeka na potwierdzenie od każdego utworzonego.
 *
 * KTO WOŁA: tylko destruktor.
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   stopRequest musi być ustawione PRZED abort() - patrz
 * 			startFileReading(). DMA gra jeszcze zapełnione połowy, potem
 * 			zera; zatrzymuje je i2sOff().
 *******************************************************************/
void audioFilesPlayer::stopTasks(void) {
	this->workingVariables.stopRequest = true;
	this->fileBuffer.abort();
	this->i2sBuffer.abort();
	xSemaphoreGive(this->semaphores.fileReadStartSemaphore);
	this->pStorageDevice->wakePlayer();
	for (uint8_t i = 0; i < this->workingVariables.createdTaskCount; i++) {
		xSemaphoreTake(this->semaphores.tasksEndedSemaphore, portMAX_DELAY);
	}
}

/********************************************************************
 * @brief  Czy karta jest gotowa: włożona, przeskanowana, ma pliki audio
 *
 * PO CO: radio może wejść do menu SD bez karty albo w trakcie skanu, a
 * kartę można wyjąć w każdej chwili. Stan karty ustala fatfsMedia i
 * budzi dekoder po każdej zmianie.
 *
 * @param  NONE
 *
 * @return [bool] true - można wybrać plik; false - czekać, I2S w high-Z
 *******************************************************************/
bool audioFilesPlayer::isMediaReady(void) const {
	return this->pStorageDevice->getData().isAudioReady();
}

/********************************************************************
 * @brief  Wybiera plik do grania: wpisuje jego ścieżkę do filePath
 *
 * PO CO: jedyne miejsce, które decyduje o kolejności plików. Dziś po
 * kolei: plik po pliku, katalog po katalogu, po ostatnim od początku.
 *
 * KTO WOŁA: audioDecodeTask przed każdym plikiem; po zagraniu zwiększa
 * fileIdx, a ta funkcja przechodzi do następnego katalogu.
 *
 * @param  NONE
 *
 * @return [FRESULT] FR_OK - ścieżka w filePath; inne - karta wyjęta albo
 * 			błąd odczytu katalogu
 *******************************************************************/
FRESULT audioFilesPlayer::selectFile(void) {
	FRESULT result = this->pStorageDevice->getFilePath(this->pMedia->nowPlaying.dirIdx, this->pMedia->nowPlaying.fileIdx, this->pMedia->nowPlaying.filePath, sizeof(this->pMedia->nowPlaying.filePath));
	if (result == FR_NO_FILE) {	//koniec katalogu
		this->pMedia->nowPlaying.fileIdx = 0;
		this->pMedia->nowPlaying.dirIdx++;
		if (this->pMedia->nowPlaying.dirIdx >= this->pStorageDevice->getData().audioFiles.totalAudioDirs) {
			this->pMedia->nowPlaying.dirIdx = 0;
		}
		result = this->pStorageDevice->getFilePath(this->pMedia->nowPlaying.dirIdx, this->pMedia->nowPlaying.fileIdx, this->pMedia->nowPlaying.filePath, sizeof(this->pMedia->nowPlaying.filePath));
	}
	return result;
}

/********************************************************************
 * @brief  Zapewnia dekoderowi co najmniej minSize CIĄGŁYCH bajtów pliku
 *
 * PO CO: ramka MP3 może zaczynać się w jednej połowie fileBuffer, a
 * kończyć w drugiej. Dekoder potrzebuje jej w jednym kawałku:
 * - granica 1 -> 2: połowy leżą obok siebie, nic nie trzeba robić,
 * - granica 2 -> 1: niezużyta końcówka jest kopiowana do zapasu tuż
 *   przed połową 1 i razem z nią tworzy ciągły kawałek.
 *
 * Gdy danych brakuje, śpi do odczytania następnej połowy z karty.
 *
 * @param  [minSize] [size_t] ile bajtów potrzeba, najwyżej
 * 			FILE_BUFFER_RESERVE
 *
 * @return [bool]
 * @retval [true] dane od fileData.pData, długość fileData.size; mniej
 * 			niż minSize tylko na końcu pliku (fileData.isLast)
 * @retval [false] stop albo błąd odczytu (fileReadResult)
 *******************************************************************/
bool audioFilesPlayer::loadFileData(size_t minSize) {
	assert(minSize <= FILE_BUFFER_RESERVE);
	while ((this->fileData.size < minSize) && !this->fileData.isLast) {
		if (this->fileData.nextHalf == 0) {
			uint8_t *pTail = &fileMemory[FILE_BUFFER_RESERVE - this->fileData.size];
			memcpy(pTail, this->fileData.pData, this->fileData.size);
			this->fileData.pData = pTail;
			if (this->fileData.heldHalves > 0) {	//początek pliku: nie ma jeszcze czego oddać
				this->fileBuffer.release();
				this->fileData.heldHalves--;
			}
		}
		size_t validBytes = 0;
		if (this->fileBuffer.waitForFull(&validBytes, &this->fileData.isLast) == nullptr) {
			return false;
		}
		this->fileData.size += validBytes;
		this->fileData.heldHalves++;
		this->fileData.nextHalf = (this->fileData.nextHalf + 1) % CircularBuffer::HALF_COUNT;
	}
	return true;
}

/********************************************************************
 * @brief  Przesuwa miejsce czytania o zużyte bajty pliku
 *
 * PO CO: gdy dekoder wyjdzie z połowy 1, funkcja od razu ją oddaje -
 * fileReadTask może czytać dalej, zanim skończy się połowa 2.
 *
 * @param  [size] [size_t] zużyte bajty, najwyżej fileData.size
 *
 * @return NONE
 *******************************************************************/
void audioFilesPlayer::consumeFileData(size_t size) {
	assert(size <= this->fileData.size);
	this->fileData.pData += size;
	this->fileData.size -= size;
	if ((this->fileData.heldHalves == CircularBuffer::HALF_COUNT) && (this->fileData.pData >= &fileMemory[FILE_BUFFER_RESERVE + FILE_BUFFER_HALF_SIZE])) {
		this->fileBuffer.release();
		this->fileData.heldHalves--;
	}
}

/********************************************************************
 * @brief  Omija znacznik ID3v2 (tytuł, okładka) na początku pliku
 *
 * PO CO: znacznik z okładką ma nawet kilka MB. Zamiast czytać go z
 * karty, odtwarzacz otwiera plik od razu za nim.
 *
 * @param  [pPath] [const char*] ścieżka granego pliku
 *
 * @return [bool]
 * @retval [true] fileData stoi na danych audio (także gdy ID3 nie było)
 * @retval [false] stop albo błąd odczytu
 *******************************************************************/
bool audioFilesPlayer::skipId3Tag(const char *pPath) {
	static constexpr size_t ID3_HEADER_SIZE = 10;
	if (!this->loadFileData(ID3_HEADER_SIZE)) {
		return false;
	}
	const uint8_t *pHeader = this->fileData.pData;
	if ((this->fileData.size < ID3_HEADER_SIZE) || (memcmp(pHeader, "ID3", 3) != 0)) {
		return true;
	}
	//rozmiar: 4 bajty po 7 bitów, bez nagłówka; bit 0x10 flag - dodatkowe 10 bajtów na końcu
	const size_t tagSize = ID3_HEADER_SIZE + (((size_t) (pHeader[6] & 0x7F) << 21) | ((size_t) (pHeader[7] & 0x7F) << 14) | ((size_t) (pHeader[8] & 0x7F) << 7)
			| (size_t) (pHeader[9] & 0x7F)) + ((pHeader[5] & 0x10) ? ID3_HEADER_SIZE : 0);
	if (tagSize <= this->fileData.size) {
		this->consumeFileData(tagSize);
		return true;
	}
	uint64_t fileSize = 0;
	return this->startFileReading(pPath, tagSize, &fileSize);
}

/********************************************************************
 * @brief  Przygotowuje I2S do pliku o podanej częstotliwości
 *
 * PO CO: ta sama częstotliwość co poprzednio - DMA gra dalej, nic się
 * nie zmienia. Inna (albo pierwszy plik) - dogrywa poprzedni utwór do
 * końca, zatrzymuje DMA i przestawia zegar.
 *
 * @param  [sampleRate] [uint32_t] z pierwszej ramki pliku [Hz]
 *
 * @return [bool]
 * @retval [true] można pisać dźwięk przez writeStereoToI2s()
 * @retval [false] stop, błąd DMA albo nieobsługiwana częstotliwość
 *
 * @note   Dogranie: dwie połowy zer. Druga jest wolna dopiero wtedy, gdy
 * 			DMA zagrało ostatnią połowę z muzyką.
 *******************************************************************/
bool audioFilesPlayer::prepareI2s(uint32_t sampleRate) {
	if (pI2sDmaBuffer != nullptr) {
		if (sampleRate == this->pMedia->nowPlaying.sampleRate) {
			return true;
		}
		for (uint8_t i = 0; i < CircularBuffer::HALF_COUNT; i++) {
			uint8_t *pHalf = this->waitForI2sFreeHalf();
			if (pHalf == nullptr) {
				return false;
			}
			memset(pHalf, 0, I2S_BUFFER_HALF_SIZE);
			(void) this->i2sBuffer.commitWrite(I2S_BUFFER_HALF_SIZE, false);
		}
		this->i2sStopDma();
	}
	this->i2sBuffer.reset();
	this->i2sWrite.pI2sHalf = nullptr;
	this->i2sWrite.i2sReadyHalves = 0;
	if (this->workingVariables.stopRequest || !this->i2sSetSampleRate(sampleRate)) {	//stopRequest PO reset() - jak w startFileReading()
		return false;
	}
	this->pMedia->nowPlaying.sampleRate = sampleRate;
	return true;
}

/********************************************************************
 * @brief  Zamienia dźwięk mono na stereo: każda próbka do L i do R
 *
 * PO CO: I2S zawsze wysyła dwa kanały. Bez tego plik mono grałby dwa
 * razy za szybko.
 *
 * @param  [pPcm] [int16_t*] próbki mono; wynik w tym samym buforze, więc
 * 			musi mieścić 2 * samples próbek (getMaxPcmSamples() mieści)
 * @param  [samples] [size_t] liczba próbek mono
 *
 * @return NONE
 *
 * @note   Od końca - inaczej nadpisałaby próbki jeszcze nieprzeczytane.
 *******************************************************************/
void audioFilesPlayer::convertMonoToStereo(int16_t *pPcm, size_t samples) {
	for (size_t i = samples; i > 0; i--) {
		pPcm[2 * i - 1] = pPcm[i - 1];	//prawy
		pPcm[2 * i - 2] = pPcm[i - 1];	//lewy
	}
}

/********************************************************************
 * @brief  Wpisuje próbki stereo do bufora I2S
 *
 * PO CO: ramka MP3 (1152 próbki) nie pasuje do połowy bufora (2048),
 * więc funkcja dzieli ją i pamięta, gdzie skończyła (pI2sHalf). Gdy
 * bufor jest pełny, śpi, aż DMA zagra połowę - to nadaje tempo.
 *
 * @param  [pPcm] [const int16_t*] próbki L, R, L, R...
 * @param  [samples] [size_t] próbek na kanał
 *
 * @return [bool]
 * @retval [true] zapisane
 * @retval [false] stop albo błąd DMA
 *******************************************************************/
bool audioFilesPlayer::writeStereoToI2s(const int16_t *pPcm, size_t samples) {
	static constexpr size_t HALF_SAMPLES = I2S_BUFFER_HALF_SIZE / sizeof(int16_t);
	size_t left = 2 * samples;	//L i R osobno
	while (left > 0) {
		if (this->i2sWrite.pI2sHalf == nullptr) {
			this->i2sWrite.pI2sHalf = reinterpret_cast<int16_t*>(this->waitForI2sFreeHalf());
			this->i2sWrite.i2sHalfUsed = 0;
			if (this->i2sWrite.pI2sHalf == nullptr) {
				return false;
			}
		}
		const size_t space = HALF_SAMPLES - this->i2sWrite.i2sHalfUsed;
		const size_t count = (left < space) ? left : space;
		memcpy(&this->i2sWrite.pI2sHalf[this->i2sWrite.i2sHalfUsed], pPcm, count * sizeof(int16_t));
		this->i2sWrite.i2sHalfUsed += count;
		pPcm += count;
		left -= count;
		if ((this->i2sWrite.i2sHalfUsed == HALF_SAMPLES) && !this->playI2sHalf(false)) {
			return false;
		}
	}
	return true;
}

/********************************************************************
 * @brief  Oddaje zapisaną połowę bufora I2S do zagrania; startuje DMA
 *
 * PO CO: dźwięk rusza dopiero, gdy OBIE połowy są pełne - wtedy dekoder
 * ma zapas od pierwszej chwili. Na końcu pliku resztę połowy wypełniają
 * zera, a krótki plik startuje nawet z jedną połową.
 *
 * @param  [isFileEnd] [bool] true = koniec pliku
 *
 * @return [bool]
 * @retval [true] OK
 * @retval [false] DMA nie wystartowało
 *******************************************************************/
bool audioFilesPlayer::playI2sHalf(bool isFileEnd) {
	if (this->i2sWrite.pI2sHalf != nullptr) {
		memset(&this->i2sWrite.pI2sHalf[this->i2sWrite.i2sHalfUsed], 0, I2S_BUFFER_HALF_SIZE - this->i2sWrite.i2sHalfUsed * sizeof(int16_t));
		(void) this->i2sBuffer.commitWrite(I2S_BUFFER_HALF_SIZE, false);	//false = za późno, DMA zagrało ciszę - liczy to getUnderrunCount()
		this->i2sWrite.pI2sHalf = nullptr;
		this->i2sWrite.i2sReadyHalves++;
	}
	if ((pI2sDmaBuffer == nullptr) && ((this->i2sWrite.i2sReadyHalves >= CircularBuffer::HALF_COUNT) || (isFileEnd && (this->i2sWrite.i2sReadyHalves > 0)))) {
		return this->i2sStartDma();
	}
	return true;
}

/********************************************************************
 * @brief  Klawisz pauza / graj dalej
 *
 * PO CO: klawisz obsługuje task menu, a gra audioDecodeTask. Funkcja
 * tylko przestawia isPaused; dekoder sprawdza je przed każdą ramką.
 *
 * KTO WOŁA: funkcja klawisza BUT3 w menu (task menu).
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Gdy nic nie gra albo format nie pozwala na pauzę
 * 			(getFormatInfo().canPause) - tylko log.
 *******************************************************************/
void audioFilesPlayer::togglePause(void) {
	if (!this->workingVariables.isPaused && !audioFilesPlayerDecoderSwitch::getFormatInfo(this->pMedia->nowPlaying.format).canPause) {
		pPrintf->feedPrintf("%s pause ignored - nothing to pause", TAG);
		return;
	}
	this->workingVariables.isPaused = !this->workingVariables.isPaused;
	pPrintf->feedPrintf("%s %s", TAG, this->workingVariables.isPaused ? "paused" : "resumed");
}

#ifdef TEST_FILE_CRC32
/********************************************************************
 * @brief  TEST CRC32 - USUNĄĆ po sprawdzeniu SD i USB: suma pliku
 *
 * PO CO: ta sama suma na komputerze = plik dociera do dekodera bez
 * zgubionych i przekłamanych bajtów.
 *
 * PRZEBIEG: czyta cały plik tak samo jak granie (fileReadTask ->
 * fileBuffer -> loadFileData()), liczy sumę i zamyka plik.
 *
 * KTO WOŁA: playFile(), przed graniem. Do końca liczenia jest cisza.
 *
 * @param  [pPath] [const char*] pełna ścieżka pliku
 *
 * @return NONE - log: CRC32 (jak zlib / 7-Zip), rozmiar, prędkość
 * 			odczytu razem z liczeniem
 *
 * @note   Wyjście z menu i wyjęcie karty przerywają liczenie.
 *******************************************************************/
void audioFilesPlayer::logFileCrc32(const char *pPath) {
	static const uint32_t crcTable[16] = { 0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
			0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C };
	uint32_t crc = 0xFFFFFFFF;
	uint64_t fileSize = 0;
	uint64_t totalRead = 0;
	const TickType_t startTick = xTaskGetTickCount();
	if (!this->startFileReading(pPath, 0, &fileSize)) {
		return;	//błąd otwarcia jest już w logu
	}
	while (this->loadFileData(1) && (this->fileData.size > 0)) {	//rozmiar 0 = koniec pliku
		const size_t size = this->fileData.size;
		for (size_t i = 0; i < size; i++) {
			crc = crcTable[(crc ^ this->fileData.pData[i]) & 0x0F] ^ (crc >> 4);
			crc = crcTable[(crc ^ (this->fileData.pData[i] >> 4)) & 0x0F] ^ (crc >> 4);
		}
		totalRead += size;
		this->consumeFileData(size);
	}
	const uint32_t timeMs = (xTaskGetTickCount() - startTick) * portTICK_PERIOD_MS + 1;
	if (totalRead == fileSize) {
		pPrintf->feedPrintf("TEST CRC32: %08lX, %lu B, %lu kB/s, %s", (unsigned long) ~crc, (unsigned long) fileSize, (unsigned long) (fileSize / timeMs), pPath);
	} else {
		pPrintf->feedPrintf("TEST CRC32: ERROR %d, read %lu of %lu B, %s", (int) this->workingVariables.fileReadResult, (unsigned long) totalRead, (unsigned long) fileSize, pPath);
	}
	this->stopFileReading();
}
#endif

/********************************************************************
 * @brief  Gra jeden plik od otwarcia do zamknięcia
 *
 * PRZEBIEG: otwarcie, ominięcie ID3, wybór dekodera po danych pliku,
 * bufor PCM, decodeFile(), zwolnienie pamięci, zamknięcie.
 *
 * PAMIĘĆ: dekoder i bufor PCM powstają i są usuwane tylko tutaj, raz na
 * plik. Koniec pliku, błąd i wyjście z menu wracają z decodeFile()
 * zwykłym return, więc delete wykona się zawsze. Destruktor czeka na
 * koniec taska, dlatego zmiana urządzenia nie zostawi dekodera w pamięci.
 *
 * @param  [pPath] [const char*] pełna ścieżka pliku
 *
 * @return [playResult_t]
 * @retval [PLAY_FILE_END] zagrany do końca
 * @retval [PLAY_FILE_FAILED] nie do zagrania albo błąd odczytu (log)
 * @retval [PLAY_STOPPED] wyjście z menu albo błąd DMA I2S
 *******************************************************************/
audioFilesPlayer::playResult_t audioFilesPlayer::playFile(const char *pPath) {
	uint64_t fileSize = 0;
	playResult_t result = PLAY_FILE_FAILED;
#ifdef TEST_FILE_CRC32
	this->logFileCrc32(pPath);	//TEST CRC32 - USUNĄĆ; plik zagra od początku niezależnie od wyniku
#endif
	if (this->startFileReading(pPath, 0, &fileSize) && this->skipId3Tag(pPath) && this->loadFileData(FILE_BUFFER_RESERVE)) {
		this->pMedia->nowPlaying.format = audioFilesPlayerDecoderSwitch::detectFormat(this->fileData.pData, this->fileData.size);
		//Dekoder i pPcm: zwykły RAM, Z CACHE (po włączeniu D-Cache) - używa ich tylko procesor, DMA ich nie dotyka. Do bufora DMA próbki kopiuje writeStereoToI2s().
		audioFilesPlayerDecoderSwitch *pDecoder = audioFilesPlayerDecoderSwitch::createDecoder(this->pMedia->nowPlaying.format);	//usuwany niżej - jedyne wyjście z tego bloku
		int16_t *pPcm = (pDecoder != nullptr) ? new (std::nothrow) int16_t[pDecoder->getMaxPcmSamples()] : nullptr;
		if (pPcm != nullptr) {
			result = this->decodeFile(pDecoder, pPcm);
		} else if (this->pMedia->nowPlaying.format == audioFilesPlayerDecoderSwitch::AUDIO_FORMAT_UNKNOWN) {
			pPrintf->feedPrintf("%s unknown format, file skipped: %s", TAG, pPath);
		} else {
			pPrintf->feedPrintf("%s %s: no decoder or out of memory, file skipped: %s", TAG, audioFilesPlayerDecoderSwitch::getFormatInfo(this->pMedia->nowPlaying.format).name, pPath);
		}
		delete[] pPcm;
		delete pDecoder;
	}
	if (this->workingVariables.fileReadResult != FR_OK) {
		pPrintf->feedPrintf("%s file read ERROR %d: %s", TAG, (int) this->workingVariables.fileReadResult, pPath);
		result = PLAY_FILE_FAILED;
	}
	this->stopFileReading();
	this->pMedia->nowPlaying.format = audioFilesPlayerDecoderSwitch::AUDIO_FORMAT_UNKNOWN;	//nic nie gra
	return this->workingVariables.stopRequest ? PLAY_STOPPED : result;
}

/********************************************************************
 * @brief  Dekoduje otwarty plik ramka po ramce i wysyła dźwięk do I2S
 *
 * PO CO: wspólna pętla dla wszystkich kodeków - różni się tylko obiekt
 * dekodera.
 *
 * PRZEBIEG dla każdej ramki: dane z karty (loadFileData()) -> dekoder ->
 * próbki do I2S (writeStereoToI2s()). Pierwsza ramka ustawia częstotliwość.
 *
 * FORMAT: pętla go nie zna - nowy kodek nic tu nie zmienia.
 *
 * PAUZA (isPaused): pętla krąży dalej, ale zamiast czytać plik wpisuje do
 * I2S zera. DMA i zegar nie stają, więc wznowienie samo trafia w kolejną
 * połowę bufora. Cisza zapada po dograniu bufora, najwyżej ok. 0,14 s.
 *
 * PODGLĄD: radioStruct.audioDevices.mp3Player.nowPlaying - co gra teraz.
 *
 * LOGI: na początku format, co 100 ramek postęp, na końcu liczba ramek,
 * braki dźwięku (underruns, ma być 0) i najmniejszy wolny stos taska.
 *
 * POMIAR (tylko Debug, AUDIO_DECODE_TIME_MEASURE): licznik cykli (DWT)
 * przed i po decodeFrame(). Log na końcu pliku: obciążenie [%] i
 * najdłuższa ramka [us]. Obejmuje też przerwania i taski o wyższym
 * priorytecie, które wypadły w trakcie dekodowania.
 *
 * @param  [pDecoder] [audioFilesPlayerDecoderSwitch*] dekoder formatu pliku
 * @param  [pPcm] [int16_t*] bufor na jedną ramkę, getMaxPcmSamples()
 *
 * @return [playResult_t] jak playFile()
 *
 * @note   Ramka z inną częstotliwością niż pierwsza jest pomijana.
 *******************************************************************/
audioFilesPlayer::playResult_t audioFilesPlayer::decodeFile(audioFilesPlayerDecoderSwitch *pDecoder, int16_t *pPcm) {
	audioFilesMedia::nowPlaying_t &now = this->pMedia->nowPlaying;	//podgląd w radioStruct
	now.frameCount = 0;
	now.underrunCount = 0;
	uint32_t underrunsAtStart = 0;
#ifdef AUDIO_DECODE_TIME_MEASURE
	now.decodeLoad = 0;
	now.decodeTimeMaxUs = 0;
	uint64_t decodeCycles = 0;		//suma cykli dekodowania zagranych ramek
	uint64_t decodedSamples = 0;	//suma próbek na kanał = czas trwania dźwięku
	CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;	//włączenie licznika cykli; ponowne włączenie nic nie zmienia
	DWT->LAR = 0xC5ACCE55;							//odblokowanie zapisu do DWT (Cortex-M7)
	DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
#endif
	while (this->loadFileData(pDecoder->getMinInputSize())) {
		if (this->workingVariables.isPaused && (now.frameCount > 0)) {	//pauza: zera zamiast ramki, plik stoi w miejscu; frameCount == 0 - I2S jeszcze nieustawione
			if (!this->isMediaReady()) {
				return PLAY_FILE_FAILED;	//karta wyjęta w pauzie
			}
			memset(pPcm, 0, pDecoder->getMaxPcmSamples() * sizeof(int16_t));
			if (!this->writeStereoToI2s(pPcm, pDecoder->getMaxPcmSamples() / 2)) {	//śpi, aż DMA zagra połowę - jak przy graniu
				return PLAY_STOPPED;
			}
			continue;
		}
		audioFilesPlayerDecoderSwitch::frame_t frame = { };
#ifdef AUDIO_DECODE_TIME_MEASURE
		const uint32_t decodeStart = DWT->CYCCNT;
#endif
		pDecoder->decodeFrame(this->fileData.pData, this->fileData.size, pPcm, &frame);	//wykonuje klasa kodeka wybrana w createDecoder()
#ifdef AUDIO_DECODE_TIME_MEASURE
		const uint32_t frameCycles = DWT->CYCCNT - decodeStart;	//poprawne także po przepełnieniu licznika
#endif
		if (frame.bytesUsed == 0) {
			if (this->fileData.isLast) {
				break;	//koniec pliku; reszta to niepełna ramka
			}
			frame.bytesUsed = 1;	//dekoder utknął - szukaj od następnego bajtu
		}
		this->consumeFileData(frame.bytesUsed);
		if (frame.samples == 0) {
			continue;
		}
		if (now.frameCount == 0) {
			if (!this->prepareI2s(frame.sampleRate)) {
				return PLAY_FILE_FAILED;
			}
			underrunsAtStart = this->i2sBuffer.getUnderrunCount();
			now.channels = frame.channels;
			pPrintf->feedPrintf("%s %s: %lu Hz 16 bit %u channel(s): %s", TAG, audioFilesPlayerDecoderSwitch::getFormatInfo(now.format).name, (unsigned long) frame.sampleRate, (unsigned) frame.channels, now.filePath);
		}
		if (frame.sampleRate != now.sampleRate) {
			continue;
		}
#ifdef AUDIO_DECODE_TIME_MEASURE
		decodeCycles += frameCycles;
		decodedSamples += frame.samples;
		now.decodeLoad = (uint32_t) ((decodeCycles * 100 * frame.sampleRate) / (decodedSamples * SystemCoreClock));
		const uint32_t frameTimeUs = frameCycles / (SystemCoreClock / 1000000);
		if (frameTimeUs > now.decodeTimeMaxUs) {
			now.decodeTimeMaxUs = frameTimeUs;
		}
#endif
		if (frame.channels == 1) {
			this->convertMonoToStereo(pPcm, frame.samples);
		}
		if (!this->writeStereoToI2s(pPcm, frame.samples)) {
			return PLAY_STOPPED;
		}
		now.bitrate = frame.bitrate;
		now.underrunCount = this->i2sBuffer.getUnderrunCount() - underrunsAtStart;
		if ((now.frameCount++ % 100) == 0) {
			pPrintf->feedPrintf("%s %s: frame %lu, bitrate %u kbit/s", TAG, audioFilesPlayerDecoderSwitch::getFormatInfo(now.format).name, (unsigned long) now.frameCount, (unsigned) frame.bitrate);
		}
	}
	if (this->workingVariables.stopRequest) {
		return PLAY_STOPPED;
	}
	if ((now.frameCount == 0) || !this->playI2sHalf(true)) {
		return PLAY_FILE_FAILED;
	}
	pPrintf->feedPrintf("%s %s: end, frames %lu, underruns %lu, free stack %u B", TAG, audioFilesPlayerDecoderSwitch::getFormatInfo(now.format).name, (unsigned long) now.frameCount, (unsigned long) now.underrunCount,
			(unsigned) (uxTaskGetStackHighWaterMark(NULL) * sizeof(StackType_t)));
#ifdef AUDIO_DECODE_TIME_MEASURE
	pPrintf->feedPrintf("%s %s: decode load %lu %%, longest frame %lu us", TAG, audioFilesPlayerDecoderSwitch::getFormatInfo(now.format).name, (unsigned long) now.decodeLoad, (unsigned long) now.decodeTimeMaxUs);
#endif
	return PLAY_FILE_END;
}

/********************************************************************
 * @brief  Zapisuje, czy granie stoi z powodu błędu, i odświeża led3
 *
 * PO CO: błąd DMA I2S i karta bez plików nadających się do grania mają
 * być widoczne na led3 (COLOR_MEDIA_ERROR). Tutaj tylko stan; kolor
 * wybiera xxx_Led3Refresh() w tasku menu.
 *
 * KTO WOŁA: audioDecodeTask.
 *
 * @param  [isError] [bool] true - granie stoi; false - karta wyjęta, można
 * 			próbować od nowa
 *
 * @return NONE
 *
 * @note   Bez zmiany stanu nic nie robi.
 *******************************************************************/
void audioFilesPlayer::setPlayError(bool isError) {
	if (this->pMedia->isPlayError == isError) {
		return;
	}
	this->pMedia->isPlayError = isError;
	parserFunction::led3RefreshToRadioMenu(radioDeviceEnumToName::getDeviceEnumAndName(
			(this->pStorageDevice->getSource() == fatfsMedia::MEDIA_USB) ? radioDeviceEnumToName::RADIO_DEVICE_USB
					: radioDeviceEnumToName::RADIO_DEVICE_SD));
}
