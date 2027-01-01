/*---------------------------------------------------------------
 * i2c_link_stm32.cpp
 *
 * Łącze STM32 <-> ESP32 po stronie ESP32 (SYNC_ACK, KEEPALIVE_ACK,
 * DOWN/UP). Opis mechanizmu: common/comunicationProtocol/comunicationLink.h.
 * Kod przeniesiony bez zmiany działania z i2cEngin_slave oraz
 * SystemFrameParser z tasksFunctions.cpp (krok R2, 2026-12-06).
 *---------------------------------------------------------------*/
#include "i2c_link_stm32.h"
#include "i2c_engine_slave.h"	// transport: i2cSendDataToTransisionQueue()
#include "bt_audio/bt_audio.h"	// bt_audio_sink::i2sHighImpedanceEnabled() - high-Z pinów I2S przy DOWN (setDown)
#include "tasksFunctions/tasksFunctionsBtAudio.h"	// pBtAudio - zlecenie BT Off przy DOWN (setDown)
#include "Leds/Leds_backlight.h"	// LEDS_BACKLIGHT - kolejka taska diod (karuzela DOWN, downLedsTask)

extern LEDS_BACKLIGHT *pLedDisplay;			// tasksFunctionsLeds.cpp - obiekt diod (tworzony PO stm32Link - używany dopiero w DOWN po UP)
extern TaskHandle_t handlerTask_ledDisplay;	// app_main.cpp - task diod (humanMahineDisplayLeds); tylko sprawdzenie, czy już utworzony (karuzela DOWN)
#include "assert.h"
#include <stdio.h>
#include <string.h>
#include <new>	// std::nothrow
#include "esp_random.h"	// esp_random() - boot ID ESP32
#include "common/comunication_calculate_checksum/comunication_calculate_checksum.h"	// calculate_checksum() - CRC ramek SYSTEM (sendSystemFrame)
#include "common/myPrintfTask/myPrintfTask.h"	// logi przez task printujący (pPrintf->feedPrintf) - klasa wspólna z STM32

/*---------------------------------------------------------------
 * Konstruktor łącza ze STM32. Losuje boot ID ESP32 i tworzy grupę
 * zdarzeń stanu łącza. Łącze startuje jako DOWN - UP po pierwszym
 * SYNC od STM32 (handleSync).
 * Tworzyć zaraz po obiekcie transportu i podłączyć go
 * (i2cEngin_slave::attachLink) PRZED startem tasków I2C
 * (taskFunctionsStaticHandlersInit).
 * Parameters:
 * i2cEngin_slave *pointer_to_i2cSlave - transport I2C ze STM32
 *		(wysyłka SYNC_ACK / KEEPALIVE_ACK)
 * Returns:
 * NONE
 *---------------------------------------------------------------*/
stm32Link::stm32Link(i2cEngin_slave *pointer_to_i2cSlave)
{
	this->pI2cSlave = pointer_to_i2cSlave;
	configASSERT(this->pI2cSlave);
	this->i2cLink.ownBootId = (uint16_t)esp_random();	// boot ID ESP32 - losowany przy każdym starcie (zmiana = ESP32 się zrestartował)
	if (this->i2cLink.ownBootId == 0) { this->i2cLink.ownBootId = 1; }	// 0 zarezerwowane jako "nieznany"
	pPrintf->feedPrintf("%s link boot ID: 0x%04x", this->TAG, (unsigned int)this->i2cLink.ownBootId);
	this->i2cLink.linkEvents = xEventGroupCreate();	// łącze startuje jako DOWN (bity skasowane) - UP po pierwszym SYNC od STM32
	configASSERT(this->i2cLink.linkEvents);
	BaseType_t taskCreated = xTaskCreate(stm32Link::downLedsTask, "linkDownLeds", 4096, this, tskIDLE_PRIORITY + 1, nullptr);	// karuzela DOWN na diodach (S4b2) + kontrola keep-alive -> setDown (printf + high-Z I2S ~1,4 KB stosu - pomiar 2026-12-09: przy 2048 B zostawało 52 B); operacja poza makrem asercji
	configASSERT(taskCreated == pdPASS);
}

