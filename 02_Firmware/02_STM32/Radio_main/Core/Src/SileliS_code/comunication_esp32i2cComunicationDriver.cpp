/*
 * esp32i2sComunicationDriver.cpp
 *
 *  Created on: Aug 2, 2024
 *      Author: dbank
 */

//#include "esp32i2cComunicationDriver.h"
#include <SileliS_code/comunication_esp32i2cComunicationDriver.h>
#include "rng.h"	//hrng - boot ID łącza z esp32 (linkGenerateBootId)

extern myPrintfTask *pPrintf;
/********************************************************************
 * @brief  Konstruktor klasy esp32_i2cComunicationDriver
 *
 * Klasa esp32_i2cComunicationDriver służy do zapewnienia komunikacji
 * pomięszy stm32 (master), a esp32 (svlave) po magistrali i2c.
 *
 * @param  [pointer_to_i2cMasterObject] [i2cMaster*] Wskaźnik do obiektu
 * 			klasy i2cMaster, odpowiadającej za kontrolę komunikacji stm32
 * 			jako master po magistrali i2c.
 *
 * @return [NONE]
 *
 * @note   NONE
 * @warning NONE
 *******************************************************************/
esp32_i2cComunicationDriver::esp32_i2cComunicationDriver(
		i2cMaster *pointer_to_i2cMasterObject) {
	// TODO Auto-generated constructor stub
	this->pi2cMaster = pointer_to_i2cMasterObject;
	this->esp32IntrrruptRequest_CountingSemaphore = xSemaphoreCreateCounting(this->esp32InterruptRequestCountingSemaphore_MAX, 0);
	configASSERT(this->esp32IntrrruptRequest_CountingSemaphore);
	this->esp32DynamicmMemeoryAlocationError =
			this->esp32InrerruptRequest_CountingSemaphoreOverflowError =
			pdFALSE;
	this->esp32CrcSumCounterError = 0;
	this->i2cLink.ownBootId = this->linkGenerateBootId();	//MX_RNG_Init() wywołane w main() przed startem schedulera
}

/********************************************************************
 * @brief  Oblicza sume kontrolną
 *
 * Metoda oblicza sume kontrolną danych zawartych w adresie wskazanym
 * przez pole pData typu I2CReceivedFrame i porównuje ją z sumą kontrolną
 * jaka została przesłana przez esp32.
 *
 * @param  [I2CReceivedFrame] [i2cFrame_transmitQueue] struktura, która
 * 			zawiera informacje na temat parsametrów danych (m.in. sume
 * 			kontrolną, długość, adres w pamięci gdzie zapisano dane)
 * 			otrzymanych z esp32. NIE zawiera samych danych
 * @param  [crcSum] [uint8_t] wartość sumy kontrolnej, jaka została
 * 			wyliczona przez slave
 *
 * @return [BaseType]
 * @retval [pdPASS] zwracana jeśli suma kontrolna wyliczona i otrzymana
 * 			sa sobie równe
 * @retval [pdFAIL] Zwracana w przypadku różnicy w sumach kontrolnych.
 *
 * @note   Pierwszy byte ramki znajdujący się pod adresem wskazanym przez
 * pData typu i2cFrame_transmitQueue zawiera informację na temat sumy
 * kontrolnej, dlatego metoda liczy sume kontrolną od drugiego byte'u.
 * @warning i2cFrame_transmitQueue nie zawiera otrzymanych danych tylko
 * informacje na temat otrzymanych danych i miejsce (wskaźnik) ich
 * przechowywania w RAM.
 *******************************************************************/
BaseType_t esp32_i2cComunicationDriver::isCrcSumCorreect(
		i2cFrame_transmitQueue I2CReceivedFrame, uint8_t crcSum) {

	if (crcSum
			== calculate_checksum(I2CReceivedFrame.pData,
					I2CReceivedFrame.dataSize)) {
		this->esp32CrcSumCounterError = 0;
		return pdPASS;
	} else {
		this->esp32CrcSumCounterError++;
		//printf("%sCRC sum NOT correct: %d time(s)\r\n", this->TAG, this->esp32CrcSumCounterError);
		pPrintf->feedPrintf("%s CRC sum NOT correct: %d time(s).", this->TAG,
				this->esp32CrcSumCounterError);
		return pdFAIL;
	}
}

