/*
 * i2cEngine.cpp
 *
 *  Created on: Jul 21, 2024
 *      Author: dbank
 */

//#include <i2cEngine.h>
#include <SileliS_code/comunication_i2cEngine.h>

extern myPrintfTask *pPrintf;

DMA_NOCACHE static uint8_t i2cDmaBuffer[I2C_FRAME_LEN_ESP32_TO_STM32];	//wspólny dla TX i RX - chroni go mutex szyny (i2cMasterMutexTake); BEZ CACHE: DMA I2C pisze i czyta RAM - z cache stara ramka
static_assert((sizeof(i2cDmaBuffer) % 32) == 0, "bufor DMA: rozmiar musi być wielokrotnością linii cache (32 B)");

/********************************************************************
 * @brief  Konstruktor klasy i2cMaster
 *
 * Klasa i2cMaster obsługuje komunikację stm32 jako master po
 * magistrali i2c: kolejki danych do wysłania / odebranych / adresów do
 * odczytu, semafor dostępu do magistrali oraz transmisje DMA.
 *
 * @param  [hi2c1] [I2C_HandleTypeDef*] uchwyt HAL interfejsu i2c, po
 * 			którym odbywa się komunikacja
 * @param  [sclGpioPort] [GPIO_TypeDef*] port pinu SCL tego interfejsu
 * @param  [sclPin] [uint16_t] pin SCL tego interfejsu
 * @param  [sdaGpioPort] [GPIO_TypeDef*] port pinu SDA tego interfejsu
 * @param  [sdaPin] [uint16_t] pin SDA tego interfejsu
 *
 * @return [NONE]
 *
 * @note   Piny SCL/SDA służą do:
 * 			- diagnostyki: gdy transmisja i2c się nie kończy,
 * 			  waitForTransferEnd() odczytuje stan linii (rejestr IDR -
 * 			  działa także w trybie alternatywnym i2c), aby rozpoznać
 * 			  przyczynę zawieszenia: SDA lub SCL trzymane nisko przez
 * 			  slave (sprzęt i HAL tego nie zgłaszają),
 * 			- odzyskania magistrali (i2cBusRecovery, po błędzie): na czas
 * 			  odzyskania klasa przełącza je w GPIO open-drain (impulsy
 * 			  SCL + STOP), potem HAL_I2C_Init() -> HAL_I2C_MspInit()
 * 			  (i2c.c) przywraca tryb alternatywny i2c.
 * 			Poza odzyskaniem konfiguruje je HAL_I2C_MspInit(). Wartości
 * 			podawać z main.h (etykiety CubeMX, np. I2C1_SCL_Pin /
 * 			I2C1_SCL_GPIO_Port), zgodne z pinami interfejsu hi2c1.
 * @warning Piny MUSZĄ być pinami interfejsu hi2c1 - inne piny
 * 			przełączone przy odzyskaniu magistrali w GPIO zepsułyby inne
 * 			peryferium.
 *******************************************************************/
i2cMaster::i2cMaster(I2C_HandleTypeDef *hi2c1, GPIO_TypeDef *sclGpioPort,
		uint16_t sclPin, GPIO_TypeDef *sdaGpioPort, uint16_t sdaPin) {
	// TODO Auto-generated constructor stub
	this->p_hi2c1 = hi2c1;
	this->p_sclGpioPort = sclGpioPort;
	this->sclPin = sclPin;
	this->p_sdaGpioPort = sdaGpioPort;
	this->sdaPin = sdaPin;
	this->pI2C_MasterReceiveFromSlave_DataQueue = nullptr;
	this->pI2C_MasterTransmitToSlave_DataQueue = nullptr;
	this->pI2C_MasterInitialiseReadFromSlave_AdressessQueue = nullptr;

	this->pI2C_MasterReceiveFromSlave_DataQueue = new (std::nothrow) i2cQueue4DynamicData(DEFAULT_RECEIVE_QUEUE_SIZE);
	configASSERT(this->pI2C_MasterReceiveFromSlave_DataQueue);
	this->pI2C_MasterTransmitToSlave_DataQueue = new (std::nothrow) i2cQueue4DynamicData(DEFAULT_RECEIVE_QUEUE_SIZE);
	configASSERT(this->pI2C_MasterTransmitToSlave_DataQueue);
	this->pI2C_MasterInitialiseReadFromSlave_AdressessQueue = new (std::nothrow) i2cQueue4DynamicData(DEFAULT_RECEIVE_QUEUE_SIZE);
	configASSERT(this->pI2C_MasterInitialiseReadFromSlave_AdressessQueue);

	this->handle_i2cBusMutex = xSemaphoreCreateMutex();	//mutex startuje WOLNY - bez początkowego Give (semafor binarny wymagał Give, bo startuje zajęty)
	assert(this->handle_i2cBusMutex);
//	this->i2cMasterMutexTake();

	pPrintf->feedPrintf("%s bus had been initialized.", this->TAG);
//	this->i2cMasterMutexGive();
}

/********************************************************************
 * @brief  Blokuje dostęp do szyny i2c np. podczas czytania lub pisania
 *  przez jakiś task.
 *
 * [Należy użyć w każdym tasku przed rozpoczęciem zadań związanych z
 * fizyczną komunikacją po szyni ei2c]
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Mutex (handle_i2cBusMutex) - Give musi wywołać ten sam task,
 * 			który wywołał Take; nie wywoływać z ISR.
 * @warning NONE
 *******************************************************************/