/*---------------------------------------------------------------
 * Parser ramek I2C_COMMAND_GROUP_SYSTEM od STM32 (nadzór łącza
 * i kolejne komendy systemowe, np. power off). Wywoływany przez
 * i2cReceivedDataParser (tasksFunctions.cpp) po sprawdzeniu CRC.
 * Wszystkie ramki SYSTEM mają tę samą długość (unia systemUnion,
 * comunicationStructures.h) - długość sprawdzana raz, przed switch
 * po podkomendzie; każda podkomenda ma własną metodę obsługi.
 * Kolejne komendy systemowe - kolejne case.
 * Zła długość (I2C_ERR_LENGTH_GROUP_MISMATCH) / nieznana podkomenda
 * (I2C_ERR_UNKNOWN_SUBCOMMAND) - i2cEngin_slave::i2cErrorHandler
 * (log, licznik), akcja DROP_FRAME - odrzucenie.
 * Format ramek: comunicationProtocol.h (SYSTEM_I2C_*).
 * Parameters:
 * i2cFrame_transmitQueue *systemFrameData - odebrana ramka; pData
 *		zwalnia i2cReceivedDataParser po powrocie
 * Returns:
 * NONE
 *---------------------------------------------------------------*/
void stm32Link::SystemFrameParser(i2cFrame_transmitQueue *systemFrameData)
{
	if (systemFrameData->dataSize != sizeof(i2cFrame_system))
	{
		pPrintf->feedPrintf("I2C SYSTEM parser: wrong frame length: %u (expected %u)", (unsigned int)systemFrameData->dataSize, (unsigned int)sizeof(i2cFrame_system));
		this->pI2cSlave->i2cErrorHandler(I2C_ERR_LENGTH_GROUP_MISMATCH, (I2C_COMMAND_GROUP_SYSTEM << 8) | systemFrameData->dataSize);	// akcja DROP_FRAME
		return;
	}
	i2cFrame_system *systemFrame = (i2cFrame_system *)systemFrameData->pData;
	switch (systemFrame->systemData.systemSubcommand)
	{
	case SYSTEM_I2C_SYNC:		// STM32 synchronizuje łącze
		this->handleSync(systemFrame);
		break;
	case SYSTEM_I2C_KEEPALIVE:	// STM32 sprawdza łącze (co 1 s) - odpowiedź KEEPALIVE_ACK z boot ID ESP32
		this->handleKeepalive(systemFrame);
		break;
	default:
		pPrintf->feedPrintf("I2C SYSTEM parser: unexpected subcommand: 0x%02x", (unsigned int)systemFrame->systemData.systemSubcommand);
		this->pI2cSlave->i2cErrorHandler(I2C_ERR_UNKNOWN_SUBCOMMAND, (I2C_COMMAND_GROUP_SYSTEM << 8) | systemFrame->systemData.systemSubcommand);	// akcja DROP_FRAME
		break;
	}
}

/*---------------------------------------------------------------
 * Obsługa SYSTEM_I2C_SYNC od STM32 (synchronizacja łącza).
 * Wywoływana przez SystemFrameParser w tasku parsera - długość ramki
 * już sprawdzona. Kroki:
 *  1. log boot ID STM32,
 *  2. zmiana boot ID STM32 (przy znanym poprzednim) = STM32 się
 *     zrestartował - setDown (log, high-Z I2S, zlecenie BT Off): przy
 *     restarcie szybszym niż timeout KEEPALIVE łącze było jeszcze UP,
 *     a STM32 po starcie gra swoje źródło; dalej jak przy DOWN (pkt 4),
 *  3. zapamiętanie boot ID STM32,
 *  4. przy łączu DOWN: podsumowanie odrzuconych ramek, zerowanie
 *     liczników, syncAckPending (S4b3a) - przejście w UP dopiero, gdy
 *     STM32 ODCZYTA SYNC_ACK (reportTxSuccess; budzi taski czekające w
 *     waitForUp) - łącze działa w obie strony,
 *  5. odpowiedź SYNC_ACK (echoBootId = boot ID z SYNC).
 * Opis mechanizmu: comunicationLink.h, pkt 5.
 * Parameters:
 * i2cFrame_system *systemFrame - ramka SYNC; pData zwalnia parser
 *		(i2cReceivedDataParser) po powrocie
 * Returns:
 * NONE
 *---------------------------------------------------------------*/
