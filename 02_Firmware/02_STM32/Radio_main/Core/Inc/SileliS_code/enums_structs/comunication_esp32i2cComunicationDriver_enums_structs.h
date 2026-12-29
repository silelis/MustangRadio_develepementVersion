/*
 * comunication_esp32i2cComunicationDriver_enums_structs.h
 *
 *  Created on: Dec 29, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_COMUNICATION_ESP32I2CCOMUNICATIONDRIVER_ENUMS_STRUCTS_H_
#define INC_SILELIS_CODE_COMUNICATION_ESP32I2CCOMUNICATIONDRIVER_ENUMS_STRUCTS_H_


//Enumy i struktury klasy esp32_i2cComunicationDriver - osobno, żeby deklaracja klasy była krótka. esp32_i2cComunicationDriver po nich dziedziczy,
//więc są jej częścią. Same definicje typów: nie zajmują pamięci, nie tworzyć obiektu tej klasy.
class esp32_i2cComunicationDriverTypes {
public:
	enum i2cReceiveStates{
		idle,
		packageDataInReception,
		packageDataReceived,
		errorpackageDataInReception,
		timeoutpackageDataInReception
	};
	//struktura kontrolująca odbiór danych z esp32 (jeden odczyt ramki I2C_FRAME_LEN_ESP32_TO_STM32 B na jeden impuls INT). Zmieniana przez task
	//odbioru (masterReceiveData / masterReceiveFromESP32_DMA)
	struct i2cRxMasterControl {
		volatile i2cReceiveStates state = i2cReceiveStates::idle;	//stan odbioru - ...InReception przed odczytem, ...Received /
																	//errorpackageDataInReception po odczycie; volatile - czytany przez task
																	//esp32I2cIntrrruptRequest
	};
};

#endif /* INC_SILELIS_CODE_COMUNICATION_ESP32I2CCOMUNICATIONDRIVER_ENUMS_STRUCTS_H_ */
