/*
 * comunication_esp32Link.cpp
 *
 * Łącze STM32 <-> ESP32 po stronie STM32 (SYNC, KEEPALIVE, DOWN/UP).
 * Opis mechanizmu: comunicationLink.h. Kod przeniesiony bez zmiany
 * działania z esp32_i2cComunicationDriver (krok R1, 2026-12-06).
 */

#include <SileliS_code/comunication_esp32Link.h>
#include <SileliS_code/comunication_esp32i2cComunicationDriver.h>	//transport: adres slave, discardPendingInterruptRequests(), parserFunction::esp32LinkUpToRadioMenu()
#include <SileliS_code/device_powerOff.h>	//radioPowerOffDeadlineStart() - wyłączenie mimo zawieszonego menu
#include "rng.h"	//hrng - boot ID łącza (generateBootId)

extern myPrintfTask *pPrintf;
extern i2cMaster *pi2cMaster;	//tasksFunctions.cpp - i2cErrorHandler (błędy protokołu ramek SYSTEM)

/********************************************************************
 * @brief  Konstruktor łącza z ESP32
 *
 * Losuje boot ID STM32 i tworzy grupę zdarzeń stanu łącza. Łącze
 * startuje jako DOWN (bit I2C_LINK_UP_BIT skasowany) - UP po pierwszym
 * poprawnym SYNC_ACK (handleSyncAck).
 *
 * @param  [pointer_to_transmitQueue] [i2cQueue4DynamicData*] kolejka TX
 * 			transportu (pi2cMaster->getTransmitQueue()) - przez nią idą
 * 			ramki SYNC / KEEPALIVE
 * @param  [pointer_to_esp32Driver] [esp32_i2cComunicationDriver*]
 * 			transport I2C z esp32 (adres slave, kasowanie zaległych INT
 * 			przy DOWN)
 *
 * @return [NONE]
 *
 * @note   Tworzyć po MX_RNG_Init() (main.c) i po obiekcie transportu,
 * 			PRZED taskami I2C (initTaskFunctions); zaraz potem
 * 			esp32_i2cComunicationDriver::attachLink(). Boot ID trafia do
 * 			logu ("link boot ID").
 *******************************************************************/