/********************************************************************
 * @brief  Zlicza ilość wywołań przerwania od esp32 informującego, że
 * ma dane do wysłania.
 *
 * Metoda wywoływana jest podczas wykrycia przerwania na GPIO do którego
 * podłączony jest sygnał interrupt request z esp32. Esp32 po przez ten
 * sygnał informuje stm32 o tym, że ma przygotowane dane do wysłąnia.
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Mechanizm interrupt request został użyty dlatego, że odczyt
 * 			danych może zająć wiecej czasu niż kolejne ich dostarczenie
 * 			do bufora nadawczego esp32. Stm32 zlicza ilość wystąpień od
 * 			przerwania interrupt request, a przy każdorazowym pobraniu
 * 			danych dekrementuje semafor zliczający. Dodatkowo gdy zemafor
 * 			jest pusty to wymusza to uśpienie tasku obsługującego odczyt
 * 			danych.
 * @warning [NONE
 *******************************************************************/
void esp32_i2cComunicationDriver::incrementInterruptRequestCountingSemaphore(
		void) {
	BaseType_t xHigherPriorityTaskWoken = pdFALSE;
	xSemaphoreGiveFromISR(this->esp32IntrrruptRequest_CountingSemaphore,
			&xHigherPriorityTaskWoken);
	portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
}

esp32_i2cComunicationDriver::~esp32_i2cComunicationDriver() {
	// TODO Auto-generated destructor stub
#warning zrobic porzadny destruktor np. w destruktorze ma wyłączy ć się radio
}

/********************************************************************
 * @brief  Sprawdza czy wartość semafora zliczającego nie jest równa
 * maksymalnej. Może to oznaczać za dużą ilość danych w buforze nadawczym
 * esp32, które nie zostały odebrane.
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   	NONE
 * @warning NONE
 *******************************************************************/
void esp32_i2cComunicationDriver::isCountingSemaphoreOverflowed(void) {
	if ( uxSemaphoreGetCount(this->esp32IntrrruptRequest_CountingSemaphore)
			== this->esp32InterruptRequestCountingSemaphore_MAX) { //sprawdza czy licznik esp32 interrupt request nie jest przepełniony
		this->esp32InrerruptRequest_CountingSemaphoreOverflowError = pdTRUE;
		//printf("!!! ESP32 interrupt request counter overflowed   !!!\r\n");
		pPrintf->feedPrintf(
				"!!! ESP32 interrupt request counter overflowed !!!");
	}
}

/********************************************************************
 * @Oczekuje na semafor esp32IntrrruptRequest_CountingSemaphore i
 * dekrementuje jego wartość
 *
 * @param  [NONE
 *
 * @return NONE
 *******************************************************************/
BaseType_t esp32_i2cComunicationDriver::semaphoreTake__CountingSemaphore(void) {
	return xSemaphoreTake(this->esp32IntrrruptRequest_CountingSemaphore,
			portMAX_DELAY) == pdTRUE;
}

/********************************************************************
 * @brief  Wysyła ramkę danych do esp32 (i2c slave).
 *
 * Wysyła ramkę przez i2cMaster::I2C_Master_Transmite_DMA(), która
 * wraca dopiero po zakończeniu transmisji, a potem daje esp32
 * ESP_I2C_BUS_DELAY na ponowne uzbrojenie odbiornika
 * (i2c_slave_receive po stronie esp32).
 *
 * @param  [dataFrame] [i2cFrame_transmitQueue*] ramka do wysłania
 * 			(pData - dane, dataSize - długość)
 *
 * @return [HAL_StatusTypeDef]
 * @retval [HAL_OK] ramka wysłana
 *
 * @note   Wywoływać z tasku, przy wziętym semaforze szyny. Po powrocie
 * 			transmisja jest zakończona - bufor pData można zwolnić.
 * @warning Błąd transmisji i długość ramki spoza zakresu kończą się printf +
 * 			assert(0) (brak obsługi błędów - patrz //todo).
 *******************************************************************/