void stm32Link::handleSync(i2cFrame_system *systemFrame)
{
	uint16_t senderBootId = systemFrame->systemData.systemUnion.linkData.senderBootId;
	pPrintf->feedPrintf("%s SYNC received, STM32 bootId: 0x%04x (own: 0x%04x)", this->TAG, (unsigned int)senderBootId, (unsigned int)this->i2cLink.ownBootId);
	if ((this->i2cLink.peerBootId != 0) && (this->i2cLink.peerBootId != senderBootId))
	{
		this->setDown("STM32 restarted (bootId changed)");	// restart STM32 przy łączu UP (szybszy niż timeout KEEPALIVE): log, high-Z I2S i zlecenie BT Off jak przy utracie łącza - STM32 po starcie gra swoje źródło; łącze wraca do UP poniżej (syncAckPending)
	}
	this->i2cLink.peerBootId = senderBootId;
	if (this->isUp() == false)
	{
		this->printDroppedSummary();	// reszta ramek odrzuconych w stanie DOWN
		this->i2cLink.txErrorsInRow = 0;	// nowa sesja łącza - błędy wysyłki z poprzedniej nie liczą się do przejścia w DOWN
		this->i2cLink.droppedLastGroup = 0;	// porządek - podsumowanie odrzuconych ramek wypisane wyżej
		this->i2cLink.syncAckPending = true;	// UP dopiero, gdy STM32 ODCZYTA SYNC_ACK (reportTxSuccess) - łącze działa w obie strony; inaczej przy "STM32 nie czyta" łącze skakałoby DOWN/UP co SYNC
	}
	this->keepaliveTimerRestart();	// STM32 żyje - odliczanie I2C_LINK_KEEPALIVE_TIMEOUT_MS od nowa
	this->sendSystemFrame(SYSTEM_I2C_SYNC_ACK, senderBootId);
}

/*---------------------------------------------------------------
 * Obsługa SYSTEM_I2C_KEEPALIVE od STM32 (STM32 wysyła go co
 * I2C_LINK_SYNC_PERIOD_MS = 1 s, gdy łącze jest UP).
 * Odpowiada KEEPALIVE_ACK: senderBootId = boot ID ESP32, echoBootId =
 * boot ID STM32 z ramki. Po restarcie ESP32 STM32 zobaczy w odpowiedzi
 * nowy boot ID, przełączy łącze w DOWN i zsynchronizuje je od nowa
 * (SYNC -> SYNC_ACK -> ReturnInit bieżącego urządzenia na STM32).
 * Bez logu - KEEPALIVE przychodzi co sekundę (log tylko, gdy odpowiedź
 * zginie: timeout wysyłki w i2cSlaveTransmit).
 * Odliczanie keep-alive od nowa (keepaliveTimerRestart): brak SYNC /
 * KEEPALIVE przez I2C_LINK_KEEPALIVE_TIMEOUT_MS -> łącze DOWN.
 * Łącze DOWN po utracie (boot ID STM32 znany): BEZ odpowiedzi - STM32
 * (np. wznowiony po zatrzymaniu) uważa łącze za UP i nie wysłałby
 * SYNC; bez KEEPALIVE_ACK po I2C_LINK_KEEPALIVE_MISSES_TO_DOWN brakach
 * przejdzie w DOWN i wyśle SYNC -> UP po obu stronach + ReturnInit na
 * STM32 (odtworzenie diod / BT po DOWN ESP32). Ok. 6 s.
 * Łącze DOWN po starcie ESP32 (boot ID STM32 jeszcze nieznany):
 * odpowiedź jak przy UP - STM32 zobaczy nowy boot ID ESP32 w
 * KEEPALIVE_ACK i zsynchronizuje łącze od razu (~1 s).
 * Opis mechanizmu: comunicationLink.h, pkt 5 i 8.
 * Parameters:
 * i2cFrame_system *systemFrame - ramka KEEPALIVE (długość sprawdzona
 *		w SystemFrameParser); pData zwalnia parser po powrocie
 * Returns:
 * NONE
 * pData odpowiedzi: alokuje sendSystemFrame(), zwalnia
 * i2cSlaveTransmit po wysłaniu (przy pełnej kolejce - QueueSend).
 *---------------------------------------------------------------*/
void stm32Link::handleKeepalive(i2cFrame_system *systemFrame)
{
	if ((this->isUp() == false) && (this->i2cLink.peerBootId != 0))	// DOWN po utracie łącza: bez KEEPALIVE_ACK - STM32 po brakach przejdzie w DOWN i wyśle SYNC (UP + ReturnInit); start ESP32 (peerBootId 0) - odpowiedź, STM32 wykryje restart po boot ID
	{
		pPrintf->feedPrintf("%s KEEPALIVE in link DOWN - no ACK, waiting for SYNC", this->TAG);
		return;
	}
	this->keepaliveTimerRestart();	// STM32 żyje - odliczanie I2C_LINK_KEEPALIVE_TIMEOUT_MS od nowa
	this->sendSystemFrame(SYSTEM_I2C_KEEPALIVE_ACK, systemFrame->systemData.systemUnion.linkData.senderBootId);
}