esp32Link::esp32Link(i2cQueue4DynamicData *pointer_to_transmitQueue,
		esp32_i2cComunicationDriver *pointer_to_esp32Driver) {
	this->pTransmitQueue = pointer_to_transmitQueue;
	configASSERT(this->pTransmitQueue);
	this->pESP32Driver = pointer_to_esp32Driver;
	configASSERT(this->pESP32Driver);
	this->i2cLink.ownBootId = this->generateBootId();	//MX_RNG_Init() wywołane w main() przed startem schedulera
	this->i2cLink.linkEvents = xEventGroupCreate();	//łącze startuje jako DOWN (bit I2C_LINK_UP_BIT skasowany) - UP po pierwszym SYNC_ACK
	configASSERT(this->i2cLink.linkEvents);
	this->i2cLink.downSinceTick = xTaskGetTickCount();	//S4c: łącze startuje jako DOWN - liczenie czasu do power off od startu (ESP32 nie odpowiada od początku)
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
uint16_t esp32Link::generateBootId(void) {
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
 *   I2C; handleSyncAck() przełączy wtedy łącze w UP.
 * - UP: sprawdza licznik braków keep-alive:
 *   - >= I2C_LINK_KEEPALIVE_MISSES_TO_DOWN: esp32 nie odpowiada od ~5 s
 *     -> setDown("no KEEPALIVE_ACK") i od razu SYNC;
 *   - > 0: poprzedni KEEPALIVE bez odpowiedzi -> log
 *     "KEEPALIVE_ACK missing (n/5)" (jedyny log keep-alive);
 *   następnie zwiększa licznik i wysyła KEEPALIVE. Poprawny
 *   KEEPALIVE_ACK (handleKeepaliveAck) zeruje licznik.
 * Opis całego mechanizmu: comunicationLink.h.
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Kontekst: task i2cLink. Ramki idą przez kolejkę TX
 * 			(sendSystemFrame); pData zwalnia task TX, przy pełnej
 * 			kolejce QueueSend. Licznik braków: task i2cLink zwiększa,
 * 			task parsera zeruje - utracone zerowanie (wyścig) = jeden brak
 * 			więcej, bez znaczenia przy progu 5.
 *******************************************************************/
void esp32Link::supervise(void) {
	if (this->isUp() == false) {	//DOWN: SYNC co okres, aż esp32 odpowie SYNC_ACK z tej sesji
		this->checkDownTooLong();	//S4c: DOWN zbyt długo -> Debug: log, Release: power off
		this->sendSystemFrame(SYSTEM_I2C_SYNC);
		return;
	}
	if (this->i2cLink.keepaliveMisses >= I2C_LINK_KEEPALIVE_MISSES_TO_DOWN) {	//UP, ale esp32 nie odpowiada na KEEPALIVE
		this->setDown("no KEEPALIVE_ACK");
		this->sendSystemFrame(SYSTEM_I2C_SYNC);
		return;
	}
	if (this->i2cLink.keepaliveMisses != 0) {	//poprzedni KEEPALIVE bez odpowiedzi - log tylko przy braku
		pPrintf->feedPrintf("%s KEEPALIVE_ACK missing (%u/%u)", this->TAG,
				(unsigned int) this->i2cLink.keepaliveMisses, (unsigned int) I2C_LINK_KEEPALIVE_MISSES_TO_DOWN);
	}
	this->i2cLink.keepaliveMisses++;	//zeruje go KEEPALIVE_ACK (handleKeepaliveAck)
	this->sendSystemFrame(SYSTEM_I2C_KEEPALIVE);
}

/********************************************************************
 * @brief  Stan łącza z esp32
 *
 * Odczyt bitu I2C_LINK_UP_BIT z grupy zdarzeń i2cLink.linkEvents.
 * Używane przez bramki transportu (esp32_i2cComunicationDriver::
 * masterTransmitData, parseReceivedData) i nadzór łącza (supervise).
 *
 * @param  NONE
 *
 * @return [bool]
 * @retval [true] łącze UP
 * @retval [false] łącze DOWN
 *
 * @note   Bezpieczne z dowolnego tasku (grupa zdarzeń FreeRTOS).
 *******************************************************************/
bool esp32Link::isUp(void) {
	return (xEventGroupGetBits(this->i2cLink.linkEvents) & I2C_LINK_UP_BIT) != 0;
}

/********************************************************************
 * @brief  Przejście łącza z esp32 w DOWN
 *
 * Wołane przy:
 * - błędzie transportu (przez esp32_i2cComunicationDriver): NACK przy
 *   zapisie (masterTransmitData) lub odczycie, śmieciach zamiast ramki
 *   (masterReceiveData),
 * - braku KEEPALIVE_ACK (supervise),
 * - wykryciu restartu esp32 (handleKeepaliveAck).
 * Kasuje bit UP: bramki przepuszczają odtąd tylko ramki SYSTEM, a task
 * i2cLink wysyła SYNC co okres. Każe też transportowi skasować zaległe
 * impulsy INT (semafor zliczający, discardPendingInterruptRequests) -
 * to zwykle zakłócenia z restartu esp32, odczyt dla nich dałby tylko
 * śmieci. Log tylko przy zmianie UP -> DOWN (kolejne błędy w stanie
 * DOWN, np. NACK na SYNC, loguje miejsce wykrycia).
 * Opis mechanizmu: comunicationLink.h.
 *
 * @param  [reason] [const char*] przyczyna (do logu)
 *
 * @return NONE
 *
 * @note   Wołane z tasków TX, RX, parsera i i2cLink - operacje na grupie
 * 			zdarzeń i xQueueReset są bezpieczne między taskami. Nie
 * 			dotyczy pData (bramki i miejsca wykrycia zwalniają same).
 *******************************************************************/
void esp32Link::setDown(const char *reason) {
	if (this->isUp()) {
		//B2 (radio mogło wyłączyć się zaraz po utracie łącza): czas i flaga PRZED skasowaniem bitu UP. Inaczej task i2cLink mógł
		//zobaczyć DOWN ze starym czasem i uznać, że łącza nie ma od ponad 30 s.
		this->i2cLink.downSinceTick = xTaskGetTickCount();	//S4c: początek okresu DOWN
		this->i2cLink.powerOffRequested = false;			//S4c: nowy okres DOWN - akcja po I2C_LINK_DOWN_TO_POWER_OFF_MS jeszcze nie wykonana
		xEventGroupClearBits(this->i2cLink.linkEvents, I2C_LINK_UP_BIT);
		this->pESP32Driver->discardPendingInterruptRequests();	//zaległe impulsy INT z poprzedniej sesji - do odrzucenia
		pPrintf->feedPrintf("%s link DOWN (%s)", this->TAG, reason);
	}
}

/********************************************************************
 * @brief  Wysyła do esp32 ramkę SYSTEM z danymi łącza (SYNC / KEEPALIVE)
 *
 * Ramka trafia do kolejki TX transportu (wysyła ją task
 * i2cMasterTransmitToSlaveDataTask; jako ramka SYSTEM przechodzi przez
 * bramkę także przy łączu DOWN). linkData.senderBootId = boot ID STM32,
 * linkData.echoBootId = ostatni znany boot ID esp32 (0 = nieznany).
 * Esp32 odpowiada SYNC_ACK / KEEPALIVE_ACK. Log: SYNC i błędy;
 * KEEPALIVE (co 1 s) bez logu. Opis mechanizmu: comunicationLink.h.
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
BaseType_t esp32Link::sendSystemFrame(uint8_t systemSubcommand) {
	i2cFrame_system syncFrame = { };	//zerowanie - bajty wypełnienia też wchodzą do CRC
	syncFrame.i2cframeCommandHeader.commandGroup = I2C_COMMAND_GROUP_SYSTEM;
	syncFrame.i2cframeCommandHeader.dataSize = sizeof(i2cFrame_system);
	syncFrame.systemData.systemSubcommand = systemSubcommand;	//SYNC (łącze DOWN) albo KEEPALIVE (UP)
	syncFrame.systemData.systemUnion.linkData.senderBootId = this->i2cLink.ownBootId;
	syncFrame.systemData.systemUnion.linkData.echoBootId = this->i2cLink.peerBootId;
	syncFrame.i2cframeCommandHeader.crcSum = (uint8_t) calculate_checksum(&syncFrame, sizeof(i2cFrame_system));

	i2cFrame_transmitQueue dataToTransmitQueue;
	dataToTransmitQueue.pData = new (std::nothrow) char[sizeof(i2cFrame_system)];	//char[] - zasada alokacji pData (comunicationProtocol.h)
	if (dataToTransmitQueue.pData == nullptr) {	//C6 (brak RAM zatrzymywał radio): bez assert - ramka pominięta, następna za 1 s
		pPrintf->feedPrintf("%s SYSTEM 0x%02x - memory allocation error.", this->TAG, (unsigned int) systemSubcommand);
		return pdFALSE;
	}
	dataToTransmitQueue.slaveDevice7bitAddress = esp32_i2cComunicationDriver::esp32i2cSlaveAdress_7bit;
	dataToTransmitQueue.dataSize = sizeof(i2cFrame_system);
	memcpy(dataToTransmitQueue.pData, &syncFrame, sizeof(i2cFrame_system));
	BaseType_t frameQueued = this->pTransmitQueue->QueueSend(&dataToTransmitQueue);	//pełna kolejka - QueueSend zwalnia pData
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
 * 			(esp32_i2cComunicationDriver::parseReceivedData)
 *
 * @return NONE
 *
 * @note   Zła długość (I2C_ERR_LENGTH_GROUP_MISMATCH) / nieznana
 * 			podkomenda (I2C_ERR_UNKNOWN_SUBCOMMAND) - i2cMaster::
 * 			i2cErrorHandler (log, licznik), akcja DROP_FRAME - odrzucenie.
 * 			pData zwalnia task parsera (i2cMasterParseReceivedData) po powrocie.
 *******************************************************************/
void esp32Link::SystemFrameParser(i2cFrame_transmitQueue receivedFrame) {
	if (receivedFrame.dataSize != sizeof(i2cFrame_system)) {
		pPrintf->feedPrintf("%s SYSTEM frame wrong length: %u (expected %u)", this->TAG,
				(unsigned int) receivedFrame.dataSize, (unsigned int) sizeof(i2cFrame_system));
		pi2cMaster->i2cErrorHandler(I2C_SLAVE_ADDRESS_ESP32, I2C_ERR_LENGTH_GROUP_MISMATCH, (I2C_COMMAND_GROUP_SYSTEM << 8) | receivedFrame.dataSize);	//akcja DROP_FRAME
		return;
	}
	i2cFrame_system *systemFrame = (i2cFrame_system*) receivedFrame.pData;
	switch (systemFrame->systemData.systemSubcommand) {
	case SYSTEM_I2C_SYNC_ACK:	//esp32 odpowiada na SYNC
		this->handleSyncAck(systemFrame);
		break;
	case SYSTEM_I2C_KEEPALIVE_ACK:	//esp32 odpowiada na KEEPALIVE
		this->handleKeepaliveAck(systemFrame);
		break;
	default:
		pPrintf->feedPrintf("%s unexpected SYSTEM subcommand: 0x%02x", this->TAG,
				(unsigned int) systemFrame->systemData.systemSubcommand);
		pi2cMaster->i2cErrorHandler(I2C_SLAVE_ADDRESS_ESP32, I2C_ERR_UNKNOWN_SUBCOMMAND, (I2C_COMMAND_GROUP_SYSTEM << 8) | systemFrame->systemData.systemSubcommand);	//akcja DROP_FRAME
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
 * ESP32_LINK_RESTORED_VIRTUAL_KEYBOARD -> ReturnInit). Opis mechanizmu:
 * comunicationLink.h, pkt 5 i 7.
 *
 * @param  [systemFrame] [i2cFrame_system*] ramka SYNC_ACK (długość
 * 			sprawdzona w SystemFrameParser)
 *
 * @return NONE
 *
 * @note   Wywoływać z tasku parsera; i2cLink.peerBootId czyta task i2cLink.
 *******************************************************************/
void esp32Link::handleSyncAck(i2cFrame_system *systemFrame) {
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
	if (this->isUp() == false) {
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
 *   transportu) -> setDown("esp32 restarted"); task i2cLink wyśle
 *   SYNC, po SYNC_ACK łącze UP i ReturnInit bieżącego urządzenia.
 * - w przeciwnym razie zeruje licznik braków keep-alive (bez logu -
 *   ACK przychodzi co 1 s).
 * Opis mechanizmu: comunicationLink.h, pkt 5.
 *
 * @param  [systemFrame] [i2cFrame_system*] ramka KEEPALIVE_ACK (długość
 * 			sprawdzona w SystemFrameParser)
 *
 * @return NONE
 *
 * @note   Kontekst: task parsera; pData zwalnia task parsera po powrocie.
 *******************************************************************/
void esp32Link::handleKeepaliveAck(i2cFrame_system *systemFrame) {
	if (systemFrame->systemData.systemUnion.linkData.echoBootId != this->i2cLink.ownBootId) {
		return;	//odpowiedź z poprzedniej sesji STM32 - pomijana
	}
	if (systemFrame->systemData.systemUnion.linkData.senderBootId != this->i2cLink.peerBootId) {
		pPrintf->feedPrintf("%s esp32 restarted (bootId 0x%04x -> 0x%04x).", this->TAG,
				(unsigned int) this->i2cLink.peerBootId, (unsigned int) systemFrame->systemData.systemUnion.linkData.senderBootId);
		this->setDown("esp32 restarted");
		return;
	}
	this->i2cLink.keepaliveMisses = 0;
}

/********************************************************************
 * @brief  S4c: akcja ostateczna przy zbyt długim braku łącza z esp32
 *
 * Wołana przez supervise() (task i2cLink, co I2C_LINK_SYNC_PERIOD_MS)
 * w stanie DOWN. Gdy łącze jest DOWN nieprzerwanie dłużej niż
 * I2C_LINK_DOWN_TO_POWER_OFF_MS (od startu radia albo od przejścia
 * UP -> DOWN) - raz na okres DOWN (powerOffRequested):
 * - wersja Debug (zdefiniowane DEBUG - konfiguracja Debug CubeIDE):
 *   tylko log - wgrywanie / debugowanie / zatrzymanie esp32 nie
 *   wyłącza radia,
 * - inne konfiguracje (Release): log + zlecenie power off - klawisz
 *   wirtualny ESP32_LINK_LOST_POWER_OFF_VIRTUAL_KEYBOARD do kolejki menu
 *   (parserFunction::esp32LinkLostToRadioMenu); task menu wykona
 *   radioPowerOff() (stan menu zmienia tylko task menu). Zapis NVS
 *   pominięty (łącze DOWN), ramki DestroyInit odpadną na bramce.
 * Czas 30 s: esp32 po restarcie / programowaniu zdąży się zbootować
 * i odpowiedzieć na SYNC - wtedy łącze UP i licznik od nowa.
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Kontekst: task i2cLink. Opis mechanizmu: comunicationLink.h.
 *******************************************************************/
void esp32Link::checkDownTooLong(void) {
	if (this->i2cLink.powerOffRequested) {
		return;	//akcja w tym okresie DOWN już wykonana
	}
	if ((xTaskGetTickCount() - this->i2cLink.downSinceTick) < pdMS_TO_TICKS(I2C_LINK_DOWN_TO_POWER_OFF_MS)) {
		return;
	}
	//bez resetu ESP32 (decyzja 2026-12-07 - synchronizacja wystarcza)
#ifdef DEBUG
	this->i2cLink.powerOffRequested = true;
	pPrintf->feedPrintf("%s ESP32 link DOWN for %u s - power off SKIPPED (Debug build)", this->TAG,
			(unsigned int) (I2C_LINK_DOWN_TO_POWER_OFF_MS / 1000));
#else
	pPrintf->feedPrintf("%s ESP32 link DOWN for %u s - power off", this->TAG,
			(unsigned int) (I2C_LINK_DOWN_TO_POWER_OFF_MS / 1000));
	radioPowerOffDeadlineStart();	//C2: gdyby menu stało, zasilanie i tak zostanie wyłączone
	//C7 (wyłączenie po 30 s bez łącza ginęło): flaga dopiero, gdy klawisz trafił do menu. Pełna kolejka - ponowienie za 1 s.
	this->i2cLink.powerOffRequested = (parserFunction::esp32LinkLostToRadioMenu() == pdTRUE);
#endif
}

/********************************************************************
 * @brief  S4b3b: ramka od esp32 z poprawnym CRC - koniec serii błędów
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Kontekst: task parsera (esp32_i2cComunicationDriver::
 * 			isCrcSumCorreect, parseReceivedData).
 *******************************************************************/
void esp32Link::reportRxCrcOk(void) {
	this->i2cLink.rxCrcErrorsInRow = 0;
}

/********************************************************************
 * @brief  S4b3b: ramka od esp32 z błędnym CRC
 *
 * Każdy błąd - log z licznikiem (wymóg użytkownika: oprócz liczenia
 * zawsze log na UART). I2C_LINK_CRC_ERRORS_TO_DOWN błędów z rzędu -
 * dane od esp32 są niewiarygodne (zakłócenia, rozjechana szyna,
 * programowanie esp32) -> setDown("CRC errors from ESP32"): bramki
 * tylko SYSTEM, SYNC co 1 s; poprawny SYNC_ACK -> UP + ReturnInit.
 * Błędy trwają -> DOWN zostaje -> power off po I2C_LINK_DOWN_TO_POWER_OFF_MS
 * (Release, checkDownTooLong). Opis: comunicationLink.h.
 *
 * @param  NONE
 *
 * @return NONE
 *
 * @note   Kontekst: task parsera. Ramkę (pData) zwalnia task parsera
 * 			(i2cMasterParseReceivedData), jak każdą.
 *******************************************************************/
void esp32Link::reportRxCrcError(void) {
	if (this->i2cLink.rxCrcErrorsInRow < UINT8_MAX) {
		this->i2cLink.rxCrcErrorsInRow++;
	}
	pPrintf->feedPrintf("%s ERROR CRC error from ESP32 (%u in a row)", this->TAG,
			(unsigned int) this->i2cLink.rxCrcErrorsInRow);
	if (this->i2cLink.rxCrcErrorsInRow >= I2C_LINK_CRC_ERRORS_TO_DOWN) {
		this->setDown("CRC errors from ESP32");	//log tylko przy zmianie UP -> DOWN
	}
}