HAL_StatusTypeDef esp32_i2cComunicationDriver::masterTransmitData(
		i2cFrame_transmitQueue *dataFrame) {
	HAL_StatusTypeDef retVal = HAL_ERROR;
	if ((dataFrame->dataSize >= sizeof(i2cFrame_commonHeader))
			&& (dataFrame->dataSize <= I2C_FRAME_MAX_LEN)) {	//zakres długości ramki (comunicationProtocol.h) - jak w ESP32 i2cSendDataToTransisionQueue()
		retVal = this->pi2cMaster->I2C_Master_Transmite_DMA(
				this->esp32i2cSlaveAdress_7bit, (uint8_t*) dataFrame->pData,
				dataFrame->dataSize);	//wraca po zakończeniu wysyłki (szyna zajęta / błąd startu / zawieszenie -> assert w i2cMaster)
		if (retVal != HAL_OK) {
			pPrintf->feedPrintf("%s TX ERROR, dataSize: %u, HAL status: %d, err: 0x%02lx (0x04 = NACK)", this->TAG,
					(unsigned int) dataFrame->dataSize, (int) retVal, (unsigned long) this->pi2cMaster->getI2cError());
			//todo: zrobić obsługę błędów komunikacji i2c dla stm32 i esp32
			assert(0);
		}
		this->giveESP32I2CInterfaceTimeForDataProcessing();	//przerwa dla esp32 PO zakończeniu wysyłki (waitForTransferEnd czeka na STM32, ta funkcja - na esp32); opis przy giveESP32I2CInterfaceTimeForDataProcessing()
	} else {
		pPrintf->feedPrintf("%s TX frame length out of range: %u (allowed %u..%u)", this->TAG,
				(unsigned int) dataFrame->dataSize, (unsigned int) sizeof(i2cFrame_commonHeader),
				(unsigned int) I2C_FRAME_MAX_LEN);	//pData zwalnia wywołujący (i2cMasterTransmitToSlaveDataTask) - bez zmian
		//todo: zrobić obsługę błędów komunikacji i2c dla stm32 i esp32
		assert(0);
	}
	return retVal;
}

/********************************************************************
 * @brief  Odczytuje z esp32 jedną ramkę
 *
 * Jedno wywołanie = jeden impuls INT z esp32 = jeden odczyt ramki
 * o stałej długości I2C_FRAME_LEN_ESP32_TO_STM32 (ramka + zera do
 * końca - opis w comunicationProtocol.h). Prawdziwą długość ramki
 * podaje nagłówek (i2cFrame_commonHeader.dataSize) - sprawdzana tu
 * zakresem [sizeof(i2cFrame_commonHeader) .. I2C_FRAME_MAX_LEN];
 * CRC sprawdza parser (parseReceivedData).
 *
 * @param  [dataFrame] [i2cFrame_transmitQueue*] ramka, do której
 * 			trafia wskaźnik i długość odebranej ramki
 *
 * @return [HAL_StatusTypeDef] wartość z masterReceiveFromESP32_DMA
 *
 * @note   pData: sukces - dataFrame->pData wskazuje bufor
 * 			char[I2C_FRAME_LEN_ESP32_TO_STM32], dataFrame->dataSize =
 * 			długość z nagłówka; bufor zwalnia task parsera
 * 			(deleteAlocatedDataAfterParsing) albo kolejka parsera przy
 * 			jej przepełnieniu (QueueSend). Błąd odczytu / zła długość -
 * 			bufor zwalniany tutaj, dataFrame->pData == nullptr (nic do
 * 			parsera).
 * @warning Błędy kończą się printf + assert(0) (brak obsługi błędów -
 * 			patrz //todo).
 *******************************************************************/