BaseType_t i2cMaster::i2cMasterMutexTake(void) {
	return xSemaphoreTake(this->handle_i2cBusMutex, portMAX_DELAY);
}

/********************************************************************
 * @brief  Oddaje dostęp do szyny i2c np. po czas czytaniu lub pisaniu
 *  przez jakiś task.
 *
 * [Należy użyć w każdym tasku po zakończeniu zadań związanych z
 * fizyczną komunikacją po szyni ei2c]
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Mutex - wywołać w tym samym tasku co i2cMasterMutexTake()
 * 			(Give z innego taska = configASSERT w FreeRTOS); nie z ISR.
 * @warning NONE
 *******************************************************************/
BaseType_t i2cMaster::i2cMasterMutexGive(void) {
	return xSemaphoreGive(this->handle_i2cBusMutex);
}

/********************************************************************
 * @brief  Odpowiednik pinga (z ethernet) dla i2c.
 *
 * [NONE]
 *
 * @param  uint16_t DevAddress_7bit - adres urządzenia i2c w notacji
 * 					7bit
 *
 * @return HAL_StatusTypeDef retVal - HAL_OK dla wykrytego urządzenia
 *
 * @note   Diagnostyka (log obecności slave) - wynik ocenia wywołujący;
 * 			brak urządzenia nie jest tu błędem krytycznym (dawniej
 * 			assert).
 * @warning NONE
 *******************************************************************/
HAL_StatusTypeDef i2cMaster::ping(uint16_t DevAddress_7bit) {
	HAL_StatusTypeDef retVal;
	retVal = HAL_I2C_IsDeviceReady(this->p_hi2c1, DevAddress_7bit << 1, 100,
			1000);
	if (retVal == HAL_OK) {
		pPrintf->feedPrintf("%s i2c slave avaliable on address: 0x%x (7bit).",
				this->TAG, DevAddress_7bit);
	} else {
		pPrintf->feedPrintf(
				"%s i2c slave NOT avaliable on address: 0x%x (7bit).",
				this->TAG, DevAddress_7bit);
	}
	return retVal;
}

/********************************************************************
 * @brief  Pojedynczy ping i2c (bez printf i assert) - sprawdza, czy
 *  slave odpowiada ACK na swój adres.
 *
 * [Do cyklicznego odpytywania gotowości slave, np. ESP32 po starcie.
 * W odróżnieniu od ping(): 1 próba, krótki timeout, brak assert przy
 * NACK, bierze semafor szyny - bezpieczne przy pracujących taskach i2c]
 *
 * @param  uint16_t DevAddress_7bit - adres urządzenia i2c w notacji
 * 					7bit
 *
 * @return bool - true: slave odpowiedział ACK, false: NACK/błąd
 *
 * @note   HAL_I2C_IsDeviceReady jest blokujące (polling), max
 *         I2C_DEVICE_READY_TIMEOUT_MS
 * @warning Przerwa dla slave po pingu (np. ESP32 musi ponownie
 *         uzbroić odbiór) - po stronie wywołującego
 *******************************************************************/
bool i2cMaster::isDeviceReady(uint16_t DevAddress_7bit) {
	HAL_StatusTypeDef retVal;
	this->i2cMasterMutexTake();
	retVal = HAL_I2C_IsDeviceReady(this->p_hi2c1, DevAddress_7bit << 1, 1,
			I2C_DEVICE_READY_TIMEOUT_MS);
	this->i2cMasterMutexGive();
	return (retVal == HAL_OK);
}

/********************************************************************
 * @brief  Ustawia addres i2c urządzenia slave z jakiego mają być
 * czytane dane. Adres wpisywany jest do klejki, ktora przekazuje
 * informacje do taska odpowiedzialnego za odczyt danych ze slave.
 *
 * [Taskiem czytającym dane ze slave jest ten uruchamiający funckę
 * static void i2cMasterReceiveFromSlaveDataTask(void *pNothing)]
 *
 * @param  uint16_t DevAddress_7bit - adres urządzenia i2c w notacji
 * 					7bit
 *
 * @return BaseType_t - pdTRUE jeśłi udało się wpisać dane do kolejni
 *
 * @note   NONE
 * @warning NONE
 *******************************************************************/
BaseType_t i2cMaster::setI2cAdressToAdressQueue(uint16_t DevAddress_7bit) {
	i2cFrame_transmitQueue I2CFrameWithAdressOfSlaveToRead;
	I2CFrameWithAdressOfSlaveToRead.slaveDevice7bitAddress = DevAddress_7bit;
	return this->pI2C_MasterInitialiseReadFromSlave_AdressessQueue->QueueSend(	//kontekst taska esp32I2cIntrrruptRequest (nie ISR); max 10 ms czekania
			&I2CFrameWithAdressOfSlaveToRead, pdMS_TO_TICKS(10));
}

/********************************************************************
 * @brief  W tasku odpowiedzialnym za odczyt danych z i2c slave
 * obsługującym funkcję:
 * static void i2cMasterReceiveFromSlaveDataTask(void *pNothing)pobiera
 * z kolejki adres i2c slave z jakiego należy odczytać dane.
 *
 * [NONE]
 *
 * @return BaseType_t - pdTRUE jeśłi udało się odczytać dane do kolejni
 *
 * @note   NONE
 * @warning i2cFrame_transmitQueue* I2CFrameWithAdressOfSlaveToRead -
 * 						jest to wskaźnik do zmiennej przechwującej adres
 * 						i2c salve
 *******************************************************************/