/*---------------------------------------------------------------
 * Czy ramka to SYSTEM KEEPALIVE / KEEPALIVE_ACK. Keep-alive idzie
 * co 1 s w obie strony - takie ramki są pomijane w logach DIAG
 * transportu (i2cSlaveReceive, i2cSlaveTransmit); timeout / błąd
 * wysyłki KEEPALIVE_ACK jest logowany zawsze ("keep-alive zginął").
 * Funkcja statyczna, bez stanu - wołana z tasków odbioru i wysyłki.
 * Parameters:
 * const void *frame - początek ramki (nagłówek i2cFrame_commonHeader)
 * size_t frameSize - długość ramki z nagłówka (dataSize); ramki SYSTEM
 *		mają zawsze sizeof(i2cFrame_system), inna długość -> false
 * Returns:
 * bool - true: ramka keep-alive (KEEPALIVE albo KEEPALIVE_ACK)
 *---------------------------------------------------------------*/
bool stm32Link::isKeepaliveFrame(const void *frame, size_t frameSize)
{
	if ((frame == nullptr) || (frameSize != sizeof(i2cFrame_system)))
	{
		return false;
	}
	const i2cFrame_system *systemFrame = (const i2cFrame_system *)frame;
	return (systemFrame->i2cframeCommandHeader.commandGroup == I2C_COMMAND_GROUP_SYSTEM) &&
		   ((systemFrame->systemData.systemSubcommand == SYSTEM_I2C_KEEPALIVE) || (systemFrame->systemData.systemSubcommand == SYSTEM_I2C_KEEPALIVE_ACK));
}

/*---------------------------------------------------------------
 * Stan łącza ze STM32 (bit I2C_LINK_UP_BIT w i2cLink.linkEvents).
 * Łącze UP od pierwszego SYNC od STM32 (handleSync); w S4b DOWN
 * po braku KEEPALIVE. Używane przez bramkę transportu w
 * i2cEngin_slave::i2cSendDataToTransisionQueue().
 * Parameters:
 * NONE
 * Returns:
 * bool - true: łącze UP, false: DOWN
 *---------------------------------------------------------------*/
bool stm32Link::isUp(void)
{
	return (xEventGroupGetBits(this->i2cLink.linkEvents) & I2C_LINK_UP_BIT) != 0;
}

/*---------------------------------------------------------------
 * Usypia wywołujący task, aż łącze ze STM32 będzie UP (bez
 * odpytywania - xEventGroupWaitBits, bit nie jest kasowany przy
 * wyjściu). Dla tasków, które mają ruszyć dopiero przy działającym
 * łączu, np. start BT w app_main: pierwsze ramki BT powstają, gdy
 * STM32 na pewno czyta (koniec panicu startu z BT).
 * Parameters:
 * NONE
 * Returns:
 * NONE
 *---------------------------------------------------------------*/
void stm32Link::waitForUp(void)
{
	if (this->isUp() == false)
	{
		pPrintf->feedPrintf("%s waiting for link UP (SYNC from STM32)", this->TAG);
	}
	xEventGroupWaitBits(this->i2cLink.linkEvents, I2C_LINK_UP_BIT, pdFALSE, pdTRUE, portMAX_DELAY);
}

/*---------------------------------------------------------------
 * Bramka transportu (i2cSendDataToTransisionQueue) odrzuciła ramkę,
 * bo łącze jest DOWN. Zlicza ramki i najwyżej co
 * I2C_LINK_DROPPED_LOG_PERIOD_MS wypisuje podsumowanie
 * (printDroppedSummary) - bez logu dla każdej ramki.
 * Wołane z kilku tasków (klawiatura, BT) - liczniki tylko do logu,
 * wyścig bez znaczenia.
 * Parameters:
 * uint8_t frameGroup - commandGroup odrzuconej ramki
 * Returns:
 * NONE
 * pData odrzuconej ramki zwalnia bramka transportu (nie ta metoda).
 *---------------------------------------------------------------*/
void stm32Link::reportDroppedFrame(uint8_t frameGroup)
{
	this->i2cLink.droppedFrames++;
	this->i2cLink.droppedLastGroup = frameGroup;
	if ((xTaskGetTickCount() - this->i2cLink.droppedLogTick) >= pdMS_TO_TICKS(I2C_LINK_DROPPED_LOG_PERIOD_MS))
	{
		this->printDroppedSummary();
	}
}

