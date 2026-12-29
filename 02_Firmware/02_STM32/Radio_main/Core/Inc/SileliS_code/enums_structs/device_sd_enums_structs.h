/*
 * device_sd_enums_structs.h
 *
 *  Created on: Dec 29, 2026
 *      Author: dbank
 */

#ifndef INC_SILELIS_CODE_DEVICE_SD_ENUMS_STRUCTS_H_
#define INC_SILELIS_CODE_DEVICE_SD_ENUMS_STRUCTS_H_

#include <stdint.h>

//Enumy i struktury klasy sdCardMedia - osobno, żeby deklaracja klasy była krótka. sdCardMedia po nich dziedziczy,
//więc są jej częścią. Same definicje typów: nie zajmują pamięci, nie tworzyć obiektu tej klasy.
class sdCardMediaTypes {
protected:							//tylko dla sdCardMedia
	struct cardDetection_t {		//eliminacja drgań przy wykrywaniu karty; tylko mediaDetectTask
		bool stablePresent = false;	//ustalony stan: karta włożona
		uint8_t changeCounter = 0;	//ile kolejnych odczytów różni się od stablePresent
	};
};

#endif /* INC_SILELIS_CODE_DEVICE_SD_ENUMS_STRUCTS_H_ */