HAL_StatusTypeDef esp32_i2cComunicationDriver::masterReceiveData(
		i2cFrame_transmitQueue *dataFrame) {
	HAL_StatusTypeDef retVal = HAL_ERROR;
	switch (this->i2cRxMaster.state) {
	case i2cReceiveStates::idle:	//jeden impuls INT = jedna ramka
		dataFrame->pData = new (std::nothrow) char[I2C_FRAME_LEN_ESP32_TO_STM32];	//char[] - zasada alokacji pData (comunicationProtocol.h)
		if (dataFrame->pData == nullptr) {
			this->i2cRxMaster.state = i2cReceiveStates::errorpackageDataInReception;
			pPrintf->feedPrintf("%s error with memory allocation.", this->TAG);
			//todo: zrobić obsługę błędów komunikacji i2c dla stm32 i esp32
			assert(0);
			break;	//bez odczytu, gdy assert wyłączony (NDEBUG); pData == nullptr - nic do zwolnienia
		}
		this->i2cRxMaster.state = i2cReceiveStates::packageDataInReception;	//PRZED startem DMA
		retVal = this->masterReceiveFromESP32_DMA((uint8_t*) dataFrame->pData,
				I2C_FRAME_LEN_ESP32_TO_STM32);	//błąd/timeout -> printf + assert w środku
		if (retVal != HAL_OK) {	//gdy assert wyłączony (NDEBUG): bufor z niepełnymi danymi - zwolnienie, nic do parsera
			delete[] static_cast<char*>(dataFrame->pData);
			dataFrame->pData = nullptr;
			break;
		}
		dataFrame->dataSize = ((i2cFrame_commonHeader*) dataFrame->pData)->dataSize;	//prawdziwa długość ramki - z nagłówka
		if ((dataFrame->dataSize < sizeof(i2cFrame_commonHeader))
				|| (dataFrame->dataSize > I2C_FRAME_MAX_LEN)) {	//zakres długości ramki (comunicationProtocol.h)
			this->i2cRxMaster.state = i2cReceiveStates::errorpackageDataInReception;
			pPrintf->feedPrintf("%s RX frame length out of range: %u (allowed %u..%u)", this->TAG,
					(unsigned int) dataFrame->dataSize, (unsigned int) sizeof(i2cFrame_commonHeader),
					(unsigned int) I2C_FRAME_MAX_LEN);
			delete[] static_cast<char*>(dataFrame->pData);	//uszkodzona ramka - zwolnienie bufora, nic do parsera
			dataFrame->pData = nullptr;
			//todo: zrobić obsługę błędów komunikacji i2c dla stm32 i esp32
			assert(0);
			break;
		}
		this->i2cRxMaster.state = i2cReceiveStates::idle;	//gotowość na kolejną ramkę
		break;
	default:	//...InReception, packageDataReceived, error, timeout - nie powinno wystąpić (esp32I2cIntrrruptRequest czeka na idle); pData nie alokowany
		pPrintf->feedPrintf("%s masterReceiveData() in unexpected state: %d", this->TAG,
				(int) this->i2cRxMaster.state);
		//todo: zrobić obsługę błędów komunikacji i2c dla stm32 i esp32
		assert(0);
		break;
	}
	return retVal;
}

/********************************************************************
 * @brief  Odczytuje z esp32 (i2c slave) jedną ramkę
 *
 * Odczyt przez i2cMaster::I2C_Master_Receive_DMA(), która wraca
 * dopiero po zakończeniu transmisji. Na podstawie wyniku przesuwa stan
 * odbioru: packageDataInReception -> packageDataReceived (sukces)
 * albo -> errorpackageDataInReception (błąd).
 *
 * @param  [*pData] [uint8_t] Wskaźnik do adresu pamięci pod jakim mają
 * 			być zapisane otrzymane dane
 * @param  [Size] [uint16_t] Ilość danych jakie mają być odczytane
 *
 * @return [HAL_StatusTypeDef]
 * @retval [HAL_OK] odczyt zakończony poprawnie
 *
 * @note	Stan ...InReception ustawia wywołujący (masterReceiveData)
 * 			PRZED wywołaniem tej metody. Szyna zajęta, błąd startu DMA i
 * 			zawieszona transmisja kończą się printf + assert(0) w i2cMaster.
 * @warning	Błąd transmisji kończy się printf + assert(0) (brak obsługi
 * 			błędów - patrz //todo).
 *******************************************************************/
