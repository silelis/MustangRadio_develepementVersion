/*
 * tasksFunctions.c
 *
 *  Created on: Jul 13, 2024
 *      Author: dbank
 */

//#include "tasksFunctions.h"
#include <SileliS_code/device_sd.h>	//sdCardMedia
#include <SileliS_code/device_usb.h>	//usbMedia
#include <SileliS_code/device_ledsController.h>
#include <SileliS_code/device_StepperOptoPowerOFF.h>
#include <SileliS_code/menu_radioMegaStruct.h>
#include <SileliS_code/menu_radioMenu.h>
#include "SileliS_code/tasksFunctions.h"
#include <SileliS_code/comunication_esp32Link.h>	//łącze z ESP32 (SYNC / KEEPALIVE) - task i2cLink
#include <SileliS_code/device_borLevel.h>	//printBorLevel() - poziom BOR w logu startowym
//#include <SileliS_code/myList.h>
#include <new>
#include <reent.h>	//struct _reent - __malloc_lock / __malloc_unlock (blokada sterty newlib)


radioMegaStruct radioStruct;
static TaskHandle_t taskHandle_i2cMasterReceiveFromSlaveDataTask = nullptr;	//task obsługujący czytanie danych z urządzeń slave i2c
static TaskHandle_t taskHandle_i2cMasterTransmitToSlaveDataTask = nullptr;//task wysyła dane do i2c slave
static TaskHandle_t taskHandle_esp32I2cIntrrruptRequest = nullptr;//uchwyt taska obsługującego komunikację (odczytywanie danych) z esp32, po pojawieniu się sygnału esp32 interrupt request
static TaskHandle_t taskHandle_i2cMasterParseReceivedData = nullptr;//uchwyt taska obsługującego parsowanie kolejki odbiorczej pi2cMaster->pReceiveQueueObject
static TaskHandle_t taskHandle_manageTheRadioManue = nullptr;//uchwyt do taska przetwarzajacego dane z klawiatury i przekazującego go go radioMenu
static TaskHandle_t taskHandle_PrintfTask = nullptr;//uchwyt do taska kontrolujący wyświetlaniekomunikatów na uart
static TaskHandle_t taskHandle_i2cLinkSupervisor = nullptr;	//uchwyt taska nadzoru łącza z ESP32 (DOWN -> SYNC, UP -> KEEPALIVE)
static TaskHandle_t taskHandle_mediaDetect = nullptr;	//uchwyt taska wykrywania nośników USB / SD
static TaskHandle_t taskHandle_mediaScan[fatfsMedia::MEDIA_COUNT] = { nullptr, nullptr };	//uchwyty tasków montowania i skanu (osobny dla USB i SD) - budzi je mediaDetectTask

i2cMaster *pi2cMaster = nullptr; //wsyaźnik do obiektu służącego do komunikacji stm32 po i2c jako master
static esp32_i2cComunicationDriver *pESP32 = nullptr; //wsyaźnik do obiektu obsługującego komunikację z ESP32
static esp32Link *pESP32Link = nullptr;	//łącze z ESP32 (stan DOWN/UP, SYNC / KEEPALIVE) - używa task i2cLink; transport dostaje wskaźnik przez attachLink()
radioMenu *pRadioMenu = nullptr;
myPrintfTask *pPrintf = nullptr; //pointer do taska obsługuącego pisanie komunikatow na konsolę
ledsController *pHmiLeds = nullptr;
StepperOptoPowerOFF *pStepperMotor = nullptr;
/********************************************************************
 * Blokada sterty newlib dla FreeRTOS (KONTEKST_I2C.md, sekcja 4).
 * newlib woła __malloc_lock / __malloc_unlock w malloc / free / realloc
 * (także new / delete w C++). Bez nich - puste funkcje newlib ->
 * przełączenie tasku w środku malloc (pData w taskach I2C, parserze,
 * LED, silniku) może uszkodzić stertę.
 * vTaskSuspendAll: wstrzymuje przełączanie tasków (przerwania działają)
 * - wystarcza, bo w przerwaniach NIE MA alokacji (zasada: bez new /
 * malloc / free w przerwaniach - dane z przerwania kolejką / semaforem
 * do tasku albo pula buforów przygotowanych wcześniej). Wywołania
 * zagnieżdżone liczy FreeRTOS. extern "C" - nazwy bez manglingu C++,
 * inaczej newlib ich nie znajdzie.
 *******************************************************************/