//w tasku odpowiedzialnym za odczyt danych z i2c slave pobiera adres z kolejki
BaseType_t i2cMaster::getI2cAdressFromAdressQueue(
		i2cFrame_transmitQueue *I2CFrameWithAdressOfSlaveToRead) {
	return this->pI2C_MasterInitialiseReadFromSlave_AdressessQueue->QueueReceive(
			I2CFrameWithAdressOfSlaveToRead, portMAX_DELAY);
}

//metoda przesuwa otrzymane z i2c slave dane to kolejki taska parsera
BaseType_t i2cMaster::passReceivedI2cDataToParsingQueue(
		i2cFrame_transmitQueue *I2CFrameToParsingTask) {
	return this->pI2C_MasterReceiveFromSlave_DataQueue->QueueSend(
			I2CFrameToParsingTask);
}

//metoda pozwala na pobranie z kolejki parsera (przez taks parsera)  danych do parsowania
BaseType_t i2cMaster::takeReceivedI2cDataFromParsingQueue(
		i2cFrame_transmitQueue *I2CFrameToParsing) {
	return this->pI2C_MasterReceiveFromSlave_DataQueue->QueueReceive(
			I2CFrameToParsing, portMAX_DELAY);
}

//metoda pobiera z kolejki danych do transmisji so I2C slave dane jakie mają być wysłane
BaseType_t i2cMaster::takeTransmitI2cDataToI2C_buffer(
		i2cFrame_transmitQueue *I2CBufferToTransmit) {
	return this->pI2C_MasterTransmitToSlave_DataQueue->QueueReceive(
			I2CBufferToTransmit, portMAX_DELAY);
}

//po zakończeniu parsowania należy zwolnić dynamicznie alokowane dane
void i2cMaster::deleteAlocatedDataAfterParsing(
		i2cFrame_transmitQueue I2CFrameWithPointerToDelete) {
	this->pI2C_MasterReceiveFromSlave_DataQueue->QueueDeleteDataFromPointer(
			I2CFrameWithPointerToDelete);
}

i2cMaster::~i2cMaster() {
	// TODO Auto-generated destructor stub
	this->i2cMasterMutexTake();
	this->p_hi2c1 = NULL;
	delete this->pI2C_MasterReceiveFromSlave_DataQueue;
	delete this->pI2C_MasterTransmitToSlave_DataQueue;
	delete this->pI2C_MasterInitialiseReadFromSlave_AdressessQueue;
	vSemaphoreDelete(this->handle_i2cBusMutex);
}

/********************************************************************
 * @brief  Odczytuje dane ze slave i2c (DMA) i czeka na koniec transmisji.
 *
 * Startuje HAL_I2C_Master_Receive_DMA() i wraca dopiero po
 * zakończeniu transmisji (waitForTransferEnd) - wywołujący nie musi
 * sprawdzać stanu i2c ani czekać; po powrocie z HAL_OK dane są już
 * w pData.
 *
 * @param  [DevAddress_7bit] [uint16_t] 7-bitowy adres slave
 * @param  [pData] [uint8_t*] bufor na odebrane dane
 * @param  [Size] [uint16_t] liczba bajtów do odczytu
 *
 * @return [HAL_StatusTypeDef]
 * @retval [HAL_OK] dane odebrane
 * @retval [HAL_ERROR] odczyt się nie udał - błąd obsłużony przez
 * 			i2cErrorHandler (log; NACK - po I2C_MASTER_NACK_RETRIES
 * 			ponowieniach; błąd magistrali - magistrala odzyskana); dane w
 * 			pData nieważne, reakcję na urządzeniu (np. łącze DOWN) robi
 * 			driver urządzenia
 *
 * @note   Wywoływać z tasku, przy wziętym semaforze szyny
 * 			(i2cMasterMutexTake). Błędy (opis rodzajów: i2cErrorType,
 * 			comunicationStructures.h):
 * 			- start: HAL_BUSY (SDA/SCL trzymane nisko, uchwyt HAL nie
 * 			  READY) -> I2C_ERR_START_BUSY, HAL_ERROR (np. DMA niegotowe
 * 			  po poprzednim błędzie) -> I2C_ERR_START_FAILED,
 * 			- transmisja się nie kończy -> I2C_ERR_STALL (waitForTransferEnd),
 * 			- po transmisji: tylko AF -> I2C_ERR_NACK (akcja RETRY -
 * 			  ponowienie), BERR / ARLO / OVR / DMA -> I2C_ERR_TRANSFER.
 * 			Akcja FATAL (adres nieznany handlerowi) -> assert.
 * @warning Ten sam przebieg co I2C_Master_Transmite_DMA (zmieniać razem).
 *******************************************************************/
