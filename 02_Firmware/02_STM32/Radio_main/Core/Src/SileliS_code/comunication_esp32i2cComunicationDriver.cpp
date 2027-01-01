/*
 * esp32i2sComunicationDriver.cpp
 *
 *  Created on: Aug 2, 2024
 *      Author: dbank
 */

//#include "esp32i2cComunicationDriver.h"
#include <SileliS_code/comunication_esp32i2cComunicationDriver.h>
#include <SileliS_code/comunication_esp32Link.h>	//łącze z esp32 (esp32Link) - bramki, błędy transportu, ramki SYSTEM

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
	//obiekt łącza (esp32Link) podłącza initTaskFunctions() przez attachLink() - zaraz po utworzeniu obu obiektów, przed taskami I2C
}

/********************************************************************
 * @brief  Podłącza obiekt łącza z esp32 (esp32Link)
 *
 * Transport korzysta z łącza w trzech miejscach: bramki (isUp() w
 * masterTransmitData i parseReceivedData), zgłaszanie błędów transportu
 * (setDown() w masterTransmitData / masterReceiveData) i ramki SYSTEM
 * (SystemFrameParser() w parseReceivedData). Opis podziału:
 * comunicationLink.h, pkt 0.
 *
 * @param  [pointer_to_esp32Link] [esp32Link*] obiekt łącza
 *
 * @return NONE
 *
 * @note   Wywołać raz w initTaskFunctions(), PRZED utworzeniem tasków
 * 			I2C - od tej chwili pLink nie jest nullptr (metody transportu
 * 			nie sprawdzają go ponownie).
 *******************************************************************/
void esp32_i2cComunicationDriver::attachLink(esp32Link *pointer_to_esp32Link) {
	configASSERT(pointer_to_esp32Link);
	this->pLink = pointer_to_esp32Link;
}

/********************************************************************
 * @brief  Kasuje zaległe impulsy INT z esp32 (semafor zliczający)
 *
 * Woła esp32Link::setDown() przy przejściu łącza w DOWN: impulsy INT
 * zebrane przed DOWN to zwykle zakłócenia z restartu / programowania
 * esp32 - odczyt dla nich dałby tylko śmieci.
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   xQueueReset na semaforze - bezpieczne między taskami (nie z ISR).
 *******************************************************************/