extern "C" void __malloc_lock(struct _reent *r) {
	(void) r;
	configASSERT(xPortIsInsideInterrupt() == pdFALSE);	//new / malloc / free w przerwaniu - ZABRONIONE (sterta nie jest chroniona przed przerwaniami)
	vTaskSuspendAll();
}

extern "C" void __malloc_unlock(struct _reent *r) {
	(void) r;
	(void) xTaskResumeAll();
}



//task parsujący otrzymane z i2c slave dane (przełącza parsowanie po adresie slave z jakiego dane zostały otrzymane
static void i2cMasterParseReceivedData(void *pNothing) {
	i2cFrame_transmitQueue tempI2CReceiveFrame;
	while (1) {
		if (pi2cMaster->takeReceivedI2cDataFromParsingQueue(
				&tempI2CReceiveFrame) == pdPASS) {
			switch (tempI2CReceiveFrame.slaveDevice7bitAddress) {
			case I2C_SLAVE_ADDRESS_ESP32:
				pESP32->parseReceivedData(tempI2CReceiveFrame);
				break;
			default: {	//adres nieznany w kodzie - błąd programu (handler: FATAL)
				pPrintf->feedPrintf(
						"i2cMaster_pReceiveQueueObjectParser: Unknown i2c slave address: 0x%x (7bit).",
						tempI2CReceiveFrame.slaveDevice7bitAddress);

				pi2cMaster->ping(tempI2CReceiveFrame.slaveDevice7bitAddress);	//diagnostyka - czy coś odpowiada pod tym adresem
				i2cErrorAction action = pi2cMaster->i2cErrorHandler(tempI2CReceiveFrame.slaveDevice7bitAddress, I2C_ERR_UNKNOWN_ADDRESS, 0);
				assert(action != I2C_ERR_ACTION_FATAL);
				break;
			}
			}
			pi2cMaster->deleteAlocatedDataAfterParsing(tempI2CReceiveFrame); //BARDZO WAŻNA FUNKCJA, po parsowaniu otrzymanego z i2c pakiedy danych, który jest przetrzymywany pod zmienną alokowaną dynamicznie niszczy tą zmienną. Ta funkcja, w tym miejscu zapobiega wyciekom pamięci!!!!!
		};
	}
}

//task sprawdzajacy czy w kolejce nadawania danych i2c znajdują się jakieś dane do wysłania i jeśli tak to wysyła te dane do slave
static void i2cMasterTransmitToSlaveDataTask(void *pNothing) {
	i2cFrame_transmitQueue transmitFrame;
	while (1) {
		if (pi2cMaster->takeTransmitI2cDataToI2C_buffer(
				&transmitFrame)==pdTRUE) {
			pi2cMaster->i2cMasterMutexTake();
			switch (transmitFrame.slaveDevice7bitAddress) {
			case pESP32->esp32i2cSlaveAdress_7bit:
				pESP32->masterTransmitData(&transmitFrame);	//wraca po zakończeniu wysyłki + 7 ms dla ESP32 (błąd / łącze DOWN -> log, ramka odrzucona; pData zwalniany niżej w każdym przypadku)
				break;
			default: {	//adres nieznany w kodzie - błąd programu (handler: FATAL)
				i2cErrorAction action = pi2cMaster->i2cErrorHandler(transmitFrame.slaveDevice7bitAddress, I2C_ERR_UNKNOWN_ADDRESS, 0);
				assert(action != I2C_ERR_ACTION_FATAL);
				break;
			}
			}
			pi2cMaster->i2cMasterMutexGive();

			if (transmitFrame.pData != nullptr) {
				pi2cMaster->deleteAlocatedDataAfterParsing(transmitFrame);
			} else if (transmitFrame.pData == nullptr) {	//ramka bez danych w kolejce TX - błąd programu (handler: FATAL)
				i2cErrorAction action = pi2cMaster->i2cErrorHandler(transmitFrame.slaveDevice7bitAddress, I2C_ERR_NO_MEMORY, 0);
				assert(action != I2C_ERR_ACTION_FATAL);
			}
		}

	}
}

