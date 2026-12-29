/*
 * device_ledsController_enums_structs.h
 *
 *  Created on: Dec 29, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_LEDSCONTROLLER_ENUMS_STRUCTS_H_
#define INC_SILELIS_CODE_DEVICE_LEDSCONTROLLER_ENUMS_STRUCTS_H_


//Enumy i struktury klasy ledsController - osobno, żeby deklaracja klasy była krótka. ledsController po nich dziedziczy,
//więc są jej częścią. Same definicje typów: nie zajmują pamięci, nie tworzyć obiektu tej klasy.
class ledsControllerTypes {
public:
	enum ledEnum {
		sourceLed, equaliserLed, errorLed	//,
	//backlightLeds
	};
};

#endif /* INC_SILELIS_CODE_DEVICE_LEDSCONTROLLER_ENUMS_STRUCTS_H_ */