void esp32_i2cComunicationDriver::discardPendingInterruptRequests(void) {
	xQueueReset(this->esp32IntrrruptRequest_CountingSemaphore);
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
 * @note   S4b3b: liczenie błędów CRC z rzędu, log każdego błędu i
 * 			przejście w DOWN po I2C_LINK_CRC_ERRORS_TO_DOWN - w obiekcie
 * 			łącza (esp32Link::reportRxCrcOk / reportRxCrcError).
 *******************************************************************/
BaseType_t esp32_i2cComunicationDriver::isCrcSumCorreect(
		i2cFrame_transmitQueue I2CReceivedFrame, uint8_t crcSum) {

	if (crcSum
			== calculate_checksum(I2CReceivedFrame.pData,
					I2CReceivedFrame.dataSize)) {
		this->pLink->reportRxCrcOk();	//S4b3b: licznik błędów CRC z rzędu - w obiekcie łącza
		return pdPASS;
	} else {
		this->pLink->reportRxCrcError();	//S4b3b: log z licznikiem; I2C_LINK_CRC_ERRORS_TO_DOWN z rzędu -> DOWN (esp32Link)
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
 * @note   Bramka łącza: przy łączu DOWN (pLink->isUp() == false) do
 * 			esp32 przechodzą tylko ramki SYSTEM (SYNC / KEEPALIVE); inne
 * 			są odrzucane z logiem i zwracany jest HAL_ERROR - pData
 * 			zwalnia wywołujący (task TX), jak przy każdym wyniku. Stan
 * 			urządzeń w esp32 odtworzy ReturnInit po UP (comunicationLink.h,
 * 			pkt 6-7).
 * @warning Błąd transmisji (obsłużony w i2cMaster::i2cErrorHandler:
 * 			NACK - ponowienia, błąd magistrali - odzyskanie) - log + łącze
 * 			DOWN (esp32Link::setDown), ramka odrzucona. Długość ramki spoza
 * 			zakresu (błąd programu) - I2C_ERR_TX_BAD_LENGTH -> FATAL
 * 			(assert).
 *******************************************************************/
HAL_StatusTypeDef esp32_i2cComunicationDriver::masterTransmitData(
		i2cFrame_transmitQueue *dataFrame) {
	HAL_StatusTypeDef retVal = HAL_ERROR;
	if ((dataFrame->dataSize >= sizeof(i2cFrame_commonHeader))
			&& (dataFrame->dataSize <= I2C_FRAME_MAX_LEN)) {	//zakres długości ramki (comunicationProtocol.h) - jak w ESP32 i2cSendDataToTransisionQueue()
		uint8_t frameGroup = ((i2cFrame_commonHeader*) dataFrame->pData)->commandGroup;	//dataSize >= nagłówek - sprawdzone wyżej
		if ((this->pLink->isUp() == false) && (frameGroup != I2C_COMMAND_GROUP_SYSTEM)) {	//bramka łącza: w DOWN do esp32 tylko ramki SYSTEM (SYNC/KEEPALIVE)
			pPrintf->feedPrintf("%s link DOWN - TX frame group 0x%02x dropped", this->TAG, (unsigned int) frameGroup);
			return HAL_ERROR;	//pData zwalnia wywołujący (task TX), jak przy każdym wyniku
		}
		retVal = this->pi2cMaster->I2C_Master_Transmite_DMA(
				this->esp32i2cSlaveAdress_7bit, (uint8_t*) dataFrame->pData,
				dataFrame->dataSize);	//wraca po zakończeniu wysyłki; błędy (NACK po ponowieniach, błąd magistrali - odzyskana) obsłużył i2cMaster::i2cErrorHandler
		if (retVal != HAL_OK) {
			pPrintf->feedPrintf("%s TX ERROR, dataSize: %u, HAL status: %d, err: 0x%02lx (0x04 = NACK; 0 - magistrala odzyskana, szczegóły w logu i2cErrorHandler)", this->TAG,
					(unsigned int) dataFrame->dataSize, (int) retVal, (unsigned long) this->pi2cMaster->getI2cError());
			this->pLink->setDown("TX error");	//akcja handlera RETRY wyczerpana / BUS_RECOVERED: ramka odrzucona (pData zwalnia task TX), łącze DOWN - task i2cLink ponowi SYNC
		}
		this->giveESP32I2CInterfaceTimeForDataProcessing();	//przerwa dla esp32 PO zakończeniu wysyłki (waitForTransferEnd czeka na STM32, ta funkcja - na esp32); opis przy giveESP32I2CInterfaceTimeForDataProcessing()
	} else {
		pPrintf->feedPrintf("%s TX frame length out of range: %u (allowed %u..%u)", this->TAG,
				(unsigned int) dataFrame->dataSize, (unsigned int) sizeof(i2cFrame_commonHeader),
				(unsigned int) I2C_FRAME_MAX_LEN);	//pData zwalnia wywołujący (i2cMasterTransmitToSlaveDataTask) - bez zmian
		i2cErrorAction action = this->pi2cMaster->i2cErrorHandler(this->esp32i2cSlaveAdress_7bit, I2C_ERR_TX_BAD_LENGTH, dataFrame->dataSize);	//ramkę zbudował program - FATAL
		assert(action != I2C_ERR_ACTION_FATAL);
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
 * @warning Błąd odczytu (obsłużony w i2cMaster) i zła długość ramki
 * 			(I2C_ERR_RX_BAD_LENGTH - śmieci: esp32 restartuje się /
 * 			programowany): bufor zwalniany tutaj (pData = nullptr), powrót
 * 			do idle, łącze DOWN (esp32Link::setDown). Nieoczekiwany stan -
 * 			I2C_ERR_BAD_STATE -> łącze DOWN. Brak pamięci -
 * 			I2C_ERR_NO_MEMORY -> log, łącze DOWN.
 *******************************************************************/
HAL_StatusTypeDef esp32_i2cComunicationDriver::masterReceiveData(
		i2cFrame_transmitQueue *dataFrame) {
	HAL_StatusTypeDef retVal = HAL_ERROR;
	switch (this->i2cRxMaster.state) {
	case i2cReceiveStates::idle:	//jeden impuls INT = jedna ramka
		dataFrame->pData = new (std::nothrow) char[I2C_FRAME_LEN_ESP32_TO_STM32];	//char[] - zasada alokacji pData (comunicationProtocol.h)
		if (dataFrame->pData == nullptr) {
			//C4 (chwilowy brak RAM zatrzymywał odbiór z ESP32 na stałe): stan zostaje idle, a ESP32 wysłał ramkę, której nikt nie
			//odczyta - łącze DOWN i synchronizacja od nowa. Bez assert: RAM zwykle zaraz się zwalnia (koniec utworu).
			this->pi2cMaster->i2cErrorHandler(this->esp32i2cSlaveAdress_7bit, I2C_ERR_NO_MEMORY, I2C_FRAME_LEN_ESP32_TO_STM32);	//log, licznik
			this->pLink->setDown("RX no memory");
			break;	//pData == nullptr - nic do zwolnienia
		}
		this->i2cRxMaster.state = i2cReceiveStates::packageDataInReception;	//PRZED startem DMA
		retVal = this->masterReceiveFromESP32_DMA((uint8_t*) dataFrame->pData,
				I2C_FRAME_LEN_ESP32_TO_STM32);	//błędy obsłużył i2cMaster::i2cErrorHandler (NACK po ponowieniach, błąd magistrali - odzyskana)
		if (retVal != HAL_OK) {	//odczyt nieudany: bufor z niepełnymi danymi - zwolnienie, nic do parsera
			delete[] static_cast<char*>(dataFrame->pData);
			dataFrame->pData = nullptr;
			this->i2cRxMaster.state = i2cReceiveStates::idle;	//gotowość na kolejną ramkę (dawniej stan błędu zostawał na zawsze -> assert w esp32I2cIntrrruptRequest)
			this->pLink->setDown("RX error");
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
			if (this->pi2cMaster->i2cErrorHandler(this->esp32i2cSlaveAdress_7bit, I2C_ERR_RX_BAD_LENGTH, dataFrame->dataSize) == I2C_ERR_ACTION_RESYNC_DEVICE) {
				this->pLink->setDown("RX bad frame length");	//śmieci zamiast ramki = esp32 restartuje się / programowany
			}
			break;
		}
		this->i2cRxMaster.state = i2cReceiveStates::idle;	//gotowość na kolejną ramkę
		break;
	default:	//...InReception, packageDataReceived, error, timeout - nie powinno wystąpić (esp32I2cIntrrruptRequest czeka na idle); pData nie alokowany - powrót do idle zamiast assert
		pPrintf->feedPrintf("%s masterReceiveData() in unexpected state: %d", this->TAG,
				(int) this->i2cRxMaster.state);
		this->i2cRxMaster.state = i2cReceiveStates::idle;
		if (this->pi2cMaster->i2cErrorHandler(this->esp32i2cSlaveAdress_7bit, I2C_ERR_BAD_STATE, 0) == I2C_ERR_ACTION_RESYNC_DEVICE) {
			this->pLink->setDown("RX bad state");	//maszyna stanów odbioru rozjechana - synchronizacja łącza od nowa
		}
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
 * 			PRZED wywołaniem tej metody. Błędy transmisji (NACK, błąd
 * 			magistrali, zajęta szyna, STALL) obsługuje
 * 			i2cMaster::i2cErrorHandler wewnątrz I2C_Master_Receive_DMA;
 * 			nieoczekiwany stan odbioru - handler (I2C_ERR_BAD_STATE) +
 * 			HAL_ERROR (dawniej assert).
 * @warning	Błąd transmisji - log i stan errorpackageDataInReception, bez
 * 			assert; wywołujący (masterReceiveData) zwalnia bufor, wraca do
 * 			idle i przełącza łącze w DOWN.
 *******************************************************************/
HAL_StatusTypeDef esp32_i2cComunicationDriver::masterReceiveFromESP32_DMA(
		uint8_t *pData, uint16_t Size) {
	HAL_StatusTypeDef retVal = this->pi2cMaster->I2C_Master_Receive_DMA(
			this->esp32i2cSlaveAdress_7bit, pData, Size);	//wraca po zakończeniu odczytu; błędy obsłużył i2cMaster::i2cErrorHandler
	if (retVal == HAL_OK) {
		switch (this->i2cRxMaster.state) {
		case i2cReceiveStates::packageDataInReception:
			this->i2cRxMaster.state = i2cReceiveStates::packageDataReceived;
			break;
		default:	//nie powinno wystąpić - masterReceiveData() ustawia ...InReception przed wywołaniem
			pPrintf->feedPrintf("%s RX unexpected state: %d", this->TAG, (int) this->i2cRxMaster.state);
			this->pi2cMaster->i2cErrorHandler(this->esp32i2cSlaveAdress_7bit, I2C_ERR_BAD_STATE, (uint32_t) this->i2cRxMaster.state);	//akcja RESYNC_DEVICE: HAL_ERROR -> wywołujący (masterReceiveData) zwalnia bufor, idle, łącze DOWN
			this->i2cRxMaster.state = i2cReceiveStates::errorpackageDataInReception;
			retVal = HAL_ERROR;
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
 * @note   Kolejność kontroli: CRC (zły - esp32Link, licznik błędów CRC
 * 			z rzędu), bramka łącza (DOWN - tylko SYSTEM), długość ramki
 * 			równa sizeof(ramki) jej grupy (KEYBOARD, BTAUDIO; SYSTEM -
 * 			esp32Link::SystemFrameParser) - inna:
 * 			I2C_ERR_LENGTH_GROUP_MISMATCH, nieznana grupa:
 * 			I2C_ERR_UNKNOWN_GROUP (obie: akcja DROP_FRAME, dawniej
 * 			assert). pData każdej ramki zwalnia task parsera
 * 			(i2cMasterParseReceivedData) po powrocie.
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
		if ((this->pLink->isUp() == false) && (tempI2cFrameCommandHeader.commandGroup != I2C_COMMAND_GROUP_SYSTEM)) {	//bramka łącza: w DOWN tylko ramki SYSTEM (SYNC_ACK / KEEPALIVE_ACK) - comunicationLink.h, pkt 6
			pPrintf->feedPrintf("%s link DOWN - RX frame group 0x%02x dropped", this->TAG, (unsigned int) tempI2cFrameCommandHeader.commandGroup);
			return;	//pData zwalnia task parsera (i2cMasterParseReceivedData), jak każdą ramkę
		}
		switch (tempI2cFrameCommandHeader.commandGroup) {

		case I2C_COMMAND_GROUP_KEYBOARD:
			if (I2CReceivedFrame.dataSize != sizeof(i2cFrame_keyboardFrame)) {	//CRC poprawne, ale długość nie pasuje do grupy - odrzucić (akcja DROP_FRAME)
				this->pi2cMaster->i2cErrorHandler(this->esp32i2cSlaveAdress_7bit, I2C_ERR_LENGTH_GROUP_MISMATCH, (I2C_COMMAND_GROUP_KEYBOARD << 8) | I2CReceivedFrame.dataSize);
				break;
			}
			parserFunction::keyboardToRadioMeny(
					(i2cFrame_keyboardFrame*) I2CReceivedFrame.pData);
			break;
		case I2C_COMMAND_GROUP_BTAUDIO:
			if (I2CReceivedFrame.dataSize != sizeof(i2cFrame_btAudio)) {	//jak wyżej
				this->pi2cMaster->i2cErrorHandler(this->esp32i2cSlaveAdress_7bit, I2C_ERR_LENGTH_GROUP_MISMATCH, (I2C_COMMAND_GROUP_BTAUDIO << 8) | I2CReceivedFrame.dataSize);
				break;
			}
			parserFunction::btAudioToBtAudioDevice(
					(i2cFrame_btAudio*) I2CReceivedFrame.pData);	//przetwarzanie w locie (tylko zapis stanu i log); pData zwalnia task parsera po powrocie
			break;
		case I2C_COMMAND_GROUP_SYSTEM:
			this->pLink->SystemFrameParser(I2CReceivedFrame);	//ramki łącza - esp32Link (switch po podkomendzie, przetwarzanie w locie); pData zwalnia task parsera po powrocie
			break;
		default:
			//printf("%sunknown commandGroup value:0x%x\r\n",this->TAG, tempI2cFrameCommandHeader.commandGroup);
			pPrintf->feedPrintf("%sunknown commandGroup value:0x%x", this->TAG,
					tempI2cFrameCommandHeader.commandGroup);
			this->pi2cMaster->i2cErrorHandler(this->esp32i2cSlaveAdress_7bit, I2C_ERR_UNKNOWN_GROUP, tempI2cFrameCommandHeader.commandGroup);	//akcja DROP_FRAME - ramka odrzucona (dawniej assert); pData zwalnia task parsera
			break;
		}
	}
}

enum esp32_i2cComunicationDriver::i2cReceiveStates esp32_i2cComunicationDriver::getI2cRxMasaterState(void){
	return this->i2cRxMaster.state;
}

#include <SileliS_code/menu_radioMenu.h>
#include <SileliS_code/device_audio_esp32bluetooth.h>	//esp32BtControl::processReceivedData() - stan BT z ESP32
#include <SileliS_code/device_powerOff.h>	//isRadioPowerOffInProgress() - klawisze odrzucane w trakcie wyłączania

extern radioMenu *pRadioMenu;		//from tasksFunctions.cpp
extern radioMegaStruct radioStruct;	//from tasksFunctions.cpp - stan BT (radioStruct.audioDevices.bluetooth)
namespace parserFunction {
void keyboardToRadioMeny(i2cFrame_keyboardFrame *kbrdFrame) {
	if (pRadioMenu == nullptr) {	//radioMenu tworzone w initTaskFunctions() PO tasku parsera (konstruktor startuje urządzenie -> LED przez kolejkę TX) - klawisz z czasu startu odrzucony; pData zwalnia task parsera
		pPrintf->feedPrintf("parserFunction: keyboard frame dropped - radioMenu not created yet.");
		return;
	}
	if (isRadioPowerOffInProgress()) {	//task menu w radioPowerOff() - nie wróci do kolejki; bez czekania do 700 ms na pełnej kolejce; pData zwalnia task parsera
		pPrintf->feedPrintf("parserFunction: keyboard frame dropped - power off in progress.");
		return;
	}
	//C2 (długi POWER nie działał przy zawieszonym menu): termin wyłączenia już tutaj, bo klawisz może nie dojść do menu
	if ((kbrdFrame->keyboardData.kbrdValue.input == HMI_INPUT_BUTTON) && (kbrdFrame->keyboardData.kbrdValue.value == KBRD_VALUE_POWER_LONG)) {
		radioPowerOffDeadlineStart();
	}
	if (pRadioMenu->queueRadioMenuKbrdSend(kbrdFrame->keyboardData.array, pdMS_TO_TICKS(MENU_KBRD_QUEUE_PARSER_TIMEOUT_MS)) != pdTRUE) {	//menu zajęte (kolejka pełna) - klawisz gubiony zamiast blokować parser łącza (dawniej do 700 ms bez sprawdzenia wyniku)
		pPrintf->feedPrintf("parserFunction: keyboard frame dropped - radioMenu queue full (input 0x%02x value 0x%02x).",
				(unsigned int) kbrdFrame->keyboardData.array[0], (unsigned int) kbrdFrame->keyboardData.array[1]);
	}
}

void btAudioToBtAudioDevice(i2cFrame_btAudio *btAudioFrame) {
	esp32BtControl::processReceivedData(btAudioFrame, &radioStruct.audioDevices.bluetooth);	//statyczna - zapis stanu także bez obiektu BT (inne źródło, migawka po wyjściu z BT)
}

/********************************************************************
 * @brief  Zlecenie odtworzenia stanu bieżącego urządzenia w ESP32 po
 * 			przejściu łącza w UP (wkłada klawisz wirtualny do menu)
 *
 * Wołana z esp32Link::handleSyncAck() przy każdym
 * przejściu łącza w UP. Wkłada klawisz wirtualny ESP32_LINK_RESTORED_VIRTUAL_KEYBOARD
 * (kod HMI_INPUT_VIRTUAL 'N') do kolejki klawiszy radioMenu - tej
 * samej, do której trafiają klawisze z ESP32 (keyboardToRadioMeny).
 * Task menu wykona go w swoim wątku, po klawiszach już czekających:
 * radioMenu::menuFunction_esp32LinkRestored() -> ReturnInit bieżącego
 * urządzenia. Opis mechanizmu: comunicationLink.h, pkt 7.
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
	if ((pRadioMenu == nullptr) || isRadioPowerOffInProgress()) {	//power off w toku - ReturnInit niepotrzebny, menu go już nie obsłuży
		return;
	}
	keyboardUnion linkRestoredKey = { ESP32_LINK_RESTORED_VIRTUAL_KEYBOARD };
	if (pRadioMenu->queueRadioMenuKbrdSend(&linkRestoredKey) != pdTRUE) {	//B9a (brak śladu w logu): bez tego klawisza diody i klawisze ESP32 zostają stare
		pPrintf->feedPrintf("parserFunction: ESP32 link restored key dropped - radioMenu queue full.");
	}
}

/********************************************************************
 * @brief  S4c: zlecenie power off radia po zbyt długim braku łącza z
 * 			esp32 (wkłada klawisz wirtualny do menu)
 *
 * Wołana z esp32Link::checkDownTooLong() (task i2cLink, tylko wersja
 * Release). Wkłada klawisz wirtualny ESP32_LINK_LOST_POWER_OFF_VIRTUAL_KEYBOARD (kod
 * HMI_INPUT_VIRTUAL 'N') do kolejki klawiszy radioMenu; task menu
 * wykona radioMenu::menuFunction_esp32LinkLostPowerOff() ->
 * radioPowerOff(). Opis mechanizmu: comunicationLink.h.
 *
 * @param  NONE
 *
 * @return [BaseType_t] pdTRUE - klawisz w kolejce albo nic do zrobienia;
 * 			pdFALSE - kolejka menu pełna, wywołać ponownie
 *
 * @note   Kontekst: task i2cLink. queueRadioMenuKbrdSend() czeka do
 * 			700 ms przy pełnej kolejce menu. Power off już w toku albo
 * 			brak radioMenu - nic nie robi.
 *******************************************************************/
BaseType_t esp32LinkLostToRadioMenu(void) {
	if ((pRadioMenu == nullptr) || isRadioPowerOffInProgress()) {
		return pdTRUE;
	}
	keyboardUnion linkLostKey = { ESP32_LINK_LOST_POWER_OFF_VIRTUAL_KEYBOARD };
	return pRadioMenu->queueRadioMenuKbrdSend(&linkLostKey);
}

/********************************************************************
 * @brief  Zlecenie odświeżenia diody statusu (led3, errorLed)
 * 			urządzenia sender (wkłada klawisz wirtualny do menu, gdy
 * 			sender jest bieżącym węzłem menu)
 *
 * NIE USTAWIA KOLORU I NIE DOTYKA DIOD - TYLKO PROSI O ODŚWIEŻENIE LED3!
 * ENUM SŁUŻY TYLKO DO SPRAWDZENIA, CZY ZGŁASZAJĄCY JEST AKTYWNY W MENU.
 * Funkcję led3 wyznacza bindowanie klawisza (ReturnInit aktywnego
 * urządzenia), nie enum. Zasady dla każdego urządzenia (też nowych):
 * 1. task / parser zapisuje tylko stan SWOJEGO urządzenia,
 * 2. potem woła led3RefreshToRadioMenu(swój enum),
 * 3. setLed(errorLed, ...) tylko w xxx_Led3Refresh(), przed wysłaniem -
 *    inaczej kolor obcego urządzenia trafi na diodę aktywnego.
 *
 * Wołana przez wykrywającego zmianę stanu, od którego zależy led3
 * (BT: parser ramek stanu połączenia; później SD/USB: nośnik, tuner:
 * antena) oraz na końcu KAŻDEGO ReturnInit urządzenia (led3 od razu
 * wg bieżącego stanu - po wyczyszczeniu diod). Wkłada klawisz wirtualny LED3REFRESH_VIRTUAL_KEYBOARD (kod
 * HMI_INPUT_VIRTUAL 'N') do kolejki klawiszy radioMenu; task menu
 * wykona funkcję led3 BIEŻĄCEGO urządzenia (wiązaną w jego
 * ReturnInit) - ta przelicza kolor ze swojego stanu i wysyła diodę.
 *
 * GUARD: zgłoszenie od urządzenia, które NIE jest bieżącym węzłem menu
 * (np. BT lub włożony pendrive / karta SD, gdy gra FM albo otwarte są
 * peryferia), jest pomijane po cichu - porównanie enumów (liczb)
 * sender.enumVal z radioMenu::getCurrentDeviceEnumAndName().enumVal.
 * Odczyt bieżącego węzła z innego tasku bez blokady - opis
 * nieszkodliwości w radioMenu::getCurrentDeviceEnumAndName().
 *
 * @param  [sender] [radioDeviceNameEnum_t] urządzenie zgłaszające zmianę
 * 			(radioDeviceEnumToName::getDeviceEnumAndName(RADIO_DEVICE_xx));
 * 			ReturnInit urządzenia podaje swój enum (zawsze bieżący - przechodzi)
 *
 * @return NONE
 *
 * @note   Czeka max MENU_KBRD_QUEUE_PARSER_TIMEOUT_MS (nie 700 ms jak
 * 			esp32LinkUpToRadioMenu) - woła ją task parsera albo sam task
 * 			menu (ReturnInit - własna kolejka, bez zakleszczenia); pełna
 * 			kolejka menu - klawisz gubiony + log (następny ReturnInit
 * 			ustawi led3 z aktualnego stanu). Power off w toku albo brak
 * 			radioMenu - nic nie robi.
 *******************************************************************/
void led3RefreshToRadioMenu(radioDeviceEnumToName::radioDeviceNameEnum_t sender) {
	if ((pRadioMenu == nullptr) || isRadioPowerOffInProgress()) {
		return;
	}
	if (sender.enumVal != pRadioMenu->getCurrentDeviceEnumAndName().enumVal) {	//zgłoszenie od urządzenia, które nie jest bieżącym węzłem menu - led3 należy do innego urządzenia
		return;
	}
	keyboardUnion led3RefreshKey = { LED3REFRESH_VIRTUAL_KEYBOARD };
	if (pRadioMenu->queueRadioMenuKbrdSend(&led3RefreshKey, pdMS_TO_TICKS(MENU_KBRD_QUEUE_PARSER_TIMEOUT_MS)) != pdTRUE) {
		pPrintf->feedPrintf("parserFunction: LED3 refresh key dropped - radioMenu queue full.");
	}
}

}