//task sprawdza czy w kolejce do odczytu z i2c slave znajdują sie dane do odczytu i jesli takie sa to rozpoczyna komunikację w celu odczytu tych danych
static void i2cMasterReceiveFromSlaveDataTask(void *pNothing) {
	i2cFrame_transmitQueue I2CFrameToReadFromSlave;

	while (1) {
		if (pi2cMaster->getI2cAdressFromAdressQueue(
				&I2CFrameToReadFromSlave)==pdPASS) {
			pi2cMaster->i2cMasterMutexTake();
			switch (I2CFrameToReadFromSlave.slaveDevice7bitAddress) {
			case pESP32->esp32i2cSlaveAdress_7bit:		//czyta dane z ESP32
				pESP32->masterReceiveData(&I2CFrameToReadFromSlave);
				break;
			default: {	//adres nieznany w kodzie - błąd programu (handler: FATAL)
				i2cErrorAction action = pi2cMaster->i2cErrorHandler(I2CFrameToReadFromSlave.slaveDevice7bitAddress, I2C_ERR_UNKNOWN_ADDRESS, 0);
				assert(action != I2C_ERR_ACTION_FATAL);
				break;
			}
			}
			pi2cMaster->i2cMasterMutexGive();
			if (I2CFrameToReadFromSlave.pData != nullptr) {	//pData == nullptr - błąd odczytu, bufor już zwolniony w esp32_i2cComunicationDriver::masterReceiveData(); nic do parsera. Kolejka parsera przy przepełnieniu sama zwalnia pData (QueueSend)
				pi2cMaster->passReceivedI2cDataToParsingQueue(
						&I2CFrameToReadFromSlave);
			}
		}
	}
}

//jeśli hmi (ESP32) ma jakieś dane do wyslania to najpierw ustawia linie INTIREQ na poziom niski. To 2 STM32 uruchamia to przerwanie, które callback
// funkcja HAL_GPIO_EXTI_Callback podnosi wartość semafora zliczajacego dane do doczytania z ESP32, a ta funkcja odczytuje te dane i zmniejsza wartośc semafora
static void esp32I2cIntrrruptRequest(void *pNothing) {
	esp32_i2cComunicationDriver::i2cReceiveStates pESP32_I2cRxMasaterState;
	bool stayInLoop;
	while (1) {
		pESP32->isCountingSemaphoreOverflowed();
		if (pESP32->semaphoreTake__CountingSemaphore()) {//czeka dopuki nie pojawi się esp32 interrupt request

			stayInLoop = true;
			do{
				pESP32_I2cRxMasaterState=pESP32->getI2cRxMasaterState();

				if((pESP32_I2cRxMasaterState==esp32_i2cComunicationDriver::i2cReceiveStates::packageDataInReception)||
						(pESP32_I2cRxMasaterState==esp32_i2cComunicationDriver::i2cReceiveStates::packageDataReceived)){
					vTaskDelay(1);
				}
				else{
					stayInLoop = false;
				}
			}while(stayInLoop);

			switch(pESP32_I2cRxMasaterState){
			case esp32_i2cComunicationDriver::i2cReceiveStates::idle:
				pi2cMaster->setI2cAdressToAdressQueue(pESP32->esp32i2cSlaveAdress_7bit);
				break;
			default:	//nie powinno wystąpić - masterReceiveData() po każdym odczycie (także błędnym) wraca do idle; tylko log (dawniej assert)
				pPrintf->feedPrintf("esp32 interrupt request in unexpected rx state: %d",
						(int) pESP32_I2cRxMasaterState);
				break;
			}
		}
		vTaskDelay(1);
	};
}

// funkcja której zadaniem jest odmierzenie czasu timeout. Czas ten liczony jest jako czas bezczynny w menu equalizera. Po domierzeniu czasu timeout (bezczynności) radio samo wychodzi z menu equalizaera do menu urządzenia odtwarzającego.
void peripheryMenuTimeoutFunction(void *thing) {
	radioMenu *ptrRadioMenu = (radioMenu*) thing;
	assert(ptrRadioMenu);
	bool timeoutElapsed;
	vTaskSuspend(NULL);
	while (1) {
		vTaskDelay(pdMS_TO_TICKS(PERIPHERY_MENU_TIMEOUT_TASK_DELAY));

		xSemaphoreTake(ptrRadioMenu->peripheryMenu_TaskSuspendAllowedMutex,
				portMAX_DELAY);
		timeoutElapsed = (ptrRadioMenu->peripheryMenu_TimeoutCounterIncrement() >= EQUALIZER_TIMEOUT_PERIOD);//6 = 12 SECUNDS
		xSemaphoreGive(ptrRadioMenu->peripheryMenu_TaskSuspendAllowedMutex);	//mutex oddany ZAWSZE - task nie może zostać zawieszony trzymając mutex (groziło deadlockiem z menuFunction_returnForEqualizerMenu)
		if (timeoutElapsed) {
			keyboardUnion returnKey = { RETURN_FROM_EQUALIZER_MENU };
			ptrRadioMenu->queueRadioMenuKbrdSend(&returnKey);	//powrót jak po długim EQ: wykona go task RadioMenu (menuFunction_returnForEqualizerMenu), który też zawiesza ten task
		}
	}
}


