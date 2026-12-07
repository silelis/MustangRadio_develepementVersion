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
#include "assert.h"
#include <stdio.h>
#include <string.h>
#include <new>	// std::nothrow
#include "esp_random.h"	// esp_random() - boot ID ESP32
#include "common/comunication_calculate_checksum/comunication_calculate_checksum.h"	// calculate_checksum() - CRC ramek SYSTEM (sendSystemFrame)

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
	printf("%s link boot ID: 0x%04x\n", this->TAG, (unsigned int)this->i2cLink.ownBootId);
	this->i2cLink.linkEvents = xEventGroupCreate();	// łącze startuje jako DOWN (bity skasowane) - UP po pierwszym SYNC od STM32
	configASSERT(this->i2cLink.linkEvents);
	this->i2cLink.keepaliveTimer = xTimerCreate("linkKeepalive", pdMS_TO_TICKS(I2C_LINK_KEEPALIVE_TIMEOUT_MS),
			pdFALSE, this, stm32Link::keepaliveTimeoutCallback);	// jednorazowy; ID = this (callback statyczny); startuje dopiero przy pierwszym SYNC
	configASSERT(this->i2cLink.keepaliveTimer);
}

/*---------------------------------------------------------------
 * Parser ramek I2C_COMMAND_GROUP_SYSTEM od STM32 (nadzór łącza
 * i kolejne komendy systemowe, np. power off). Wywoływany przez
 * i2cReceivedDataParser (tasksFunctions.cpp) po sprawdzeniu CRC.
 * Wszystkie ramki SYSTEM mają tę samą długość (unia systemUnion,
 * comunicationStructures.h) - długość sprawdzana raz, przed switch
 * po podkomendzie; każda podkomenda ma własną metodę obsługi.
 * Kolejne komendy systemowe - kolejne case.
 * Zła długość / nieznana podkomenda - log i odrzucenie (bez assert).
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
		printf("I2C SYSTEM parser: wrong frame length: %u (expected %u)\n", (unsigned int)systemFrameData->dataSize, (unsigned int)sizeof(i2cFrame_system));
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
		printf("I2C SYSTEM parser: unexpected subcommand: 0x%02x\n", (unsigned int)systemFrame->systemData.systemSubcommand);
		break;
	}
}

/*---------------------------------------------------------------
 * Obsługa SYSTEM_I2C_SYNC od STM32 (synchronizacja łącza).
 * Wywoływana przez SystemFrameParser w tasku parsera - długość ramki
 * już sprawdzona. Kroki:
 *  1. log boot ID STM32,
 *  2. zmiana boot ID STM32 (przy znanym poprzednim) = STM32 się
 *     zrestartował (dziś tylko log; S4b: migawka stanu BT),
 *  3. zapamiętanie boot ID STM32,
 *  4. przy łączu DOWN: podsumowanie odrzuconych ramek, zerowanie
 *     liczników, przejście w UP (budzi taski czekające w waitForUp),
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
	printf("%s SYNC received, STM32 bootId: 0x%04x (own: 0x%04x)\n", this->TAG, (unsigned int)senderBootId, (unsigned int)this->i2cLink.ownBootId);
	if ((this->i2cLink.peerBootId != 0) && (this->i2cLink.peerBootId != senderBootId))
	{
		printf("%s STM32 restarted (bootId changed).\n", this->TAG);
	}
	this->i2cLink.peerBootId = senderBootId;
	if (this->isUp() == false)
	{
		this->printDroppedSummary();	// reszta ramek odrzuconych w stanie DOWN
		this->i2cLink.txErrorsInRow = 0;	// nowa sesja łącza - błędy wysyłki z poprzedniej nie liczą się do przejścia w DOWN (S4b)
		this->i2cLink.droppedLastGroup = 0;	// porządek - podsumowanie odrzuconych ramek wypisane wyżej
		xEventGroupSetBits(this->i2cLink.linkEvents, I2C_LINK_UP_BIT);	// pierwszy SYNC = łącze UP (budzi taski czekające w waitForUp, np. start BT)
		printf("%s link UP\n", this->TAG);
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
 * Restart timera keep-alive (keepaliveTimerRestart): brak SYNC /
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
		printf("%s KEEPALIVE in link DOWN - no ACK, waiting for SYNC\n", this->TAG);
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
		printf("%s waiting for link UP (SYNC from STM32)\n", this->TAG);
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
		printf("%s link DOWN - %u frame(s) dropped (last group 0x%02x)\n", this->TAG, (unsigned int)this->i2cLink.droppedFrames, (unsigned int)this->i2cLink.droppedLastGroup);
		this->i2cLink.droppedFrames = 0;
	}
	this->i2cLink.droppedLogTick = xTaskGetTickCount();
}

/*---------------------------------------------------------------
 * Udana wysyłka ramki do STM32 (i2cSlaveTransmit,
 * packageDataTransmited) - koniec serii błędów wysyłki.
 * Parameters:
 * NONE
 * Returns:
 * NONE
 *---------------------------------------------------------------*/