HAL_StatusTypeDef i2cMaster::I2C_Master_Receive_DMA(uint16_t DevAddress_7bit,
		uint8_t *pData, uint16_t Size) {
	HAL_StatusTypeDef retVal = HAL_ERROR;
	i2cErrorAction action;
	bool retry = true;
	configASSERT(Size <= sizeof(i2cDmaBuffer));
	for (uint8_t attempt = 0; retry; attempt++) {
		retry = false;
		if (attempt > 0) {
			vTaskDelay(pdMS_TO_TICKS(I2C_MASTER_NACK_RETRY_DELAY_MS));	//ponowienie po NACK
		}
		retVal = HAL_I2C_Master_Receive_DMA(this->p_hi2c1, DevAddress_7bit << 1, i2cDmaBuffer, Size);	//start - bez czekania PRZED: poprzednia transmisja zakończyła się w waitForTransferEnd()
		switch (retVal) {
		case HAL_OK:
			retVal = this->waitForTransferEnd(DevAddress_7bit);	//wraca po zakończeniu transmisji; STALL obsłużony w środku (kod błędu HAL skasowany przez odzyskanie)
			if ((retVal != HAL_OK) && (HAL_I2C_GetError(this->p_hi2c1) != HAL_I2C_ERROR_NONE)) {	//transmisja zakończona błędem zgłoszonym przez HAL
				uint32_t halError = HAL_I2C_GetError(this->p_hi2c1);
				action = this->i2cErrorHandler(DevAddress_7bit, (halError == HAL_I2C_ERROR_AF) ? I2C_ERR_NACK : I2C_ERR_TRANSFER, halError);
				assert(action != I2C_ERR_ACTION_FATAL);
				retry = (action == I2C_ERR_ACTION_RETRY) && (attempt < I2C_MASTER_NACK_RETRIES);
				if ((action == I2C_ERR_ACTION_RETRY) && (retry == false)) {	//ponowienia wyczerpane - dopiero to jest błąd (pojedynczy NACK: zwykły log w i2cErrorHandler)
					pPrintf->feedPrintf("%s ERROR addr:0x%02x RX: no ACK after %u attempts", this->TAG,
							(unsigned int) DevAddress_7bit, (unsigned int) (attempt + 1));
				}
			}
			break;
		case HAL_BUSY:	//flaga BUSY (szyna zajęta - SDA/SCL trzymane nisko) lub uchwyt HAL nie READY
			action = this->i2cErrorHandler(DevAddress_7bit, I2C_ERR_START_BUSY, this->p_hi2c1->Instance->ISR);	//odzyskanie magistrali w handlerze
			assert(action != I2C_ERR_ACTION_FATAL);
			retVal = HAL_ERROR;
			break;
		default:	//HAL_ERROR - nie udało się uruchomić transmisji (np. DMA niegotowe po błędzie magistrali)
			action = this->i2cErrorHandler(DevAddress_7bit, I2C_ERR_START_FAILED, HAL_I2C_GetError(this->p_hi2c1));	//odzyskanie magistrali w handlerze
			assert(action != I2C_ERR_ACTION_FATAL);
			retVal = HAL_ERROR;
			break;
		}
	}
	if (retVal == HAL_OK) {
		//i2cDmaBuffer jest BEZ CACHE (RAM_DMA, region MPU): DMA pisze prosto do RAM z pominięciem cache procesora - z buforem w cache CPU
		//mógłby odczytać starą ramkę. pData to zwykła sterta (po włączeniu D-Cache: z cache), DMA jej nie dotyka.
		memcpy(pData, i2cDmaBuffer, Size);
	}
	return retVal;
}

/********************************************************************
 * @brief  Przerywa trwającą transmisję/odbiór i2c w trybie master.
 *
 * Wywołuje HAL_I2C_Master_Abort_IT() - używane gdy odbiór/nadawanie
 * nie zakończyło się w zadanym czasie (timeout).
 *
 * @param  [DevAddress_7bit] [uint16_t] 7-bitowy adres slave, z którym
 * 			trwa transmisja
 *
 * @return [HAL_StatusTypeDef] aka. wartość zwracana przez
 * 			HAL_I2C_Master_Abort_IT
 *
 * @note   Po zakończeniu przerwania HAL wywołuje
 * 			HAL_I2C_AbortCpltCallback (NIE HAL_I2C_ErrorCallback).
 * @warning Zwraca HAL_ERROR, gdy interfejs nie jest w trakcie
 * 			transmisji master.
 *******************************************************************/
HAL_StatusTypeDef i2cMaster::I2C_Master_Abort(uint16_t DevAddress_7bit) {
	return HAL_I2C_Master_Abort_IT(this->p_hi2c1, DevAddress_7bit << 1);
}

/********************************************************************
 * @brief  Zwraca kod błędu HAL ostatniej transmisji i2c
 *
 * @return [uint32_t] HAL_I2C_GetError(): 0x00 brak błędu, bity:
 * 			0x01 BERR (błąd magistrali), 0x02 ARLO (utrata arbitrażu),
 * 			0x04 AF (NACK - slave nie odpowiada), 0x08 OVR (overrun),
 * 			0x10 DMA, 0x20 TIMEOUT, 0x40 SIZE, 0x80 DMA_PARAM
 *
 * @note   Do printf w driverze urządzenia po HAL_ERROR z
 * 			I2C_Master_Transmite_DMA / I2C_Master_Receive_DMA (i2cMaster
 * 			sam nie drukuje błędów transmisji - zasada z 7.3).
 *******************************************************************/
uint32_t i2cMaster::getI2cError(void) {
	return HAL_I2C_GetError(this->p_hi2c1);
}

