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
	this->i2cLink.linkEvents = xEventGroupCreate();	//łącze startuje jako DOWN (bit I2C_LINK_UP_BIT skasowany) - UP po pierwszym SYNC_ACK
	configASSERT(this->i2cLink.linkEvents);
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
 * @note   Bramka łącza: przy łączu DOWN (linkIsUp() == false) do esp32
 * 			przechodzą tylko ramki SYSTEM (SYNC / KEEPALIVE); inne są
 * 			odrzucane z logiem i zwracany jest HAL_ERROR - pData zwalnia
 * 			wywołujący (task TX), jak przy każdym wyniku. Stan urządzeń
 * 			w esp32 odtworzy ReturnInit po UP (comunicationProtocol.h,
 * 			"ŁĄCZE STM32 <-> ESP32", pkt 6-7).
 * @warning Błąd transmisji (NACK - esp32 nie odpowiada: restart,
 * 			programowanie) - log + łącze DOWN (linkSetDown), ramka
 * 			odrzucona; dawniej assert. Długość ramki spoza zakresu (błąd
 * 			programu) - printf + assert(0).
 *******************************************************************/
HAL_StatusTypeDef esp32_i2cComunicationDriver::masterTransmitData(
		i2cFrame_transmitQueue *dataFrame) {
	HAL_StatusTypeDef retVal = HAL_ERROR;
	if ((dataFrame->dataSize >= sizeof(i2cFrame_commonHeader))
			&& (dataFrame->dataSize <= I2C_FRAME_MAX_LEN)) {	//zakres długości ramki (comunicationProtocol.h) - jak w ESP32 i2cSendDataToTransisionQueue()
		uint8_t frameGroup = ((i2cFrame_commonHeader*) dataFrame->pData)->commandGroup;	//dataSize >= nagłówek - sprawdzone wyżej
		if ((this->linkIsUp() == false) && (frameGroup != I2C_COMMAND_GROUP_SYSTEM)) {	//bramka łącza: w DOWN do esp32 tylko ramki SYSTEM (SYNC/KEEPALIVE)
			pPrintf->feedPrintf("%s link DOWN - TX frame group 0x%02x dropped", this->TAG, (unsigned int) frameGroup);
			return HAL_ERROR;	//pData zwalnia wywołujący (task TX), jak przy każdym wyniku
		}
		retVal = this->pi2cMaster->I2C_Master_Transmite_DMA(
				this->esp32i2cSlaveAdress_7bit, (uint8_t*) dataFrame->pData,
				dataFrame->dataSize);	//wraca po zakończeniu wysyłki (szyna zajęta / błąd startu / zawieszenie -> assert w i2cMaster)
		if (retVal != HAL_OK) {
			pPrintf->feedPrintf("%s TX ERROR, dataSize: %u, HAL status: %d, err: 0x%02lx (0x04 = NACK)", this->TAG,
					(unsigned int) dataFrame->dataSize, (int) retVal, (unsigned long) this->pi2cMaster->getI2cError());
			this->linkSetDown("TX error");	//NACK / błąd = esp32 nie odpowiada (restart, programowanie) - ramka odrzucona (pData zwalnia task TX), task i2cLink ponowi SYNC (dawniej assert)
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
 * @warning Błąd odczytu (NACK) i zła długość ramki (śmieci - esp32
 * 			restartuje się / programowany): bufor zwalniany tutaj
 * 			(pData = nullptr), powrót do idle, łącze DOWN (linkSetDown);
 * 			dawniej assert, a stan błędu zostawał na zawsze. Brak pamięci
 * 			(błąd programu) - printf + assert(0).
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
		if (retVal != HAL_OK) {	//błąd odczytu (NACK - esp32 nie odpowiada): bufor z niepełnymi danymi - zwolnienie, nic do parsera
			delete[] static_cast<char*>(dataFrame->pData);
			dataFrame->pData = nullptr;
			this->i2cRxMaster.state = i2cReceiveStates::idle;	//gotowość na kolejną ramkę (dawniej stan błędu zostawał na zawsze -> assert w esp32I2cIntrrruptRequest)
			this->linkSetDown("RX error");
			break;
		}
		dataFrame->dataSize = ((i2cFrame_commonHeader*) dataFrame->pData)->dataSize;	//prawdziwa długość ramki - z nagłówka
		if ((dataFrame->dataSize < sizeof(i2cFrame_commonHeader))
				|| (dataFrame->dataSize > I2C_FRAME_MAX_LEN)) {	//zakres długości ramki (comunicationProtocol.h)
			pPrintf->feedPrintf("%s RX frame length out of range: %u (allowed %u..%u)", this->TAG,
					(unsigned int) dataFrame->dataSize, (unsigned int) sizeof(i2cFrame_commonHeader),
					(unsigned int) I2C_FRAME_MAX_LEN);
			delete[] static_cast<char*>(dataFrame->pData);	//uszkodzona ramka - zwolnienie bufora, nic do parsera
			dataFrame->pData = nullptr;
			this->i2cRxMaster.state = i2cReceiveStates::idle;	//gotowość na kolejną ramkę
			this->linkSetDown("RX bad frame length");	//śmieci zamiast ramki = esp32 restartuje się / programowany (dawniej assert)
			break;
		}
		this->i2cRxMaster.state = i2cReceiveStates::idle;	//gotowość na kolejną ramkę
		break;
	default:	//...InReception, packageDataReceived, error, timeout - nie powinno wystąpić (esp32I2cIntrrruptRequest czeka na idle); pData nie alokowany - powrót do idle zamiast assert
		pPrintf->feedPrintf("%s masterReceiveData() in unexpected state: %d", this->TAG,
				(int) this->i2cRxMaster.state);
		this->i2cRxMaster.state = i2cReceiveStates::idle;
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
 * @warning	Błąd transmisji - log i stan errorpackageDataInReception, bez
 * 			assert; wywołujący (masterReceiveData) zwalnia bufor, wraca do
 * 			idle i przełącza łącze w DOWN.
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
		//bez assert - wywołujący (masterReceiveData) zwalnia bufor, wraca do idle i zgłasza DOWN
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
		if ((this->linkIsUp() == false) && (tempI2cFrameCommandHeader.commandGroup != I2C_COMMAND_GROUP_SYSTEM)) {	//bramka łącza: w DOWN tylko ramki SYSTEM (SYNC_ACK) - comunicationProtocol.h "ŁĄCZE STM32 <-> ESP32", pkt 6
			pPrintf->feedPrintf("%s link DOWN - RX frame group 0x%02x dropped", this->TAG, (unsigned int) tempI2cFrameCommandHeader.commandGroup);
			return;	//pData zwalnia task parsera (i2cMasterParseReceivedData), jak każdą ramkę
		}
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
 * @brief  Nadzór łącza STM32 <-> esp32 - jeden krok maszyny stanów
 *
 * Wywoływana co I2C_LINK_SYNC_PERIOD_MS przez task i2cLink
 * (i2cLinkSupervisor). Działanie zależy od stanu łącza:
 * - DOWN: wysyła SYNC. Esp32 odpowie SYNC_ACK, gdy żyje i ma działające
 *   I2C; linkHandleSyncAck() przełączy wtedy łącze w UP.
 * - UP: sprawdza licznik braków keep-alive:
 *   - >= I2C_LINK_KEEPALIVE_MISSES_TO_DOWN: esp32 nie odpowiada od ~5 s
 *     -> linkSetDown("no KEEPALIVE_ACK") i od razu SYNC;
 *   - > 0: poprzedni KEEPALIVE bez odpowiedzi -> log
 *     "KEEPALIVE_ACK missing (n/5)" (jedyny log keep-alive);
 *   następnie zwiększa licznik i wysyła KEEPALIVE. Poprawny
 *   KEEPALIVE_ACK (linkHandleKeepaliveAck) zeruje licznik.
 * Opis całego mechanizmu: comunicationProtocol.h, "ŁĄCZE STM32 <-> ESP32".
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Kontekst: task i2cLink. Ramki idą przez kolejkę TX
 * 			(linkSendSystemFrame); pData zwalnia task TX, przy pełnej
 * 			kolejce QueueSend. Licznik braków: task i2cLink zwiększa,
 * 			task parsera zeruje - utracone zerowanie (wyścig) = jeden brak
 * 			więcej, bez znaczenia przy progu 5.
 *******************************************************************/
void esp32_i2cComunicationDriver::linkSupervise(void) {
	if (this->linkIsUp() == false) {	//DOWN: SYNC co okres, aż esp32 odpowie SYNC_ACK z tej sesji
		this->linkSendSystemFrame(SYSTEM_I2C_SYNC);
		return;
	}
	if (this->i2cLink.keepaliveMisses >= I2C_LINK_KEEPALIVE_MISSES_TO_DOWN) {	//UP, ale esp32 nie odpowiada na KEEPALIVE
		this->linkSetDown("no KEEPALIVE_ACK");
		this->linkSendSystemFrame(SYSTEM_I2C_SYNC);
		return;
	}
	if (this->i2cLink.keepaliveMisses != 0) {	//poprzedni KEEPALIVE bez odpowiedzi - log tylko przy braku
		pPrintf->feedPrintf("%s KEEPALIVE_ACK missing (%u/%u)", this->TAG,
				(unsigned int) this->i2cLink.keepaliveMisses, (unsigned int) I2C_LINK_KEEPALIVE_MISSES_TO_DOWN);
	}
	this->i2cLink.keepaliveMisses++;	//zeruje go KEEPALIVE_ACK (linkHandleKeepaliveAck)
	this->linkSendSystemFrame(SYSTEM_I2C_KEEPALIVE);
}

/********************************************************************
 * @brief  Stan łącza z esp32
 *
 * Odczyt bitu I2C_LINK_UP_BIT z grupy zdarzeń i2cLink.linkEvents.
 * Używane przez bramki (masterTransmitData, parseReceivedData) i
 * nadzór łącza (linkSupervise).
 *
 * @param  NONE
 *
 * @return [bool]
 * @retval [true] łącze UP
 * @retval [false] łącze DOWN
 *
 * @note   Bezpieczne z dowolnego tasku (grupa zdarzeń FreeRTOS).
 *******************************************************************/
bool esp32_i2cComunicationDriver::linkIsUp(void) {
	return (xEventGroupGetBits(this->i2cLink.linkEvents) & I2C_LINK_UP_BIT) != 0;
}

/********************************************************************
 * @brief  Przejście łącza z esp32 w DOWN
 *
 * Wołane przy:
 * - błędzie transportu: NACK przy zapisie (masterTransmitData) lub
 *   odczycie, śmieciach zamiast ramki (masterReceiveData),
 * - braku KEEPALIVE_ACK (linkSupervise),
 * - wykryciu restartu esp32 (linkHandleKeepaliveAck).
 * Kasuje bit UP: bramki przepuszczają odtąd tylko ramki SYSTEM, a task
 * i2cLink wysyła SYNC co okres. Kasuje też zaległe impulsy INT (semafor
 * zliczający) - to zwykle zakłócenia z restartu esp32, odczyt dla nich
 * dałby tylko śmieci. Log tylko przy zmianie UP -> DOWN (kolejne błędy
 * w stanie DOWN, np. NACK na SYNC, loguje miejsce wykrycia).
 * Opis mechanizmu: comunicationProtocol.h, "ŁĄCZE STM32 <-> ESP32".
 *
 * @param  [reason] [const char*] przyczyna (do logu)
 *
 * @return NONE
 *
 * @note   Wołane z tasków TX, RX, parsera i i2cLink - operacje na grupie
 * 			zdarzeń i xQueueReset są bezpieczne między taskami. Nie
 * 			dotyczy pData (bramki i miejsca wykrycia zwalniają same).
 *******************************************************************/
void esp32_i2cComunicationDriver::linkSetDown(const char *reason) {
	if (this->linkIsUp()) {
		xEventGroupClearBits(this->i2cLink.linkEvents, I2C_LINK_UP_BIT);
		xQueueReset(this->esp32IntrrruptRequest_CountingSemaphore);	//zaległe impulsy INT z poprzedniej sesji - do odrzucenia
		pPrintf->feedPrintf("%s link DOWN (%s)", this->TAG, reason);
	}
}

/********************************************************************
 * @brief  Wysyła do esp32 ramkę SYSTEM z danymi łącza (SYNC / KEEPALIVE)
 *
 * Ramka trafia do kolejki TX (wysyła ją task i2cMasterTransmitToSlaveDataTask;
 * jako ramka SYSTEM przechodzi przez bramkę także przy łączu DOWN).
 * linkData.senderBootId = boot ID STM32, linkData.echoBootId = ostatni
 * znany boot ID esp32 (0 = nieznany). Esp32 odpowiada SYNC_ACK /
 * KEEPALIVE_ACK. Log: SYNC i błędy; KEEPALIVE (co 1 s) bez logu.
 * Opis mechanizmu: comunicationProtocol.h, "ŁĄCZE STM32 <-> ESP32".
 *
 * @param  [systemSubcommand] [uint8_t] SYSTEM_I2C_SYNC albo SYSTEM_I2C_KEEPALIVE
 *
 * @return [BaseType_t]
 * @retval [pdTRUE] ramka w kolejce TX
 * @retval [pdFALSE] brak pamięci albo pełna kolejka TX
 *
 * @note   pData: alokowane tutaj (char[]), zwalnia task TX po wysłaniu;
 * 			przy pełnej kolejce zwalnia QueueSend (brak wycieku).
 *******************************************************************/
BaseType_t esp32_i2cComunicationDriver::linkSendSystemFrame(uint8_t systemSubcommand) {
	i2cFrame_system syncFrame = { };	//zerowanie - bajty wypełnienia też wchodzą do CRC
	syncFrame.i2cframeCommandHeader.commandGroup = I2C_COMMAND_GROUP_SYSTEM;
	syncFrame.i2cframeCommandHeader.dataSize = sizeof(i2cFrame_system);
	syncFrame.systemData.systemSubcommand = systemSubcommand;	//SYNC (łącze DOWN) albo KEEPALIVE (UP)
	syncFrame.systemData.systemUnion.linkData.senderBootId = this->i2cLink.ownBootId;
	syncFrame.systemData.systemUnion.linkData.echoBootId = this->i2cLink.peerBootId;
	syncFrame.i2cframeCommandHeader.crcSum = (uint8_t) calculate_checksum(&syncFrame, sizeof(i2cFrame_system));

	i2cFrame_transmitQueue dataToTransmitQueue;
	dataToTransmitQueue.pData = new (std::nothrow) char[sizeof(i2cFrame_system)];	//char[] - zasada alokacji pData (comunicationProtocol.h)
	if (dataToTransmitQueue.pData == nullptr) {
		pPrintf->feedPrintf("%s SYSTEM 0x%02x - memory allocation error.", this->TAG, (unsigned int) systemSubcommand);
		assert(dataToTransmitQueue.pData);
		return pdFALSE;
	}
	dataToTransmitQueue.slaveDevice7bitAddress = this->esp32i2cSlaveAdress_7bit;
	dataToTransmitQueue.dataSize = sizeof(i2cFrame_system);
	memcpy(dataToTransmitQueue.pData, &syncFrame, sizeof(i2cFrame_system));
	BaseType_t frameQueued = this->pi2cMaster->getTransmitQueue()->QueueSend(&dataToTransmitQueue);	//pełna kolejka - QueueSend zwalnia pData
	if ((systemSubcommand != SYSTEM_I2C_KEEPALIVE) || (frameQueued != pdTRUE)) {	//KEEPALIVE co 1 s - bez logu (tylko błąd)
		pPrintf->feedPrintf("%s SYSTEM 0x%02x %s, bootId: 0x%04x", this->TAG, (unsigned int) systemSubcommand,
				(frameQueued == pdTRUE) ? "queued" : "NOT queued", (unsigned int) this->i2cLink.ownBootId);
	}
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
	case SYSTEM_I2C_KEEPALIVE_ACK:	//esp32 odpowiada na KEEPALIVE
		this->linkHandleKeepaliveAck(systemFrame);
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
 * Zmiana boot ID esp32 = esp32 się zrestartował (log). Gdy łącze było
 * DOWN: zeruje licznik braków keep-alive, przełącza łącze w UP i zleca
 * odtworzenie stanu bieżącego urządzenia w esp32
 * (parserFunction::esp32LinkUpToRadioMenu - klawisz wirtualny
 * ESP32_LINK_RESTORED -> ReturnInit). Opis mechanizmu:
 * comunicationProtocol.h, "ŁĄCZE STM32 <-> ESP32", pkt 5 i 7.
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
	if (this->linkIsUp() == false) {
		this->i2cLink.keepaliveMisses = 0;	//nowa sesja - braki z poprzedniej się nie liczą
		xEventGroupSetBits(this->i2cLink.linkEvents, I2C_LINK_UP_BIT);
		pPrintf->feedPrintf("%s link UP", this->TAG);
		parserFunction::esp32LinkUpToRadioMenu();	//ReturnInit bieżącego urządzenia (ramki z czasu DOWN odrzucone, esp32 mógł się zrestartować)
	}
}

/********************************************************************
 * @brief  Obsługa SYSTEM_I2C_KEEPALIVE_ACK
 *
 * - echoBootId różne od własnego boot ID: odpowiedź z poprzedniej sesji
 *   STM32 - pomijana.
 * - senderBootId różne od zapamiętanego boot ID esp32: esp32 się
 *   zrestartował (np. czysty reset bez zakłóceń na INT - bez błędu
 *   transportu) -> linkSetDown("esp32 restarted"); task i2cLink wyśle
 *   SYNC, po SYNC_ACK łącze UP i ReturnInit bieżącego urządzenia.
 * - w przeciwnym razie zeruje licznik braków keep-alive (bez logu -
 *   ACK przychodzi co 1 s).
 * Opis mechanizmu: comunicationProtocol.h, "ŁĄCZE STM32 <-> ESP32", pkt 5.
 *
 * @param  [systemFrame] [i2cFrame_system*] ramka KEEPALIVE_ACK (długość
 * 			sprawdzona w SystemFrameParser)
 *
 * @return NONE
 *
 * @note   Kontekst: task parsera; pData zwalnia task parsera po powrocie.
 *******************************************************************/
void esp32_i2cComunicationDriver::linkHandleKeepaliveAck(i2cFrame_system *systemFrame) {
	if (systemFrame->systemData.systemUnion.linkData.echoBootId != this->i2cLink.ownBootId) {
		return;	//odpowiedź z poprzedniej sesji STM32 - pomijana
	}
	if (systemFrame->systemData.systemUnion.linkData.senderBootId != this->i2cLink.peerBootId) {
		pPrintf->feedPrintf("%s esp32 restarted (bootId 0x%04x -> 0x%04x).", this->TAG,
				(unsigned int) this->i2cLink.peerBootId, (unsigned int) systemFrame->systemData.systemUnion.linkData.senderBootId);
		this->linkSetDown("esp32 restarted");
		return;
	}
	this->i2cLink.keepaliveMisses = 0;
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

/********************************************************************
 * @brief  Zlecenie odtworzenia stanu bieżącego urządzenia w ESP32 po
 * 			przejściu łącza w UP (wkłada klawisz wirtualny do menu)
 *
 * Wołana z esp32_i2cComunicationDriver::linkHandleSyncAck() przy każdym
 * przejściu łącza w UP. Wkłada klawisz wirtualny ESP32_LINK_RESTORED
 * (kod HMI_INPUT_VIRTUAL 'N') do kolejki klawiszy radioMenu - tej
 * samej, do której trafiają klawisze z ESP32 (keyboardToRadioMeny).
 * Task menu wykona go w swoim wątku, po klawiszach już czekających:
 * radioMenu::menuFunction_esp32LinkRestored() -> ReturnInit bieżącego
 * urządzenia. Opis mechanizmu: comunicationProtocol.h, pkt 7.
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Kontekst: task parsera. queueRadioMenuKbrdSend() czeka do
 * 			700 ms przy pełnej kolejce menu. pRadioMenu == nullptr nie
 * 			powinno wystąpić (task i2cLink powstaje po radioMenu) - wtedy
 * 			nic nie robi; konstruktor menu i tak inicjuje urządzenie.
 *******************************************************************/
void esp32LinkUpToRadioMenu(void) {
	if (pRadioMenu == nullptr) {
		return;
	}
	keyboardUnion linkRestoredKey = { ESP32_LINK_RESTORED };
	pRadioMenu->queueRadioMenuKbrdSend(&linkRestoredKey);
}

}