HAL_StatusTypeDef esp32_i2cComunicationDriver::masterReceiveFromESP32_DMA(
		uint8_t *pData, uint16_t Size) {
	HAL_StatusTypeDef retVal = this->pi2cMaster->I2C_Master_Receive_DMA(
			this->esp32i2cSlaveAdress_7bit, pData, Size);	//wraca po zakończeniu odczytu (szyna zajęta / błąd startu / zawieszenie -> assert w i2cMaster)
	if (retVal == HAL_OK) {
		switch (this->i2cRxMaster.state) {
		case i2cReceiveStates::packageDataInReception:
			this->i2cRxMaster.state = i2cReceiveStates::packageDataReceived;
			break;
		default:	//nie powinno wystąpić - masterReceiveData() ustawia ...InReception przed wywołaniem
			pPrintf->feedPrintf("%s RX unexpected state: %d", this->TAG, (int) this->i2cRxMaster.state);
			//todo: zrobić obsługę błędów komunikacji i2c dla stm32 i esp32
			assert(0);
			break;
		}
	} else {
		this->i2cRxMaster.state = i2cReceiveStates::errorpackageDataInReception;
		pPrintf->feedPrintf("%s RX ERROR, Size: %u, HAL status: %d, err: 0x%02lx (0x04 = NACK)", this->TAG,
				(unsigned int) Size, (int) retVal,
				(unsigned long) this->pi2cMaster->getI2cError());
		//todo: zrobić obsługę błędów komunikacji i2c dla stm32 i esp32
		assert(0);
	}
	this->giveESP32I2CInterfaceTimeForDataProcessing();	//przerwa dla esp32 PO zakończeniu odczytu (waitForTransferEnd czeka na STM32, ta funkcja - na esp32); opis przy giveESP32I2CInterfaceTimeForDataProcessing()
	return retVal;
}

/********************************************************************
 * @brief  Daje esp32 czas na przygotowanie się do kolejnej transmisji
 * 			i2c (ESP_I2C_BUS_DELAY).
 *
 * Wywoływać PO każdej zakończonej transmisji z esp32 (zapis i odczyt).
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Dlaczego jest potrzebna, mimo że i2cMaster czeka na koniec
 * 			transmisji (waitForTransferEnd):
 * 			- waitForTransferEnd() czeka na STM32 - aż transmisja na
 * 			  magistrali się skończy (STOP),
 * 			- ta funkcja czeka na ESP32 - aż przetworzy zakończoną
 * 			  transmisję. Sterownik ESP-IDF po każdym STOP wywołuje
 * 			  callback i WYŁĄCZA przerwanie trans_complete; ponownie
 * 			  włącza je dopiero task i2cSlaveReceive (i2c_slave_receive).
 * 			  Zapis STM32 -> ESP32 zakończony w tej przerwie nie wywoła
 * 			  callbacku i ramka PRZEPADA (KONTEKST_I2C_ESP32_STM32.md,
 * 			  p. 3.5).
 * 			Po zapisie chroni następny zapis (np. LED, zaraz po nim
 * 			silnik). Po odczycie chroni zapis wykonany zaraz po odczycie
 * 			(ESP32 po odczycie też wyłącza trans_complete); sam kolejny
 * 			odczyt i tak inicjuje ESP32 impulsem INT.
 * @warning ESP_I2C_BUS_DELAY (hwConfigFile.h) dobrane doświadczalnie.
 * 			Do usunięcia/zmniejszenia, gdy ESP32 będzie uzbrajał
 * 			odbiornik bez opóźnienia lub sygnalizował gotowość.
 *******************************************************************/
void esp32_i2cComunicationDriver::giveESP32I2CInterfaceTimeForDataProcessing(void) {
	vTaskDelay(pdMS_TO_TICKS(ESP_I2C_BUS_DELAY));
}

/********************************************************************
 * @brief  Metoda parsuje,a dokłądnie sprawdza z którego peryferium esp32
 * pochodfzi otrzymana ramka danych i przekazuje tę dane (już konkretne
 * dane) do odpowiedzialnej za odczyt funkcji z namespace "parserFunction"
 *
 * @param  [I2CReceivedFrame] [i2cFrame_transmitQueue] ramka danych  otrzymanych z i2c slave
 *
 * @return NONE
 *
 * @note   NONE
 * @warning NONE
 *******************************************************************/