/********************************************************************
 * @brief  JEDYNA obsługa błędów I2C po stronie STM32: log, licznik,
 * 			wybór akcji
 *
 * Zgłaszający podaje adres slave i rodzaj błędu (i2cErrorType,
 * comunicationStructures.h). Handler:
 * - zwiększa licznik rodzaju (errorCounter - diagnostyka),
 * - wybiera akcję: switch po ADRESIE slave, w nim switch po RODZAJU
 *   (nowy slave - si468x, TDA741x, 24C16 - nowy case adresu),
 * - błędy magistrali (TRANSFER, START_BUSY, START_FAILED, STALL)
 *   sam naprawia: i2cBusRecovery() -> akcja BUS_RECOVERED,
 * - loguje błąd i akcję na UART,
 * - ZWRACA akcję - wykonuje ją WYWOŁUJĄCY (właściciel pData i stanu):
 *   RETRY - ponowienie transmisji (i2cMaster, NACK),
 *   DROP_FRAME - odrzucenie ramki, praca dalej,
 *   RESYNC_DEVICE / BUS_RECOVERED - odrzucenie ramki + łącze z
 *   urządzeniem DOWN (ESP32: esp32Link::setDown -> SYNC -> UP ->
 *   ReturnInit odtwarza stan),
 *   FATAL - błąd programu: wywołujący robi assert.
 *
 * @param  [DevAddress_7bit] [uint16_t] 7-bitowy adres slave, którego
 * 			dotyczy błąd
 * @param  [errorType] [i2cErrorType] rodzaj błędu
 * @param  [errorDetail] [uint32_t] szczegóły do logu (kod błędu HAL,
 * 			rejestr ISR, długość / grupa / podkomenda ramki)
 *
 * @return [i2cErrorAction] akcja do wykonania przez wywołującego
 *
 * @note   Wołać z tasku (log przez pPrintf; odzyskanie magistrali -
 * 			vTaskDelay). Błędy magistrali zgłasza task trzymający
 * 			semafor szyny (metody transmisji) - handler semafora NIE
 * 			bierze. Błędy łącza obsługiwane przez esp32Link (CRC,
 * 			KEEPALIVE_ACK) - poza handlerem.
 * @warning Nieznany adres slave -> FATAL (błąd programu).
 *******************************************************************/
i2cErrorAction i2cMaster::i2cErrorHandler(uint16_t DevAddress_7bit, i2cErrorType errorType, uint32_t errorDetail) {
	i2cErrorAction action = I2C_ERR_ACTION_FATAL;
	uint32_t count = 0;
	if (errorType < I2C_ERR_TYPE_COUNT) {
		count = ++this->errorCounter[errorType];
	}
	switch (DevAddress_7bit) {
	case I2C_SLAVE_ADDRESS_ESP32:	//łącze z ESP32 (esp32_i2cComunicationDriver, esp32Link)
		switch (errorType) {
		case I2C_ERR_NACK:	//ESP32 nie potwierdził - restart / programowanie / chwilowo nieuzbrojony odbiór
			action = I2C_ERR_ACTION_RETRY;
			break;
		case I2C_ERR_TRANSFER:	//BERR / ARLO / OVR / DMA - magistrala lub DMA w złym stanie (np. ESP32 przy ciężkich operacjach BT)
		case I2C_ERR_START_BUSY:
		case I2C_ERR_START_FAILED:
		case I2C_ERR_STALL:
			this->i2cBusRecovery();
			action = I2C_ERR_ACTION_BUS_RECOVERED;
			break;
		case I2C_ERR_RX_BAD_LENGTH:	//śmieci zamiast ramki - ESP32 restartuje się / programowany
		case I2C_ERR_BAD_STATE:		//maszyna stanów odbioru rozjechana - od nowa
			action = I2C_ERR_ACTION_RESYNC_DEVICE;
			break;
		case I2C_ERR_LENGTH_GROUP_MISMATCH:	//pojedyncza zła ramka (CRC poprawne) - odrzucić, łącze dalej
		case I2C_ERR_UNKNOWN_GROUP:
		case I2C_ERR_UNKNOWN_SUBCOMMAND:
			action = I2C_ERR_ACTION_DROP_FRAME;
			break;
		default:	//I2C_ERR_TX_BAD_LENGTH, I2C_ERR_NO_MEMORY, I2C_ERR_UNKNOWN_ADDRESS (błędy programu), I2C_ERR_QUEUE_FULL (tylko ESP32)
			action = I2C_ERR_ACTION_FATAL;
			break;
		}
		break;
	default:	//adres nieznany w kodzie - błąd programu
		action = I2C_ERR_ACTION_FATAL;
		break;
	}
	pPrintf->feedPrintf("%s%s addr:0x%02x type:%u detail:0x%08lx count:%lu -> action:%u", this->TAG,
			(action == I2C_ERR_ACTION_RETRY) ? "" : " ERROR",	//NACK do ponowienia - zwykły komunikat; po wyczerpaniu ponowień ERROR loguje metoda transmisji
			(unsigned int) DevAddress_7bit, (unsigned int) errorType, (unsigned long) errorDetail,
			(unsigned long) count, (unsigned int) action);	//numery: i2cErrorType / i2cErrorAction (comunicationStructures.h)
	return action;
}