//glówna funkcja radio inicjalizująca menu i podmenu i obslugę klawiszy
static void manageRadioButtonsAndMenu(void *thing) {
	radioMenu *ptrRadioMenu = (radioMenu*) thing;
	assert(ptrRadioMenu);
	keyboardUnion receivedKeyboard;

	while (1) {
		if (ptrRadioMenu->queueRadioMenuKbrdReceive(&receivedKeyboard)) {
			ptrRadioMenu->executeButtonFunction(receivedKeyboard);
		}
	}
}

/********************************************************************
 * @brief  Task nadzoru łącza z ESP32 ("i2cLink")
 *
 * Tylko cyklicznie (co I2C_LINK_SYNC_PERIOD_MS) wywołuje metodę obiektu
 * łącza esp32Link::supervise() - wszystkie dane łącza (boot ID, stan
 * DOWN/UP, licznik braków keep-alive) są w obiekcie łącza, task nie
 * przechowuje żadnego stanu. Łącze DOWN -> SYNC, UP -> KEEPALIVE.
 * Opis mechanizmu: comunicationLink.h.
 *
 * @param  [pNothing] [void*] nieużywany
 *
 * @return NONE (task nie kończy się)
 *
 * @note   Tworzony NA KOŃCU initTaskFunctions(): po taskach TX/RX/parsera
 * 			(SYNC/KEEPALIVE idą przez kolejkę TX, odpowiedzi przez parser)
 * 			i po radioMenu (po przejściu łącza w UP parser wkłada do
 * 			kolejki menu klawisz wirtualny ESP32_LINK_RESTORED_VIRTUAL_KEYBOARD -> ReturnInit
 * 			bieżącego urządzenia - menu musi już istnieć).
 * 			Format ramek: comunicationProtocol.h (SYSTEM_I2C_*).
 *******************************************************************/
static void i2cLinkSupervisor(void *pNothing) {
	while (1) {
		pESP32Link->supervise();
		vTaskDelay(pdMS_TO_TICKS(I2C_LINK_SYNC_PERIOD_MS));
	}
}

#ifdef TEST_FILE_CRC32
/********************************************************************
 * @brief  TEST CRC32 (tylko Debug): suma kontrolna wszystkich plików audio
 *
 * PO CO: ta sama suma na komputerze = odczyt z karty (SDMMC, DMA, FatFs,
 * getFilePath(), readFile()) nie gubi i nie przekłamuje bajtów.
 *
 * Log na plik: CRC32 (jak zlib / 7-Zip), rozmiar, prędkość odczytu.
 *
 * @param  [pMedia] [fatfsMedia*] przeskanowany nośnik
 *
 * @return NONE
 *
 * @note   Task mediaScanTask. Otwiera pliki przez openFile(), więc nie
 * 			może działać razem z odtwarzaczem (jeden plik naraz).
 *******************************************************************/
static void testFilesCrc32(fatfsMedia *pMedia) {
	static const uint32_t crcTable[16] = { 0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
			0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C };
	alignas(4) static uint8_t crc32Buffer[4096];	//adres podzielny przez 4 - wymaga tego DMA karty. Zwykły RAM, żeby nie zajmować RAM_DMA: test wiarygodny TYLKO przy wyłączonym D-Cache
	static char path[256];
	for (uint16_t dirIdx = 0; dirIdx < pMedia->getData().audioFiles.totalAudioDirs; dirIdx++) {
		for (uint16_t fileIdx = 0;; fileIdx++) {
			uint64_t fileSize = 0;
			uint64_t totalRead = 0;
			size_t bytesRead = 0;
			uint32_t crc = 0xFFFFFFFF;
			FRESULT result = pMedia->getFilePath(dirIdx, fileIdx, path, sizeof(path));
			if (result == FR_NO_FILE) {
				break;	//koniec katalogu
			}
			if (result == FR_OK) {
				result = pMedia->openFile(path, &fileSize);
			}
			const TickType_t startTick = xTaskGetTickCount();
			while (result == FR_OK) {
				result = pMedia->readFile(crc32Buffer, sizeof(crc32Buffer), &bytesRead);
				for (size_t i = 0; i < bytesRead; i++) {
					crc = crcTable[(crc ^ crc32Buffer[i]) & 0x0F] ^ (crc >> 4);
					crc = crcTable[(crc ^ (crc32Buffer[i] >> 4)) & 0x0F] ^ (crc >> 4);
				}
				totalRead += bytesRead;
				if (bytesRead < sizeof(crc32Buffer)) {
					break;	//koniec pliku
				}
			}
			const uint32_t timeMs = (xTaskGetTickCount() - startTick) * portTICK_PERIOD_MS + 1;
			pMedia->closeFile();
			if ((result != FR_OK) || (totalRead != fileSize)) {
				pPrintf->feedPrintf("TEST CRC32: ERROR %d, read %lu of %lu B, %s", (int) result, (unsigned long) totalRead, (unsigned long) fileSize, path);
				return;
			}
			pPrintf->feedPrintf("TEST CRC32: %08lX, %lu B, %lu kB/s, %s", (unsigned long) ~crc, (unsigned long) fileSize, (unsigned long) (fileSize / timeMs), path);
		}
	}
	pPrintf->feedPrintf("TEST CRC32: end");
}
#endif