/*---------------------------------------------------------------
 * Wypisuje na UART podsumowanie ramek odrzuconych przez bramkę
 * łącza (łącze DOWN) i zeruje licznik. Wołana z reportDroppedFrame
 * najwyżej co I2C_LINK_DROPPED_LOG_PERIOD_MS oraz przy przejściu
 * łącza w UP (reszta ramek odrzuconych w ostatnim okresie).
 * Parameters:
 * NONE
 * Returns:
 * NONE
 *---------------------------------------------------------------*/
void stm32Link::printDroppedSummary(void)
{
	if (this->i2cLink.droppedFrames != 0)
	{
		pPrintf->feedPrintf("%s link DOWN - %u frame(s) dropped (last group 0x%02x)", this->TAG, (unsigned int)this->i2cLink.droppedFrames, (unsigned int)this->i2cLink.droppedLastGroup);
		this->i2cLink.droppedFrames = 0;
	}
	this->i2cLink.droppedLogTick = xTaskGetTickCount();
}

/*---------------------------------------------------------------
 * Udana wysyłka ramki do STM32 (i2cSlaveTransmit,
 * packageDataTransmited - STM32 ODCZYTAŁ ramkę): koniec serii błędów
 * wysyłki. Jeśli to SYNC_ACK, a łącze czeka na jego odczyt
 * (syncAckPending, ustawiane w handleSync przy DOWN) - przejście w UP:
 * łącze działa w obie strony (budzi taski czekające w waitForUp, np.
 * start BT; zatrzymuje karuzelę DOWN).
 * Parameters:
 * const void *frame - wysłana ramka (pData; zwalnia wywołujący PO
 *		powrocie)
 * size_t frameSize - jej długość
 * Returns:
 * NONE
 *---------------------------------------------------------------*/
void stm32Link::reportTxSuccess(const void *frame, size_t frameSize)
{
	this->i2cLink.txErrorsInRow = 0;
	if (this->i2cLink.syncAckPending && (frame != nullptr) && (frameSize == sizeof(i2cFrame_system)))
	{
		const i2cFrame_system *systemFrame = (const i2cFrame_system *)frame;
		if ((systemFrame->i2cframeCommandHeader.commandGroup == I2C_COMMAND_GROUP_SYSTEM) &&
			(systemFrame->systemData.systemSubcommand == SYSTEM_I2C_SYNC_ACK))
		{
			this->i2cLink.syncAckPending = false;
			xEventGroupSetBits(this->i2cLink.linkEvents, I2C_LINK_UP_BIT);
			pPrintf->feedPrintf("%s link UP (SYNC_ACK read by STM32)", this->TAG);
		}
	}
}

/*---------------------------------------------------------------
 * Timeout / błąd wysyłki ramki do STM32 (i2cSlaveTransmit:
 * timeoutInTransmition / errorInTransmition - STM32 zatrzymany,
 * restartuje się, nie złapał impulsu INT, nie czyta). Zwiększa licznik
 * błędów z rzędu (log robi transport). Po I2C_LINK_TX_ERRORS_TO_DOWN
 * błędach przy łączu UP - DOWN: działa tylko kierunek STM32 -> ESP32
 * (KEEPALIVE dochodzi, więc kontrola keep-alive tego nie wykryje).
 * Powrót: SYNC -> SYNC_ACK ODCZYTANY przez STM32 -> UP. Bez powrotu:
 * STM32 power off po 30 s DOWN (Release), ESP32 karuzela + power off
 * na długie POWER.
 * Parameters:
 * NONE
 * Returns:
 * uint8_t - liczba błędów wysyłki z rzędu (po zwiększeniu)
 *---------------------------------------------------------------*/
uint8_t stm32Link::reportTxError(void)
{
	if (this->i2cLink.txErrorsInRow < UINT8_MAX)
	{
		this->i2cLink.txErrorsInRow++;
	}
	if (this->i2cLink.txErrorsInRow >= I2C_LINK_TX_ERRORS_TO_DOWN)
	{
		this->setDown("STM32 not reading ESP32 frames");	// log tylko przy zmianie UP -> DOWN
	}
	return this->i2cLink.txErrorsInRow;
}

/*---------------------------------------------------------------
 * Wysyła do STM32 ramkę I2C_COMMAND_GROUP_SYSTEM z danymi łącza
 * (systemUnion.linkData) przez kolejkę TX transportu
 * (i2cSendDataToTransisionQueue). senderBootId = boot ID ESP32.
 * Używana dla SYNC_ACK i KEEPALIVE_ACK.
 * Parameters:
 * uint8_t systemSubcommand - SYSTEM_I2C_* (comunicationProtocol.h)
 * uint16_t echoBootId - senderBootId z ramki, na którą to odpowiedź
 * Returns:
 * BaseType_t - pdTRUE: ramka w kolejce TX; pdFALSE: brak pamięci,
 *		pełna kolejka albo ramka odrzucona
 * pData: alokowane tutaj (char[]), zwalnia i2cSlaveTransmit po
 * wysłaniu; przy pełnej kolejce / odrzuceniu zwalnia
 * i2cSendDataToTransisionQueue (brak wycieku).
 *---------------------------------------------------------------*/