/********************************************************************
 * @brief  Odzyskanie magistrali I2C po błędzie (BERR / ARLO / OVR /
 * 			DMA, start HAL_BUSY / HAL_ERROR, STALL)
 *
 * 1. HAL_I2C_DeInit() - wyłącza I2C, HAL_I2C_MspDeInit() (i2c.c):
 *    zegar I2C off, piny do stanu domyślnego, HAL_DMA_DeInit() obu
 *    strumieni (zatrzymuje DMA zostawione przez przerwaną transmisję
 *    - przyczyna "TX START ERROR err:0x10" i assert z 2026-12-15),
 *    przerwania I2C off.
 * 2. SCL i SDA jako GPIO open-drain (pull-upy na płytce): do 9
 *    impulsów SCL, dopóki SDA trzymane nisko - slave przerwany w
 *    połowie bajtu kończy go i puszcza SDA; potem STOP (SDA 0 -> 1
 *    przy SCL = 1) - wszystkie slave'y wracają do stanu bezczynności.
 * 3. HAL_I2C_Init() - HAL_I2C_MspInit(): piny w trybie i2c, DMA,
 *    przerwania; konfiguracja z hi2c1.Init (jak MX_I2C1_Init - filtr
 *    analogowy włączony, cyfrowy 0 - wartości domyślne rejestru).
 * Loguje stan linii SCL / SDA przed i po.
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Woła WYŁĄCZNIE i2cErrorHandler, z tasku trzymającego semafor
 * 			szyny (metody transmisji) - żadna inna transmisja nie
 * 			trwa. Trwa ok. 2 x 9 x I2C_BUS_RECOVERY_HALF_PERIOD_MS
 * 			(vTaskDelay) - tylko przy błędzie.
 * @warning SCL trzymane nisko przez slave nie da się odzyskać od
 * 			strony mastera - log "SCL still low"; łącze z urządzeniem
 * 			i tak przechodzi w DOWN (akcja BUS_RECOVERED), kolejne
 * 			transmisje zgłoszą błąd ponownie.
 *******************************************************************/
void i2cMaster::i2cBusRecovery(void) {
	GPIO_PinState sclBefore = HAL_GPIO_ReadPin(this->p_sclGpioPort, this->sclPin);
	GPIO_PinState sdaBefore = HAL_GPIO_ReadPin(this->p_sdaGpioPort, this->sdaPin);
	HAL_I2C_DeInit(this->p_hi2c1);

	GPIO_InitTypeDef gpioInit = { };
	gpioInit.Mode = GPIO_MODE_OUTPUT_OD;
	gpioInit.Pull = GPIO_NOPULL;	//pull-upy zewnętrzne (płytka)
	gpioInit.Speed = GPIO_SPEED_FREQ_LOW;
	HAL_GPIO_WritePin(this->p_sclGpioPort, this->sclPin, GPIO_PIN_SET);	//stan wyjścia PRZED przełączeniem w GPIO - bez szpilki 0
	HAL_GPIO_WritePin(this->p_sdaGpioPort, this->sdaPin, GPIO_PIN_SET);
	gpioInit.Pin = this->sclPin;
	HAL_GPIO_Init(this->p_sclGpioPort, &gpioInit);
	gpioInit.Pin = this->sdaPin;
	HAL_GPIO_Init(this->p_sdaGpioPort, &gpioInit);
	vTaskDelay(pdMS_TO_TICKS(I2C_BUS_RECOVERY_HALF_PERIOD_MS));

	uint8_t pulses = 0;
	while ((HAL_GPIO_ReadPin(this->p_sdaGpioPort, this->sdaPin) == GPIO_PIN_RESET) && (pulses < 9)) {	//slave trzyma SDA - zegar, aż dokończy bajt
		HAL_GPIO_WritePin(this->p_sclGpioPort, this->sclPin, GPIO_PIN_RESET);
		vTaskDelay(pdMS_TO_TICKS(I2C_BUS_RECOVERY_HALF_PERIOD_MS));
		HAL_GPIO_WritePin(this->p_sclGpioPort, this->sclPin, GPIO_PIN_SET);
		vTaskDelay(pdMS_TO_TICKS(I2C_BUS_RECOVERY_HALF_PERIOD_MS));
		pulses++;
	}
	//STOP: SDA 0 -> 1 przy SCL = 1
	HAL_GPIO_WritePin(this->p_sclGpioPort, this->sclPin, GPIO_PIN_RESET);
	vTaskDelay(pdMS_TO_TICKS(I2C_BUS_RECOVERY_HALF_PERIOD_MS));
	HAL_GPIO_WritePin(this->p_sdaGpioPort, this->sdaPin, GPIO_PIN_RESET);
	vTaskDelay(pdMS_TO_TICKS(I2C_BUS_RECOVERY_HALF_PERIOD_MS));
	HAL_GPIO_WritePin(this->p_sclGpioPort, this->sclPin, GPIO_PIN_SET);
	vTaskDelay(pdMS_TO_TICKS(I2C_BUS_RECOVERY_HALF_PERIOD_MS));
	HAL_GPIO_WritePin(this->p_sdaGpioPort, this->sdaPin, GPIO_PIN_SET);
	vTaskDelay(pdMS_TO_TICKS(I2C_BUS_RECOVERY_HALF_PERIOD_MS));
	GPIO_PinState sclAfter = HAL_GPIO_ReadPin(this->p_sclGpioPort, this->sclPin);
	GPIO_PinState sdaAfter = HAL_GPIO_ReadPin(this->p_sdaGpioPort, this->sdaPin);

	HAL_StatusTypeDef initResult = HAL_I2C_Init(this->p_hi2c1);	//MspInit: piny i2c, DMA, przerwania
	pPrintf->feedPrintf("%s BUS RECOVERY: SCL/SDA before %d/%d, SCL pulses %u, after %d/%d, I2C init %d%s", this->TAG,
			(int) sclBefore, (int) sdaBefore, (unsigned int) pulses, (int) sclAfter, (int) sdaAfter, (int) initResult,
			(sclAfter == GPIO_PIN_RESET) ? " | SCL still low" : ((sdaAfter == GPIO_PIN_RESET) ? " | SDA still low" : ""));
}

