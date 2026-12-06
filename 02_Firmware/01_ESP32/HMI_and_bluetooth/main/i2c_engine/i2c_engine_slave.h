#pragma once

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"	// grupa zdarzeń stanu łącza ze STM32 (I2C_LINK_UP_BIT)
#include "driver/i2c_slave.h"
#include "driver/i2c_types.h"
#include "driver/gpio.h"
#include "hwConfigFile.h"
#include <stdlib.h>
#include <string.h>
#include <iostream>
#include "common/i2c_slave_master_queueClass/i2c_slave_master_queueClass.h"
#include "common/comunicationProtocol/comunicationProtocol.h"

#define I2C_LINK_UP_BIT					(1 << 0)	// bit grupy zdarzeń i2cLink.linkEvents: łącze ze STM32 UP (ustawia pierwszy SYNC; w S4 kasuje brak KEEPALIVE)
#define I2C_LINK_DROPPED_LOG_PERIOD_MS	1000		// [ms] bramka łącza: podsumowanie odrzuconych ramek na UART najwyżej raz na ten okres

class i2cEngin_slave
{
	friend void i2cReceivedDataParser(void *nothing);
public:
	i2cEngin_slave(i2c_port_num_t i2c_port, gpio_num_t sda_io_num, gpio_num_t scl_io_num, uint32_t slave_addr, i2c_addr_bit_len_t slave_addr_bit_len, gpio_num_t intRequestPin);
	~i2cEngin_slave();


	void i2cSlaveTransmit(void);
	
	
	
	QueueHandle_t s_receive_queue;					//i2c slave receive task queue
	void i2cSlaveReceive(void);
	BaseType_t i2cMasterCrcSumCounterErrorIncrement(void);
	void i2cMasterCrcSumCounterErrorReset(void);
	BaseType_t i2cSendDataToTransisionQueue(i2cFrame_transmitQueue* tempFrameToParserQueue);
	void linkHandleSync(i2cFrame_system *systemFrame);	// SYSTEM_I2C_SYNC od STM32 - boot ID STM32 + odpowiedź SYNC_ACK (wywołuje SystemFrameParser, tasksFunctions.cpp)
	void linkHandleKeepalive(i2cFrame_system *systemFrame);	// SYSTEM_I2C_KEEPALIVE od STM32 - odpowiedź KEEPALIVE_ACK (wywołuje SystemFrameParser)
	bool linkIsUp(void);		// true: łącze ze STM32 UP (bit I2C_LINK_UP_BIT)
	void linkWaitForUp(void);	// task śpi, aż łącze ze STM32 będzie UP (np. start BT w app_main)
	
	
protected:
	esp_err_t interruptRequestSet(void);
	esp_err_t interruptRequestReset(void);
private:
	static IRAM_ATTR bool i2c_slave_rx_done_callback(i2c_slave_dev_handle_t channel, const i2c_slave_rx_done_event_data_t *edata, void *user_data);
	bool i2cTxStateNextFromISR(void);	// przesuwa i2cTxSlaveState po odczycie danych przez master (wywoływana z ISR); true = stan przesunięty (odczyt z ESP32)
	inline static i2cEngin_slave* sInstance = nullptr;	// wskaźnik na obiekt dla statycznego callbacku ISR (zamiast this)
	const char *TAG = "I2C SLAVE log:";
	gpio_num_t i2cSlave_intRequestPin;
	//const int tx_timeout_ms = 5500;	// [BUG] zbyt długi timeout: gdy STM32 nie odpowiada, task i2cSlaveTransmit blokuje na 5500ms → ring buffer zapełnia się → "no space in ringbuffer" co dokładnie 5500ms
	const int tx_timeout_ms = ESP32_I2C_TX_TIMEOUT_MS;		// [FIX] STM32 odpowiada w ~20ms (7ms ESP_delay + narzut HAL); 500ms = 25× margines, ale nie blokuje systemu przy braku odpowiedzi STM32. Wartość wspólna z STM32 - comunicationProtocol.h
	i2cQueue4DynamicData* i2cSlaveReceiveDataToDataParserQueue;
	i2cQueue4DynamicData* i2cSlaveTransmitDataQueue;
	
	uint16_t i2cMasterCrcSumCounterError;
	//const uint8_t esp32InterruptRequestCountingSemaphore_MAX = 25;
	enum i2cTransmitionState{
		idle,
		packageDataInTransmition,
		packageDataTransmited,
		errorInTransmition,
		timeoutInTransmition
	};
	volatile i2cTransmitionState i2cTxSlaveState = i2cTransmitionState::idle;	// volatile: zmieniane w ISR, czytane w tasku
	bool i2cTxStateNextIfReadDone(void);	// to samo co i2cTxStateNextFromISR, ale z tasku i2cSlaveTransmit (zabezpieczenie, gdy callback przepadł)
	esp_err_t i2cTxWaitForFifoLoaded(void);	// czeka, aż ISR sterownika przeniesie dane z ring buffera do TX FIFO (przed ustawieniem ...InTransmition)
	// stan łącza ze STM32 (S1: boot ID obu stron; w krokach S2-S4 także DOWN/UP i keep-alive) - opis protokołu: comunicationProtocol.h (SYSTEM_I2C_*), plan: KONTEKST "SYNCHRONIZACJA ŁĄCZA"
	struct i2cLinkControl {
		uint16_t ownBootId = 0;		// boot ID ESP32 - esp_random() w konstruktorze, stały do restartu
		uint16_t peerBootId = 0;	// boot ID STM32 z ostatniego SYNC (0 = jeszcze nieznany)
		EventGroupHandle_t linkEvents = nullptr;	// stan łącza: bit I2C_LINK_UP_BIT (DOWN = bit skasowany) - tworzona w konstruktorze
		uint8_t txErrorsInRow = 0;			// kolejne błędy/timeouty wysyłki do STM32 (zerowany po udanej wysyłce); S2: tylko log, S4: podstawa przejścia w DOWN
		uint16_t droppedFrames = 0;			// ramki odrzucone przez bramkę (łącze DOWN) od ostatniego podsumowania na UART
		uint8_t droppedLastGroup = 0;		// commandGroup ostatniej odrzuconej ramki (do podsumowania)
		TickType_t droppedLogTick = 0;		// tick ostatniego podsumowania odrzuconych ramek
	};
	void linkPrintDroppedSummary(void);	// wypisuje podsumowanie ramek odrzuconych przez bramkę i zeruje licznik
	i2cLinkControl i2cLink;
	BaseType_t linkSendSystemFrame(uint8_t systemSubcommand, uint16_t echoBootId);	// wysyła do STM32 ramkę SYSTEM z danymi łącza (SYNC_ACK, KEEPALIVE_ACK)
	volatile bool txQuietFrame = false;	// bieżąca ramka TX to KEEPALIVE_ACK - bez logów DIAG (i2cSlaveTransmit, "Transmition from me" w i2cSlaveReceive); tylko do logów
	static bool isKeepaliveFrame(const void *frame, size_t frameSize);	// ramka SYSTEM KEEPALIVE / KEEPALIVE_ACK - pomijana w logach DIAG (opis w .cpp)
};