/********************************************************************
 * @brief  Task montowania i skanu JEDNEGO nośnika ("usbScan" / "sdScan")
 *
 * ŚPI (0% CPU), GDY NOŚNIKA NIE MA ALBO JEST JUŻ PRZESKANOWANY!
 * Budzi go mediaDetectTask (włożenie, wyjęcie, błąd FatFs). Wykonuje
 * kroki processNextStep(); po KAŻDEJ zmianie stanu: log + zgłoszenie
 * led3 (bez koloru - kolor ze stanu nośnika wybiera xxx_Led3Refresh()).
 *
 * WYJĘCIE W TRAKCIE PRACY: taska nikt z zewnątrz nie zatrzymuje ani nie
 * usuwa - sam przerywa skan, odmontowuje nośnik i zasypia.
 *
 * DANE NOŚNIKA: TASK PRACUJE NA OBIEKCIE (pMedia), NIE NA radioStruct!
 * radioStruct.audioDevices.mp3Player.pStorage[] to wskaźnik na TE SAME dane
 * (wpisany w konstruktorze fatfsMedia) - zmiana stanu tutaj jest tam od
 * razu widoczna, nic się nie kopiuje. pStorage[] służy tylko do odczytu
 * (menu, xxx_Led3Refresh(), debugger); stan zmienia tylko klasa nośnika.
 *
 * @param  [pMediaObject] [void*] fatfsMedia* - obsługiwany nośnik
 * 			(&usbMediaObject / &sdCardMediaObject)
 *
 * @return NONE (task nie kończy się)
 *
 * @note   Dwie instancje tej samej funkcji - initTaskFunctions().
 *******************************************************************/
static void mediaScanTask(void *pMediaObject) {
	fatfsMedia *pMedia = static_cast<fatfsMedia*>(pMediaObject);
	while (1) {
		ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
		while (pMedia->processNextStep()) {
			pMedia->wakePlayer();	//odtwarzacz: karta gotowa / wyjęta
			const fatfsMedia::storageMedia &media = pMedia->getData();
			pPrintf->feedPrintf("%s: %s, label \"%s\", audio dirs: %u, files: %u (FatFs error: %d)", pMedia->getName(),
					pMedia->getStateName(), media.label, (unsigned) media.audioFiles.totalAudioDirs,
					(unsigned) media.audioFiles.totalAudioFiles, (int) media.lastIoError);
			parserFunction::led3RefreshToRadioMenu(radioDeviceEnumToName::getDeviceEnumAndName(
					(pMedia->getSource() == fatfsMedia::MEDIA_USB) ? radioDeviceEnumToName::RADIO_DEVICE_USB
							: radioDeviceEnumToName::RADIO_DEVICE_SD));	//każda zmiana stanu; kolor wybiera xxx_Led3Refresh()
		}
#ifdef TEST_FILE_CRC32
		if (pMedia->getState() == fatfsMedia::MEDIA_STATE_SCANNED) {	//TEST CRC32 (tylko Debug)
			testFilesCrc32(pMedia);
		}
#endif
	}
}

/********************************************************************
 * @brief  Task wykrywania nośników USB / SD ("mediaDetect")
 *
 * Co MEDIA_DETECT_PERIOD_MS sprawdza oba nośniki; włożenie, wyjęcie albo
 * błąd FatFs -> budzi mediaScanTask tego nośnika. Stanu, logów i led3
 * nie rusza - robi to mediaScanTask.
 *
 * @param  [pNothing] [void*] nieużywany
 *
 * @return NONE (task nie kończy się)
 *
 * @note   Tworzony po obiektach nośników (fatfsMedia::getDevice) i po taskach
 * 			mediaScanTask (uchwyty) - initTaskFunctions().
 *******************************************************************/
