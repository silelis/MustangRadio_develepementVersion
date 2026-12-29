/*
 * comunication_esp32Link_enums_structs.h
 *
 *  Created on: Dec 29, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_COMUNICATION_ESP32LINK_ENUMS_STRUCTS_H_
#define INC_SILELIS_CODE_COMUNICATION_ESP32LINK_ENUMS_STRUCTS_H_

#include "FreeRTOS.h"
#include "task.h"
#include "event_groups.h"							//EventGroupHandle_t - stan łącza
#include <stdint.h>

//Enumy i struktury klasy esp32Link - osobno, żeby deklaracja klasy była krótka. esp32Link po nich dziedziczy,
//więc są jej częścią. Same definicje typów: nie zajmują pamięci, nie tworzyć obiektu tej klasy.
class esp32LinkTypes {
protected:											//tylko dla esp32Link
	//stan łącza z esp32 (boot ID obu stron, DOWN/UP, keep-alive) - opis mechanizmu: comunicationLink.h
	struct i2cLinkControl {
		uint16_t ownBootId = 0;						//boot ID STM32 - z RNG w konstruktorze (generateBootId), stały do restartu
		volatile uint16_t peerBootId = 0;			//boot ID ESP32 z ostatniego poprawnego SYNC_ACK (0 = jeszcze nieznany); volatile - pisany przez
													//task parsera, czytany przez task i2cLink
		EventGroupHandle_t linkEvents = nullptr;	//stan łącza: bit I2C_LINK_UP_BIT (DOWN = bit skasowany) - tworzona w konstruktorze; operacje
													//bezpieczne między taskami
		volatile uint8_t keepaliveMisses = 0;		//KEEPALIVE z rzędu bez KEEPALIVE_ACK: task i2cLink zwiększa (supervise), task parsera zeruje
													//(handleKeepaliveAck); utracone zerowanie = 1 brak więcej - bez znaczenia przy progu
		volatile TickType_t downSinceTick = 0;		//S4c: tick wejścia w DOWN (konstruktor - start radia, setDown - przejście UP -> DOWN); pisany z
													//tasków TX/RX/parsera/i2cLink, czytany przez task i2cLink (supervise) - zapis 32 bit atomowy
		volatile bool powerOffRequested = false;	//S4c: akcja po I2C_LINK_DOWN_TO_POWER_OFF_MS wykonana w tym okresie DOWN (raz); zerowana przy
													//wejściu w DOWN
		uint8_t rxCrcErrorsInRow = 0;				//S4b3b: ramki od esp32 z błędnym CRC z rzędu (task parsera); poprawna ramka zeruje
	};
};

#endif /* INC_SILELIS_CODE_COMUNICATION_ESP32LINK_ENUMS_STRUCTS_H_ */