void esp32_i2cComunicationDriver::parseReceivedData(
		i2cFrame_transmitQueue I2CReceivedFrame) {
	i2cFrame_commonHeader tempI2cFrameCommandHeader; //tymczasowa zmienna, do któej będa kopiowane otrzymane dane (aby zawsze uzyskać sumę crc z prawidłowego miejsca, nawert jeśli zmieni się typredef i2cFrame_commonHeader)
	memcpy(&tempI2cFrameCommandHeader, I2CReceivedFrame.pData,
			sizeof(i2cFrame_commonHeader));

	//kopiowanie danych z otrzymanego bufora do zmiennej tymczasowej
	if (this->isCrcSumCorreect(I2CReceivedFrame,
			tempI2cFrameCommandHeader.crcSum)) {
		switch (tempI2cFrameCommandHeader.commandGroup) {

		case I2C_COMMAND_GROUP_KEYBOARD:
			parserFunction::keyboardToRadioMeny(
					(i2cFrame_keyboardFrame*) I2CReceivedFrame.pData);
			break;
		case I2C_COMMAND_GROUP_BTAUDIO:
			parserFunction::btAudioToBtAudioDevice(
					(i2cFrame_btAudio*) I2CReceivedFrame.pData);	//przetwarzanie w locie (tylko zapis stanu i log); pData zwalnia task parsera po powrocie
			break;
		case I2C_COMMAND_GROUP_SYSTEM:
			this->SystemFrameParser(I2CReceivedFrame);	//przetwarzanie w locie (switch po podkomendzie); pData zwalnia task parsera po powrocie
			break;
		default:
			//printf("%sunknown commandGroup value:0x%x\r\n",this->TAG, tempI2cFrameCommandHeader.commandGroup);
			pPrintf->feedPrintf("%sunknown commandGroup value:0x%x", this->TAG,
					tempI2cFrameCommandHeader.commandGroup);
			assert(0);
		}
	}
}

enum esp32_i2cComunicationDriver::i2cReceiveStates esp32_i2cComunicationDriver::getI2cRxMasaterState(void){
	return this->i2cRxMaster.state;
}

/********************************************************************
 * @brief  Losuje boot ID STM32 (identyfikator bieżącego uruchomienia)
 *
 * Boot ID jest wysyłany w ramkach SYNC / KEEPALIVE (linkData.senderBootId).
 * ESP32 po zmianie boot ID STM32 wie, że STM32 się zrestartował.
 * Źródło: sprzętowy RNG (hrng, HSI48, Clock Error Detection włączone),
 * przy błędzie RNG - licznik SysTick + HAL_GetTick(), z logiem.
 *
 * @param  NONE
 *
 * @return [uint16_t] boot ID, nigdy 0 (0 = "nieznany")
 *
 * @note   Wywoływać po MX_RNG_Init() (main.c) - wywołuje konstruktor.
 * @warning Bez assert przy błędzie RNG - boot ID nie musi być
 * 			kryptograficznie losowy, wystarczy, że różni się przy
 * 			kolejnych startach.
 *******************************************************************/
uint16_t esp32_i2cComunicationDriver::linkGenerateBootId(void) {
	uint32_t randomValue = 0;
	if (HAL_RNG_GenerateRandomNumber(&hrng, &randomValue) != HAL_OK) {
		randomValue = SysTick->VAL ^ (HAL_GetTick() << 16);
		pPrintf->feedPrintf("%s RNG error - boot ID from SysTick.", this->TAG);
	}
	uint16_t bootId = (uint16_t) (randomValue ^ (randomValue >> 16));
	if (bootId == 0) {
		bootId = 1;	//0 zarezerwowane jako "nieznany"
	}
	pPrintf->feedPrintf("%s link boot ID: 0x%04x", this->TAG, (unsigned int) bootId);
	return bootId;
}