BaseType_t stm32Link::sendSystemFrame(uint8_t systemSubcommand, uint16_t echoBootId)
{
	i2cFrame_system systemFrame = {};	// zerowanie - bajty wypełnienia też wchodzą do CRC
	systemFrame.i2cframeCommandHeader.commandGroup = I2C_COMMAND_GROUP_SYSTEM;
	systemFrame.i2cframeCommandHeader.dataSize = sizeof(i2cFrame_system);
	systemFrame.systemData.systemSubcommand = systemSubcommand;
	systemFrame.systemData.systemUnion.linkData.senderBootId = this->i2cLink.ownBootId;
	systemFrame.systemData.systemUnion.linkData.echoBootId = echoBootId;
	systemFrame.i2cframeCommandHeader.crcSum = calculate_checksum(&systemFrame, sizeof(i2cFrame_system));

	i2cFrame_transmitQueue dataToTransmitQueue;
	dataToTransmitQueue.pData = new (std::nothrow) char[sizeof(i2cFrame_system)];	// char[] - zasada alokacji pData (comunicationProtocol.h)
	assert(dataToTransmitQueue.pData);
	if (dataToTransmitQueue.pData == nullptr)
	{
		return pdFALSE;
	}
	memcpy(dataToTransmitQueue.pData, &systemFrame, sizeof(i2cFrame_system));
	dataToTransmitQueue.dataSize = sizeof(i2cFrame_system);
	BaseType_t frameQueued = this->pI2cSlave->i2cSendDataToTransisionQueue(&dataToTransmitQueue);
	if ((systemSubcommand != SYSTEM_I2C_KEEPALIVE_ACK) || (frameQueued != pdTRUE))	// KEEPALIVE_ACK co 1 s - bez logu (tylko błąd)
	{
		pPrintf->feedPrintf("%s SYSTEM 0x%02x %s, echo: 0x%04x", this->TAG, (unsigned int)systemSubcommand, (frameQueued == pdTRUE) ? "queued" : "NOT queued", (unsigned int)echoBootId);
	}
	return frameQueued;
}

/*---------------------------------------------------------------
 * Zapamiętuje tick ostatniego SYNC / KEEPALIVE od STM32 (task
 * parsera): STM32 żyje, odliczanie I2C_LINK_KEEPALIVE_TIMEOUT_MS od
 * nowa - sprawdza downLedsTask co krok karuzeli (bez timera FreeRTOS:
 * setDown w callbacku timera przepełniał stos Tmr Svc - test
 * 2026-12-09). Przed pierwszym SYNC łącze i tak jest DOWN.
 * Parameters:
 * NONE
 * Returns:
 * NONE
 *---------------------------------------------------------------*/
void stm32Link::keepaliveTimerRestart(void)
{
	this->i2cLink.lastKeepaliveTick = xTaskGetTickCount();	// STM32 żyje - downLedsTask liczy 5 s od tej chwili
}

/*---------------------------------------------------------------
 * Przejście łącza w DOWN (kasuje bit I2C_LINK_UP_BIT). Log tylko
 * przy zmianie UP -> DOWN. Bezpieczne z dowolnego tasku (grupa
 * zdarzeń).
 * Od razu high-Z pinów I2S (S4b1a): ochrona wspólnej szyny I2S -> DAC
 * - STM32 mógł się podnieść / działać dalej i przełączyć na INNE
 * źródło nadające po I2S (opis klasy bt_audio_sink - HIGH-Z). Statyczna
 * metoda bt_audio_sink - gpio_config, bezpieczne z dowolnego tasku;
 * ramka stanu pinów do STM32 odpada na bramce (łącze już DOWN).
 * Zaraz po high-Z zlecenie BT Off do taska BT (QueueSendDeviceOffRequest
 * - Off wykonuje task BT, nie ten task): samo high-Z nie wystarcza -
 * przy włączonym BT biblioteka przejmuje piny I2S przy ponownym
 * połączeniu telefonu (test 2026-12-15).
 * BT włącza ponownie TYLKO STM32 (BT On w ReturnInit - wątek BT,
 * krok B2).
 * Parameters:
 * const char *reason - przyczyna (do logu)
 * Returns:
 * NONE
 *---------------------------------------------------------------*/