static void mediaDetectTask(void *pNothing) {
	while (1) {
		for (uint8_t i = 0; i < fatfsMedia::MEDIA_COUNT; i++) {
			if (fatfsMedia::getDevice(static_cast<fatfsMedia::mediaSource_t>(i))->detectChange()) {
				xTaskNotifyGive(taskHandle_mediaScan[i]);
			}
		}
		vTaskDelay(pdMS_TO_TICKS(MEDIA_DETECT_PERIOD_MS));
	}
}

/********************************************************************
 * @brief  Stan łącza z ESP32 dla modułów spoza tasksFunctions.cpp
 *
 * Wskaźnik pESP32Link zostaje prywatny (static) - inne moduły pytają
 * o stan łącza tylko przez tę funkcję.
 *
 * @param  NONE
 *
 * @return [bool]
 * @retval [true] łącze z ESP32 UP
 * @retval [false] łącze DOWN albo obiekt łącza jeszcze nieutworzony
 * 			(start radia, przed initTaskFunctions())
 *
 * @note   Bezpieczne z dowolnego tasku (esp32Link::isUp - grupa zdarzeń).
 *******************************************************************/
bool isEsp32LinkUp(void) {
	return (pESP32Link != nullptr) && pESP32Link->isUp();
}

static void initTaskFunctions(void) {

	//pi2cMaster tworzony wcześniej - w startUpTask_initTaskFunctions() (potrzebny do pingu ESP32 przed startem)
	static esp32_i2cComunicationDriver esp32DriverObject(pi2cMaster);	//static KONIECZNE: wywoływane z taska startUpTask_initTaskFunctions, który usuwa się sam (vTaskDelete)
	pESP32 = &esp32DriverObject;
	static esp32Link esp32LinkObject(pi2cMaster->getTransmitQueue(), pESP32);	//łącze z ESP32 (boot ID z RNG, stan DOWN/UP); static jak wyżej
	pESP32Link = &esp32LinkObject;
	pESP32->attachLink(pESP32Link);	//PRZED taskami I2C - bramki i obsługa błędów transportu korzystają z łącza
	//obiekty urządzeń fizycznie w ESP32 - WSZYSTKIE przed taskami, które z nich korzystają (parser, menu); konstruktory pasywne - nic nie wysyłają, potrzebują tylko kolejki TX pi2cMaster
	static ledsController hmiLedsObject(pi2cMaster->getTransmitQueue());	//static KONIECZNE: jak wyżej (task usuwa się sam)
	pHmiLeds = &hmiLedsObject;
	static StepperOptoPowerOFF stepperMotorObject(pi2cMaster->getTransmitQueue());	//jak wyżej
	pStepperMotor = &stepperMotorObject;
	//nośniki USB / SD (KONTEKST_MP3.md 9.2 A) - TUTAJ, PRZED radioMenu: konstruktor radioMenu wykonuje Init -> ReturnInit urządzenia startowego,
	//a ReturnInit USB / SD zgłasza led3, którego funkcja czyta radioStruct.audioDevices.mp3Player.pStorage[] (wpisywane w konstruktorach nośników) -
	//gdyby nośniki powstały później, led3 trafiłby na nullptr (guard w funkcji led3 pominie odświeżenie i dioda zostałaby zgaszona do zmiany stanu nośnika).
	//Konstruktory pasywne (tylko wpis pStorage) - bez FatFs / HAL. mediaDetectTask zostaje PO radioMenu (zgłasza led3 do kolejki menu).
	static usbMedia usbMediaObject;	//static KONIECZNE: jak wyżej (task usuwa się sam); konstruktor podpina podgląd danych w radioStruct (pStorage[MEDIA_USB])
	static sdCardMedia sdCardMediaObject;	//jak wyżej (pStorage[MEDIA_SD])

	BaseType_t taskCreated;	//wynik xTaskCreate - operacja zawsze poza makrem asercji, makro tylko sprawdza wynik
	//tworzenie taska czytającego dane po I2C ze slave
	taskCreated = xTaskCreate(i2cMasterReceiveFromSlaveDataTask, "i2cReceive", 5*128, NULL, tskIDLE_PRIORITY + 2, &taskHandle_i2cMasterReceiveFromSlaveDataTask);	//+2: odczyt z ESP32 w czasie ESP32_I2C_TX_TIMEOUT_MS niezależnie od obciążenia (menu, printf); większość czasu czeka na kolejkę/semafor
	configASSERT(taskCreated == pdPASS);
	taskCreated = xTaskCreate(i2cMasterTransmitToSlaveDataTask, "i2cTransmit", 5*128, NULL, tskIDLE_PRIORITY + 2, &taskHandle_i2cMasterTransmitToSlaveDataTask);	//+2: jak odbiór (wspólny semafor szyny)
	configASSERT(taskCreated == pdPASS);

	//tworzy task callback na przerwanie od ESP32 informującę, że ESP32 ma jakieś dane do wysłania
	taskCreated = xTaskCreate(esp32I2cIntrrruptRequest, "esp32IntReq", 3*128, NULL, tskIDLE_PRIORITY+1, &taskHandle_esp32I2cIntrrruptRequest);
	configASSERT(taskCreated == pdPASS);
	//tworzy task przetwarzający dane (parsujący) z kolejki odbiorczej i2c Mastera
	taskCreated = xTaskCreate(i2cMasterParseReceivedData, "i2cMastRecQue, Pars", 3*128, NULL, tskIDLE_PRIORITY + 1, &taskHandle_i2cMasterParseReceivedData);	//+1: parsowanie odebranych ramek przed menu/printf
	configASSERT(taskCreated == pdPASS);

	//tutaj inicjoać wszytkie menu.

	static radioMenu radioMenuObject;	//jak wyżej; bez () - "radioMenu radioMenuObject();" byłoby deklaracją funkcji, nie obiektu
	pRadioMenu = &radioMenuObject;
	//tworzy task obsługujący pobieranie z kolejki klawiszy
	taskCreated = xTaskCreate(manageRadioButtonsAndMenu, "RadioMenu", 5*128, pRadioMenu, tskIDLE_PRIORITY, &taskHandle_manageTheRadioManue);
	configASSERT(taskCreated == pdPASS);
	//tworzy task timeoutu kontrolującego moment wyjścia z menu periphery (gdy radio jest w tym menu, a klawisze nie są używane)
	taskCreated = xTaskCreate(peripheryMenuTimeoutFunction, "periTimeout", 2*128, pRadioMenu, tskIDLE_PRIORITY, &pRadioMenu->peripheryMenu_taskHandle);
	configASSERT(taskCreated == pdPASS);
	//taski montowania i skanu nośników - PO radioMenu (led3RefreshToRadioMenu() -> kolejka menu), PRZED mediaDetectTask (budzi je przez uchwyty)
	taskCreated = xTaskCreate(mediaScanTask, "usbScan", 5*128, fatfsMedia::getDevice(fatfsMedia::MEDIA_USB), tskIDLE_PRIORITY, &taskHandle_mediaScan[fatfsMedia::MEDIA_USB]);	//+0: długi skan nie może opóźniać łącza z ESP32
	configASSERT(taskCreated == pdPASS);
	taskCreated = xTaskCreate(mediaScanTask, "sdScan", 5*128, fatfsMedia::getDevice(fatfsMedia::MEDIA_SD), tskIDLE_PRIORITY, &taskHandle_mediaScan[fatfsMedia::MEDIA_SD]);	//jak wyżej
	configASSERT(taskCreated == pdPASS);
	//task detekcji nośników (obiekty nośników utworzone wyżej, przed radioMenu)
	taskCreated = xTaskCreate(mediaDetectTask, "mediaDetect", 3*128, NULL, tskIDLE_PRIORITY + 1, &taskHandle_mediaDetect);	//+1: wykrycie wyjęcia nośnika nie może czekać za menu/printf
	configASSERT(taskCreated == pdPASS);
	//tworzy task nadzoru łącza z ESP32 - NA KOŃCU: po taskach TX/RX/parsera i po radioMenu (po UP klawisz wirtualny ESP32_LINK_RESTORED_VIRTUAL_KEYBOARD do kolejki menu -> ReturnInit bieżącego urządzenia)
	taskCreated = xTaskCreate(i2cLinkSupervisor, "i2cLink", 3*128, NULL, tskIDLE_PRIORITY + 1, &taskHandle_i2cLinkSupervisor);	//+1: jak parser - nadzór łącza nie może czekać za menu/printf
	configASSERT(taskCreated == pdPASS);
}