/********************************************************************
 * @brief  Nadzór łącza z esp32 - wywoływany cyklicznie przez task i2cLink
 *
 * Krok S1: dopóki esp32 nie odpowie SYNC_ACK z tej sesji
 * (i2cLink.peerBootId == 0), wysyła SYNC. Po odpowiedzi nic nie robi.
 * Kolejne kroki: S3 - maszyna stanów DOWN/UP (ponowny SYNC po utracie
 * łącza), S4 - keep-alive.
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Wywoływać z tasku (i2cLinkSupervisor, co I2C_LINK_SYNC_PERIOD_MS) -
 * 			kolejka TX może czekać do 700 ms przy pełnej kolejce.
 *******************************************************************/
void esp32_i2cComunicationDriver::linkSupervise(void) {
	if (this->i2cLink.peerBootId == 0) {
		this->linkSendSync();
	}
}

/********************************************************************
 * @brief  Wysyła do esp32 ramkę SYNC (synchronizacja łącza)
 *
 * Ramka trafia do kolejki TX (wysyła ją task i2cMasterTransmitToSlaveDataTask).
 * linkData.senderBootId = boot ID STM32, linkData.echoBootId = ostatni
 * znany boot ID esp32 (0 = nieznany). Esp32 odpowiada SYNC_ACK.
 *
 * @param  NONE
 *
 * @return [BaseType_t]
 * @retval [pdTRUE] ramka w kolejce TX
 * @retval [pdFALSE] brak pamięci albo pełna kolejka TX
 *
 * @note   pData: alokowane tutaj (char[]), zwalnia task TX po wysłaniu;
 * 			przy pełnej kolejce zwalnia QueueSend (brak wycieku).
 *******************************************************************/
BaseType_t esp32_i2cComunicationDriver::linkSendSync(void) {
	i2cFrame_system syncFrame = { };	//zerowanie - bajty wypełnienia też wchodzą do CRC
	syncFrame.i2cframeCommandHeader.commandGroup = I2C_COMMAND_GROUP_SYSTEM;
	syncFrame.i2cframeCommandHeader.dataSize = sizeof(i2cFrame_system);
	syncFrame.systemData.systemSubcommand = SYSTEM_I2C_SYNC;
	syncFrame.systemData.systemUnion.linkData.senderBootId = this->i2cLink.ownBootId;
	syncFrame.systemData.systemUnion.linkData.echoBootId = this->i2cLink.peerBootId;
	syncFrame.i2cframeCommandHeader.crcSum = (uint8_t) calculate_checksum(&syncFrame, sizeof(i2cFrame_system));

	i2cFrame_transmitQueue dataToTransmitQueue;
	dataToTransmitQueue.pData = new (std::nothrow) char[sizeof(i2cFrame_system)];	//char[] - zasada alokacji pData (comunicationProtocol.h)
	if (dataToTransmitQueue.pData == nullptr) {
		pPrintf->feedPrintf("%s SYNC - memory allocation error.", this->TAG);
		assert(dataToTransmitQueue.pData);
		return pdFALSE;
	}
	dataToTransmitQueue.slaveDevice7bitAddress = this->esp32i2cSlaveAdress_7bit;
	dataToTransmitQueue.dataSize = sizeof(i2cFrame_system);
	memcpy(dataToTransmitQueue.pData, &syncFrame, sizeof(i2cFrame_system));
	BaseType_t frameQueued = this->pi2cMaster->getTransmitQueue()->QueueSend(&dataToTransmitQueue);	//pełna kolejka - QueueSend zwalnia pData
	pPrintf->feedPrintf("%s SYNC %s, bootId: 0x%04x", this->TAG, (frameQueued == pdTRUE) ? "queued" : "NOT queued",
			(unsigned int) this->i2cLink.ownBootId);
	return frameQueued;
}

/********************************************************************
 * @brief  Parser ramek I2C_COMMAND_GROUP_SYSTEM odebranych z esp32
 *
 * Wszystkie ramki SYSTEM mają tę samą długość (unia systemUnion) -
 * długość sprawdzana raz, potem switch po podkomendzie; każda podkomenda
 * ma własną metodę obsługi. Kolejne komendy systemowe (np. power off) -
 * kolejne case.
 *
 * @param  [receivedFrame] [i2cFrame_transmitQueue] ramka po sprawdzeniu CRC
 * 			(parseReceivedData)
 *
 * @return NONE
 *
 * @note   Zła długość / nieznana podkomenda - log i odrzucenie (bez assert).
 * 			pData zwalnia task parsera (i2cMasterParseReceivedData) po powrocie.
 *******************************************************************/