/********************************************************************
 * @brief  Czeka na zakończenie bieżącej transmisji i2c (DMA).
 *
 * Sprawdza co 1 ms (vTaskDelay(1)) stan uchwytu HAL. HAL ustawia
 * HAL_I2C_STATE_READY po zakończeniu transmisji (po STOP) - poprawnym
 * lub z błędem (NACK, BERR, ARLO, OVR, DMA) - dla odczytu i zapisu.
 * Gdy transmisja nie kończy się w I2C_MASTER_STALL_TIMEOUT_MS -
 * jednorazowa diagnostyka przyczyn, których sprzęt ani HAL nie
 * zgłaszają:
 * - SDA trzymane nisko (stan pinu SDA),
 * - SCL trzymane nisko (stan pinu SCL),
 * - przerwanie I2C nieobsłużone (w rejestrze ISR ustawiona flaga
 *   STOPF/NACKF/TCR/BERR/ARLO/OVR, a HAL nadal zajęty - przerwanie
 *   I2C ma wyższy priorytet niż task, więc obsłużone zdjęłoby flagę),
 * - DMA nie dostarcza danych (TXIS/RXNE ustawione - DMA nie zapisało
 *   TXDR / nie odczytało RXDR),
 * potem i2cErrorHandler(I2C_ERR_STALL) - odzyskanie magistrali
 * (i2cBusRecovery) i powrót z HAL_ERROR (dawniej po 10 s assert).
 *
 * @param  [DevAddress_7bit] [uint16_t] 7-bitowy adres slave
 * 			(diagnostyka, handler błędów)
 *
 * @return [HAL_StatusTypeDef]
 * @retval [HAL_OK] transmisja zakończona poprawnie
 * @retval [HAL_ERROR] transmisja zakończona błędem - kod przez
 * 			HAL_I2C_GetError() (klasyfikację i handler robi wywołująca
 * 			metoda transmisji) albo STALL już obsłużony tutaj (kod błędu
 * 			HAL == HAL_I2C_ERROR_NONE po odzyskaniu magistrali)
 *
 * @note   Metoda prywatna - wywoływana WYŁĄCZNIE wewnątrz metod
 * 			transmisji i2cMaster (I2C_Master_Transmite_DMA,
 * 			I2C_Master_Receive_DMA), bezpośrednio PO starcie transmisji
 * 			DMA (HAL_I2C_..._DMA zwróciło HAL_OK). Nie wywoływać przed
 * 			transmisją: wyłączność szyny zapewnia semafor
 * 			(i2cMasterMutexTake), a zajętą szynę zgłasza HAL
 * 			(HAL_BUSY). Drivery urządzeń jej nie wołają - metoda
 * 			transmisji wraca do nich dopiero po zakończeniu transmisji.
 * @warning Wywoływać tylko z tasku (vTaskDelay).
 *******************************************************************/
HAL_StatusTypeDef i2cMaster::waitForTransferEnd(uint16_t DevAddress_7bit) {
	const uint32_t isrIrqFlags = I2C_ISR_STOPF | I2C_ISR_NACKF | I2C_ISR_TCR
			| I2C_ISR_BERR | I2C_ISR_ARLO | I2C_ISR_OVR;	//flagi zdejmowane przez przerwanie I2C (HAL)
	const uint32_t isrDmaFlags = I2C_ISR_TXIS | I2C_ISR_RXNE;	//flagi zdejmowane przez DMA (zapis TXDR / odczyt RXDR)
	TickType_t startTick = xTaskGetTickCount();

	while (HAL_I2C_GetState(this->p_hi2c1) != HAL_I2C_STATE_READY) {
		vTaskDelay(1);
		if ((xTaskGetTickCount() - startTick) >= pdMS_TO_TICKS(I2C_MASTER_STALL_TIMEOUT_MS)) {
			HAL_I2C_StateTypeDef state = HAL_I2C_GetState(this->p_hi2c1);
			uint32_t isr = this->p_hi2c1->Instance->ISR;
			GPIO_PinState scl = HAL_GPIO_ReadPin(this->p_sclGpioPort, this->sclPin);
			GPIO_PinState sda = HAL_GPIO_ReadPin(this->p_sdaGpioPort, this->sdaPin);
			DMA_HandleTypeDef *pDma = (state == HAL_I2C_STATE_BUSY_TX) ? this->p_hi2c1->hdmatx : this->p_hi2c1->hdmarx;
			uint32_t dmaCounter = (pDma != nullptr) ? __HAL_DMA_GET_COUNTER(pDma) : 0;
			pPrintf->feedPrintf("%s ERROR STALL addr:0x%02x %u ms, state:0x%02x err:0x%lx ISR:0x%08lx SCL:%d SDA:%d DMA cnt:%lu%s%s%s%s",
					this->TAG, (unsigned int) DevAddress_7bit, (unsigned int) I2C_MASTER_STALL_TIMEOUT_MS,
					(unsigned int) state, (unsigned long) HAL_I2C_GetError(this->p_hi2c1), (unsigned long) isr,
					(int) scl, (int) sda, (unsigned long) dmaCounter,
					(sda == GPIO_PIN_RESET) ? " | SDA trzymane nisko" : "",
					(scl == GPIO_PIN_RESET) ? " | SCL trzymane nisko" : "",
					((isr & isrIrqFlags) != 0) ? " | przerwanie I2C nieobsluzone" : "",
					((isr & isrDmaFlags) != 0) ? " | DMA nie dostarcza danych" : "");
			i2cErrorAction action = this->i2cErrorHandler(DevAddress_7bit, I2C_ERR_STALL, isr);	//odzyskanie magistrali w handlerze (kod błędu HAL skasowany)
			assert(action != I2C_ERR_ACTION_FATAL);
			return HAL_ERROR;
		}
	}
	return (HAL_I2C_GetError(this->p_hi2c1) == HAL_I2C_ERROR_NONE) ? HAL_OK : HAL_ERROR;
}