void stm32Link::setDown(const char *reason)
{
	if (this->isUp())
	{
		xEventGroupClearBits(this->i2cLink.linkEvents, I2C_LINK_UP_BIT);
		pPrintf->feedPrintf("%s link DOWN (%s)", this->TAG, reason);
		bt_audio_sink::i2sHighImpedanceEnabled(I2S_PIN_BCK, I2S_PIN_WS, I2S_PIN_DATA);	// ochrona wspólnej szyny I2S -> DAC: STM32 mógł przełączyć się na inne źródło I2S (KONTEKST_BLUETOOTH.md, 1.0)
		if (pBtAudio != nullptr)	// obiekt BT powstaje po obiekcie łącza (taskFunctionsStaticHandlersInit)
		{
			pBtAudio->QueueSendDeviceOffRequest();	// BT Off (A2DP end) w tasku BT - błąd zlecenia: log w metodzie, high-Z zostaje
		}
	}
}

/*---------------------------------------------------------------
 * Kolory diody error w karuzeli DOWN (downLedsTask): R -> G -> B ->
 * biały -> R ... Jasność jak domyślny kolor błędu w tasku diod (128).
 *---------------------------------------------------------------*/
static const ws2812Color downCarouselColors[] = {
	{128, 0, 0}, {0, 128, 0}, {0, 0, 128}, {128, 128, 128}
};

/*---------------------------------------------------------------
 * Task sygnalizacji utraty łącza na diodach - karuzela DOWN (S4b2).
 * Co I2C_LINK_DOWN_CAROUSEL_STEP_MS: jeśli łącze DOWN PO wcześniejszym
 * UP (utrata łącza) - ramka LED do kolejki taska diod (jak parser przy
 * I2C_COMMAND_GROUP_LEDS): source i equaliser ZGASZONE (diody audio /
 * peryferiów gasną przy pierwszej ramce i takie zostają - jedna ramka
 * zawsze ustawia wszystkie 3 diody), error = kolejny kolor karuzeli
 * (primary == secondary - bez mrugania).
 * Przy UP nic - diody audio / peryferiów zapala ReturnInit ze STM32
 * (STM32 wysyła ramki LED dopiero po SYNC_ACK, więc ostatnia ramka
 * karuzeli trafia do kolejki diod PRZED nimi).
 * Przy starcie ESP32 (DOWN przed pierwszym SYNC) karuzela działa od
 * utworzenia obiektu diod do pierwszego SYNC - zamiast stałej czerwonej
 * diody error z taska diod; widać, że ESP32 czeka na STM32.
 * Sprawdza też keep-alive: brak SYNC / KEEPALIVE od STM32 przez
 * I2C_LINK_KEEPALIVE_TIMEOUT_MS (STM32 zawieszony, zatrzymany lub
 * wyłączony) -> setDown (log + high-Z na stosie tego tasku; dawniej
 * timer FreeRTOS - przepełnienie stosu Tmr Svc, test 2026-12-09).
 * Od DOWN bramka transportu odrzuca klawisze, a długie POWER idzie
 * ścieżką awaryjną: keyboardQueueParameters_isEmergencyResetRequired()
 * -> radioPowerOff() (MCP23008 GP1, bez I2C do STM32).
 * Powrót: SYNC od STM32 -> handleSync -> UP.
 * Task, a nie timer FreeRTOS: wkładanie do kolejki diod może czekać do
 * 700 ms (QueueSend) - w callbacku timera zablokowałoby task timerów.
 * pData ramki: alokowane tutaj (char[]), zwalnia task diod po odczycie
 * (QueueDeleteDataFormI2cParsingTask), przy pełnej kolejce - QueueSend.
 * Parameters:
 * void *thisLink - obiekt stm32Link
 * Returns:
 * NONE (task nie kończy się)
 *---------------------------------------------------------------*/