static TaskHandle_t taskHandle_initTaskFunctions = nullptr;	//uchwyt do taska (jodnorazowo wywolanego), który uruchamia całą konfigurację, trzeba tak to zrobić, aby printf działąło w tasku (task printf musi sie uruchomić  przed wszystkimi)
static void startUpTask_initTaskFunctions(void *noThing) {

	static i2cMaster i2cMasterObject(&hi2c1, I2C1_SCL_GPIO_Port,
			I2C1_SCL_Pin, I2C1_SDA_GPIO_Port, I2C1_SDA_Pin);	//piny SCL/SDA z main.h (etykiety CubeMX) - diagnostyka zawieszonej transmisji; static KONIECZNE: task usuwa się sam (vTaskDelete) - jego stos jest zwalniany
	pi2cMaster = &i2cMasterObject;

	//S5 (2026-12-09): bez czekania na ESP32 przy starcie (dawniej pętla pingu isDeviceReady + ESP32_READY_SETTLE_MS + flaga
	//esp32I2cInitialised w EXTI). Start w dowolnej kolejności obsługuje łącze (esp32Link): DOWN od startu, SYNC co 1 s aż do
	//SYNC_ACK, potem UP + ReturnInit; NACK / śmieci z ESP32 w trakcie jego startu / programowania - log + DOWN (bez assert);
	//zaległe impulsy INT kasowane przy DOWN. ESP32 nieobecny dłużej niż 30 s - Release: power off (S4c).

	//vTaskDelay(pdMS_TO_TICKS(2500));
	initTaskFunctions();
	vTaskDelete(taskHandle_initTaskFunctions);
}