void esp32_i2cComunicationDriver::SystemFrameParser(i2cFrame_transmitQueue receivedFrame) {
	if (receivedFrame.dataSize != sizeof(i2cFrame_system)) {
		pPrintf->feedPrintf("%s SYSTEM frame wrong length: %u (expected %u)", this->TAG,
				(unsigned int) receivedFrame.dataSize, (unsigned int) sizeof(i2cFrame_system));
		return;
	}
	i2cFrame_system *systemFrame = (i2cFrame_system*) receivedFrame.pData;
	switch (systemFrame->systemData.systemSubcommand) {
	case SYSTEM_I2C_SYNC_ACK:	//esp32 odpowiada na SYNC
		this->linkHandleSyncAck(systemFrame);
		break;
	default:
		pPrintf->feedPrintf("%s unexpected SYSTEM subcommand: 0x%02x", this->TAG,
				(unsigned int) systemFrame->systemData.systemSubcommand);
		break;
	}
}

/********************************************************************
 * @brief  Obsługa SYSTEM_I2C_SYNC_ACK - zapamiętanie boot ID esp32
 *
 * Przyjmowana tylko odpowiedź na SYNC z tej sesji (echoBootId == własny
 * boot ID) - odpowiedź na SYNC sprzed restartu STM32 jest odrzucana.
 * Zmiana boot ID esp32 = esp32 się zrestartował (S1: tylko log;
 * S3: init + post-init aktywnego urządzenia).
 *
 * @param  [systemFrame] [i2cFrame_system*] ramka SYNC_ACK (długość
 * 			sprawdzona w SystemFrameParser)
 *
 * @return NONE
 *
 * @note   Wywoływać z tasku parsera; i2cLink.peerBootId czyta task i2cLink.
 *******************************************************************/
void esp32_i2cComunicationDriver::linkHandleSyncAck(i2cFrame_system *systemFrame) {
	uint16_t senderBootId = systemFrame->systemData.systemUnion.linkData.senderBootId;
	uint16_t echoBootId = systemFrame->systemData.systemUnion.linkData.echoBootId;
	pPrintf->feedPrintf("%s SYNC_ACK received, esp32 bootId: 0x%04x, echo: 0x%04x (own: 0x%04x)", this->TAG,
			(unsigned int) senderBootId, (unsigned int) echoBootId, (unsigned int) this->i2cLink.ownBootId);
	if (echoBootId != this->i2cLink.ownBootId) {
		pPrintf->feedPrintf("%s SYNC_ACK from old session - ignored.", this->TAG);
		return;
	}
	if ((this->i2cLink.peerBootId != 0) && (this->i2cLink.peerBootId != senderBootId)) {
		pPrintf->feedPrintf("%s esp32 restarted (bootId changed).", this->TAG);
	}
	this->i2cLink.peerBootId = senderBootId;
}

#include <SileliS_code/menu_radioMenu.h>
#include <SileliS_code/device_btAudio.h>

extern radioMenu *pRadioMenu;		//from tasksFunctions.cpp
extern btAudioDevice *pBtAudio;		//from tasksFunctions.cpp
namespace parserFunction {
void keyboardToRadioMeny(i2cFrame_keyboardFrame *kbrdFrame) {
	if (pRadioMenu == nullptr) {	//radioMenu tworzone w initTaskFunctions() PO tasku parsera (konstruktor startuje urządzenie -> LED przez kolejkę TX) - klawisz z czasu startu odrzucony; pData zwalnia task parsera
		pPrintf->feedPrintf("parserFunction: keyboard frame dropped - radioMenu not created yet.");
		return;
	}
	pRadioMenu->queueRadioMenuKbrdSend(kbrdFrame->keyboardData.array);
}

void btAudioToBtAudioDevice(i2cFrame_btAudio *btAudioFrame) {
	pBtAudio->processReceivedData(btAudioFrame);
}

}