/********************************************************************
 * @brief  Wysyła dane do slave i2c (DMA) i czeka na koniec transmisji.
 *
 * Startuje HAL_I2C_Master_Transmit_DMA() i wraca dopiero po
 * zakończeniu transmisji (waitForTransferEnd) - wywołujący nie musi
 * sprawdzać stanu i2c ani czekać.
 *
 * @param  [DevAddress_7bit] [uint16_t] 7-bitowy adres slave
 * @param  [pData] [uint8_t*] dane do wysłania (bufor musi istnieć do
 * 			powrotu z metody)
 * @param  [Size] [uint16_t] liczba bajtów
 *
 * @return [HAL_StatusTypeDef]
 * @retval [HAL_OK] dane wysłane
 * @retval [HAL_ERROR] wysyłka się nie udała - błąd obsłużony przez
 * 			i2cErrorHandler (log; NACK - po I2C_MASTER_NACK_RETRIES
 * 			ponowieniach; błąd magistrali - magistrala odzyskana);
 * 			reakcję na urządzeniu (np. odrzucenie ramki, łącze DOWN) robi
 * 			driver urządzenia
 *
 * @note   Wywoływać z tasku, przy wziętym semaforze szyny
 * 			(i2cMasterMutexTake). Rodzaje błędów i akcje - jak w
 * 			I2C_Master_Receive_DMA (opis tam).
 * @warning Ten sam przebieg co I2C_Master_Receive_DMA (zmieniać razem).
 *******************************************************************/
HAL_StatusTypeDef i2cMaster::I2C_Master_Transmite_DMA(uint16_t DevAddress_7bit,
		uint8_t *pData, uint16_t Size) {
	HAL_StatusTypeDef retVal = HAL_ERROR;
	i2cErrorAction action;
	bool retry = true;
	configASSERT(Size <= sizeof(i2cDmaBuffer));
	//i2cDmaBuffer jest BEZ CACHE (RAM_DMA, region MPU): DMA czyta prosto z RAM z pominięciem cache procesora - z buforem w cache nowa ramka
	//mogłaby zostać w cache, a DMA wysłałoby starą. pData to zwykła sterta (po włączeniu D-Cache: z cache), DMA jej nie dotyka.
	memcpy(i2cDmaBuffer, pData, Size);	//raz - ponowienia po NACK wysyłają to samo
	__DSB();	//dane w RAM przed startem DMA
	for (uint8_t attempt = 0; retry; attempt++) {
		retry = false;
		if (attempt > 0) {
			vTaskDelay(pdMS_TO_TICKS(I2C_MASTER_NACK_RETRY_DELAY_MS));	//ponowienie po NACK
		}
		retVal = HAL_I2C_Master_Transmit_DMA(this->p_hi2c1, DevAddress_7bit << 1, i2cDmaBuffer, Size);	//start - bez czekania PRZED: poprzednia transmisja zakończyła się w waitForTransferEnd()
		switch (retVal) {
		case HAL_OK:
			retVal = this->waitForTransferEnd(DevAddress_7bit);	//wraca po zakończeniu transmisji; STALL obsłużony w środku (kod błędu HAL skasowany przez odzyskanie)
			if ((retVal != HAL_OK) && (HAL_I2C_GetError(this->p_hi2c1) != HAL_I2C_ERROR_NONE)) {	//transmisja zakończona błędem zgłoszonym przez HAL
				uint32_t halError = HAL_I2C_GetError(this->p_hi2c1);
				action = this->i2cErrorHandler(DevAddress_7bit, (halError == HAL_I2C_ERROR_AF) ? I2C_ERR_NACK : I2C_ERR_TRANSFER, halError);
				assert(action != I2C_ERR_ACTION_FATAL);
				retry = (action == I2C_ERR_ACTION_RETRY) && (attempt < I2C_MASTER_NACK_RETRIES);
				if ((action == I2C_ERR_ACTION_RETRY) && (retry == false)) {	//ponowienia wyczerpane - dopiero to jest błąd (pojedynczy NACK: zwykły log w i2cErrorHandler)
					pPrintf->feedPrintf("%s ERROR addr:0x%02x TX: no ACK after %u attempts", this->TAG,
							(unsigned int) DevAddress_7bit, (unsigned int) (attempt + 1));
				}
			}
			break;
		case HAL_BUSY:	//flaga BUSY (szyna zajęta - SDA/SCL trzymane nisko) lub uchwyt HAL nie READY
			action = this->i2cErrorHandler(DevAddress_7bit, I2C_ERR_START_BUSY, this->p_hi2c1->Instance->ISR);	//odzyskanie magistrali w handlerze
			assert(action != I2C_ERR_ACTION_FATAL);
			retVal = HAL_ERROR;
			break;
		default:	//HAL_ERROR - nie udało się uruchomić transmisji (np. DMA niegotowe po błędzie magistrali - assert 2026-12-15)
			action = this->i2cErrorHandler(DevAddress_7bit, I2C_ERR_START_FAILED, HAL_I2C_GetError(this->p_hi2c1));	//odzyskanie magistrali w handlerze
			assert(action != I2C_ERR_ACTION_FATAL);
			retVal = HAL_ERROR;
			break;
		}
	}
	return retVal;
}

i2cQueue4DynamicData* i2cMaster::getTransmitQueue() {
	return pI2C_MasterTransmitToSlave_DataQueue;
}