static void printfTask(void *noThing) {
	i2cFrame_transmitQueue itemToPrint;
	pPrintf->feedPrintf("Radio firmware version: %.2f", FW_VERSION);
	printBorLevel();	//poziom BOR z option bytes (ensureBorLevel3() w main.c ustawia Level 3)
	while (1) {
		if (pPrintf->QueueReceive(&itemToPrint, portMAX_DELAY) == pdTRUE) {
			pPrintf->myPrintf(itemToPrint);	// myPrintf() sam zwalnia itemToPrint.pData - nie wolno usuwać go tu ponownie (double free)
		}
	}
}

void startUpTask(void *noThing) {
	static myPrintfTask printfTaskObject(&huart1, 15);	//static KONIECZNE: startUpTask() wołana z main() przed osKernelStart() - obiekt lokalny bez static zniknąłby po powrocie (a MSP jest resetowany przez scheduler); .bss - brak RAM = błąd linkera
	pPrintf = &printfTaskObject;

	BaseType_t taskCreated;	//jak w initTaskFunctions()
	taskCreated = xTaskCreate(printfTask, "Printf", 3*128, NULL, tskIDLE_PRIORITY, &taskHandle_PrintfTask);
	assert(taskCreated == pdPASS);

	//tworzy task (JEDNORAZOWY), który wywołuje funkcję inicjalizacji calego sprzętu (inaczej nie dalo się zaimplementować printf działającego w tasku
	taskCreated = xTaskCreate(startUpTask_initTaskFunctions, "initTasks", 3*128, NULL, tskIDLE_PRIORITY, &taskHandle_initTaskFunctions);
	assert(taskCreated == pdPASS);
}

//callback od GPIO
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin) {
	switch (GPIO_Pin) {
	case esp32i2cInterruptReqest_Pin:		//esp32 interrupt request
		if (pESP32 != nullptr) {	//przed utworzeniem obiektu esp32 (initTaskFunctions) zbocza ignorowane; potem każde zbocze liczone - fałszywe (reset brown-out, flashowanie, zakłócenia GPIO0) obsługuje łącze: odczyt -> NACK / zła długość -> DOWN, zaległe INT kasowane (S5; bez printf - feedPrintf nie jest ISR-safe)
			pESP32->incrementInterruptRequestCountingSemaphore();//inkrementacja semafora daje sygnał ,dla metody esp32_i2sComunicationDriver::intrrruptRequestCallback
		}
		break;
	default:	//przerwania od innych pinów EXTI - obecnie nieużywane
		break;
	}
}

//callbacki i2c
//HAL_I2C_ErrorCallback 			//każdy błąd (NACK, BERR, ARLO, OVR, DMA). Nie mówi, czy dotyczył RX czy TX
//HAL_I2C_AbortCpltCallback			//po HAL_I2C_Master_Abort_IT() (dziś nieużywane - I2C_Master_Abort() zostawione na przyszłą obsługę błędów)
//HAL_I2C_MasterRxCpltCallback		//wywołuje	HAL_I2C_Master_Receive_DMA()
//HAL_I2C_MemRxCpltCallback 		//wywołuje	HAL_I2C_Mem_Read_DMA()
//HAL_I2C_MasterTxCpltCallback		//wywołuje	HAL_I2C_Master_Transmit_DMA()
//HAL_I2C_MemTxCpltCallback			//wywołuje	HAL_I2C_Mem_Write_DMA()
