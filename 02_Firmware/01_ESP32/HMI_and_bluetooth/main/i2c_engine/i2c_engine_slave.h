#pragma once

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2c_slave.h"
#include "driver/i2c_types.h"
#include "driver/gpio.h"
#include "hwConfigFile.h"
#include <stdlib.h>
#include <string.h>
#include <iostream>
#include "common/i2c_slave_master_queueClass/i2c_slave_master_queueClass.h"
#include "common/comunicationProtocol/comunicationProtocol.h"

class stm32Link;	// łącze ze STM32 (SYNC / KEEPALIVE, DOWN/UP) - i2c_link_stm32.h; tu tylko wskaźnik (bramka, liczniki błędów wysyłki, wyciszenie logów keep-alive)

class i2cEngin_slave
{
	friend void i2cReceivedDataParser(void *nothing);
public:
	i2cEngin_slave(i2c_port_num_t i2c_port, gpio_num_t sda_io_num, gpio_num_t scl_io_num, uint32_t slave_addr, i2c_addr_bit_len_t slave_addr_bit_len, gpio_num_t intRequestPin);
	~i2cEngin_slave();


	void i2cSlaveTransmit(void);
	
	
	
	QueueHandle_t s_receive_queue;					//i2c slave receive task queue
	void i2cSlaveReceive(void);
	BaseType_t i2cSendDataToTransisionQueue(i2cFrame_transmitQueue* tempFrameToParserQueue);
	void attachLink(stm32Link *pointer_to_stm32Link);	// podłącza obiekt łącza (bramka, liczniki wysyłki) - raz, przed startem tasków I2C
	i2cErrorAction i2cErrorHandler(i2cErrorType errorType, uint32_t errorDetail);	// JEDYNA obsługa błędów I2C w roli slave (log, licznik, akcja) - opis w i2c_engine_slave.cpp; NIE z ISR
	
	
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
	stm32Link *pLink = nullptr;	// łącze ze STM32 (attachLink) - stan DOWN/UP dla bramki, liczniki ramek odrzuconych i błędów wysyłki; opis podziału: comunicationLink.h, pkt 0
	uint32_t errorCounter[I2C_ERR_TYPE_COUNT] = {};	// liczniki błędów wg rodzaju (i2cErrorHandler) - diagnostyka
	volatile uint32_t isrLostEvents = 0;	// zdarzenia I2C utracone w ISR (pełna s_receive_queue) - ISR tylko liczy, zgłasza task i2cSlaveReceive przez i2cErrorHandler (printf nie z ISR)
	volatile bool txQuietFrame = false;	// bieżąca ramka TX to KEEPALIVE_ACK - bez logów DIAG (i2cSlaveTransmit, "Transmition from me" w i2cSlaveReceive); tylko do logów
};