void stm32Link::downLedsTask(void *thisLink)
{
	stm32Link *link = static_cast<stm32Link *>(thisLink);
	uint8_t colorIndex = 0;
	for (;;)
	{
		vTaskDelay(pdMS_TO_TICKS(I2C_LINK_DOWN_CAROUSEL_STEP_MS));
		const TickType_t lastKeepaliveTick = link->i2cLink.lastKeepaliveTick;	// odczyt PRZED xTaskGetTickCount(): inaczej parser mógłby wpisać nowszy tick i różnica wyszłaby ogromna (fałszywy DOWN)
		if (link->isUp() && ((xTaskGetTickCount() - lastKeepaliveTick) >= pdMS_TO_TICKS(I2C_LINK_KEEPALIVE_TIMEOUT_MS)))	// brak SYNC / KEEPALIVE od STM32 przez 5 s (UP jest zawsze po SYNC, więc tick ustawiony)
		{
			link->setDown("no KEEPALIVE from STM32");	// log + high-Z I2S na stosie tego tasku; od razu w tym kroku startuje karuzela
		}
		if (link->isUp() || (pLedDisplay == nullptr) || (handlerTask_ledDisplay == nullptr))	// UP / diody jeszcze nie utworzone (start) - bez karuzeli; łącze DOWN - także przy starcie, do pierwszego SYNC (zamiast stałej czerwonej diody error)
		{
			colorIndex = 0;	// kolejna utrata łącza zaczyna od czerwonego
			continue;
		}
		i2cFrame_hmiLeds ledsFrame = {};	// source i equaliser = 0 (zgaszone)
		ledsFrame.i2cframeCommandHeader.commandGroup = I2C_COMMAND_GROUP_LEDS;
		ledsFrame.i2cframeCommandHeader.dataSize = sizeof(i2cFrame_hmiLeds);
		ledsFrame.ledsData.errorLed.primary = downCarouselColors[colorIndex];
		ledsFrame.ledsData.errorLed.secondary = downCarouselColors[colorIndex];	// primary == secondary - bez mrugania
		colorIndex = (colorIndex + 1) % (sizeof(downCarouselColors) / sizeof(downCarouselColors[0]));

		i2cFrame_transmitQueue ledsQueueItem;
		ledsQueueItem.pData = new (std::nothrow) char[sizeof(i2cFrame_hmiLeds)];	// char[] - zasada alokacji pData (comunicationProtocol.h)
		assert(ledsQueueItem.pData);
		if (ledsQueueItem.pData == nullptr)
		{
			continue;
		}
		memcpy(ledsQueueItem.pData, &ledsFrame, sizeof(i2cFrame_hmiLeds));
		ledsQueueItem.dataSize = sizeof(i2cFrame_hmiLeds);
		pLedDisplay->QueueSendDataToLedTask(&ledsQueueItem);	// jak parser przy I2C_COMMAND_GROUP_LEDS; pełna kolejka - QueueSend zwalnia pData
		pLedDisplay->blinkTimeMultiplierSetMaxValue();	// przerwanie ewentualnej pętli mrugania; task diod czeka na kolejce - ramka go budzi (bez vTaskResume)
	}
}

/*---------------------------------------------------------------
 * S4b3b: ramka od STM32 z poprawnym CRC - koniec serii błędów CRC.
 * Kontekst: task parsera (i2cReceivedDataParser).
 * Parameters:
 * NONE
 * Returns:
 * NONE
 *---------------------------------------------------------------*/
void stm32Link::reportRxCrcOk(void)
{
	this->i2cLink.rxCrcErrorsInRow = 0;
}

/*---------------------------------------------------------------
 * S4b3b: ramka od STM32 z błędnym CRC. Każdy błąd - log z licznikiem
 * (wymóg użytkownika: oprócz liczenia zawsze log na UART).
 * I2C_LINK_CRC_ERRORS_TO_DOWN błędów z rzędu - dane od STM32 są
 * niewiarygodne (zakłócenia, programowanie STM32) ->
 * setDown("CRC errors from STM32") ZAMIAST dawnego assert -> restart
 * ESP32: high-Z I2S, karuzela, klawisze odrzucane, długie POWER ->
 * lokalny power off. Powrót: KEEPALIVE w DOWN bez odpowiedzi -> STM32
 * DOWN -> SYNC (poprawne CRC) -> SYNC_ACK odczytany przez STM32 -> UP.
 * Kontekst: task parsera. Ramkę (pData) zwalnia parser.
 * Parameters:
 * NONE
 * Returns:
 * NONE
 *---------------------------------------------------------------*/
void stm32Link::reportRxCrcError(void)
{
	if (this->i2cLink.rxCrcErrorsInRow < UINT8_MAX)
	{
		this->i2cLink.rxCrcErrorsInRow++;
	}
	pPrintf->feedPrintf("%s ERROR CRC error from STM32 (%u in a row)", this->TAG, (unsigned int)this->i2cLink.rxCrcErrorsInRow);
	if (this->i2cLink.rxCrcErrorsInRow >= I2C_LINK_CRC_ERRORS_TO_DOWN)
	{
		this->setDown("CRC errors from STM32");	// log tylko przy zmianie UP -> DOWN
	}
}