void stm32Link::reportTxSuccess(void)
{
	this->i2cLink.txErrorsInRow = 0;
}

/*---------------------------------------------------------------
 * Timeout / błąd wysyłki ramki do STM32 (i2cSlaveTransmit:
 * timeoutInTransmition / errorInTransmition - STM32 zatrzymany,
 * restartuje się, nie złapał impulsu INT). Zwiększa licznik błędów
 * z rzędu. Dziś tylko do logu transportu; w S4b3 próg
 * I2C_LINK_TX_ERRORS_TO_DOWN -> łącze DOWN (STM32 nie czyta ramek ESP32).
 * Parameters:
 * NONE
 * Returns:
 * uint8_t - liczba błędów wysyłki z rzędu (po zwiększeniu)
 *---------------------------------------------------------------*/
uint8_t stm32Link::reportTxError(void)
{
	this->i2cLink.txErrorsInRow++;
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
		printf("%s SYSTEM 0x%02x %s, echo: 0x%04x\n", this->TAG, (unsigned int)systemSubcommand, (frameQueued == pdTRUE) ? "queued" : "NOT queued", (unsigned int)echoBootId);
	}
	return frameQueued;
}

/*---------------------------------------------------------------
 * Start / restart timera keep-alive. Wołana przy każdym SYNC i
 * KEEPALIVE od STM32 (task parsera): STM32 żyje, odliczanie
 * I2C_LINK_KEEPALIVE_TIMEOUT_MS od nowa. Pierwszy SYNC uruchamia
 * timer (przed nim łącze i tak jest DOWN).
 * Parameters:
 * NONE
 * Returns:
 * NONE
 *---------------------------------------------------------------*/
void stm32Link::keepaliveTimerRestart(void)
{
	if (xTimerReset(this->i2cLink.keepaliveTimer, 0) != pdPASS)	// 0: bez czekania na kolejkę poleceń timerów - przy pełnej kolejce restart przy następnym KEEPALIVE (za 1 s)
	{
		printf("%s keep-alive timer restart failed\n", this->TAG);
	}
}

/*---------------------------------------------------------------
 * Upływ timera keep-alive: od I2C_LINK_KEEPALIVE_TIMEOUT_MS nie
 * przyszedł SYNC ani KEEPALIVE - STM32 zawieszony, zatrzymany lub
 * wyłączony -> łącze DOWN. Od tej chwili bramka transportu
 * odrzuca klawisze, a długie POWER idzie ścieżką awaryjną:
 * keyboardQueueParameters_isEmergencyResetRequired() ->
 * radioPowerOff() (MCP23008 GP1, bez I2C do STM32).
 * Powrót: SYNC od STM32 -> handleSync -> UP.
 * Kontekst: task timerów FreeRTOS (krótko, bez blokowania).
 * Parameters:
 * TimerHandle_t timer - timer keep-alive (ID = obiekt stm32Link)
 * Returns:
 * NONE
 *---------------------------------------------------------------*/
void stm32Link::keepaliveTimeoutCallback(TimerHandle_t timer)
{
	stm32Link *link = static_cast<stm32Link *>(pvTimerGetTimerID(timer));
	link->setDown("no KEEPALIVE from STM32");
}

/*---------------------------------------------------------------
 * Przejście łącza w DOWN (kasuje bit I2C_LINK_UP_BIT). Log tylko
 * przy zmianie UP -> DOWN. Bezpieczne z dowolnego tasku (grupa
 * zdarzeń).
 * todo (S4b1a): od razu high-Z pinów I2S + BT Off - ochrona wspólnej
 *       szyny I2S -> DAC (KONTEKST_BLUETOOTH.md, 1.0).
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
		printf("%s link DOWN (%s)\n", this->TAG, reason);
	}
}
